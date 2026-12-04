/* Copyright (C) 2004-2026 Free Software Foundation, Inc.
   This file is part of the GNU C Library.

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.

   The GNU C Library is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   Lesser General Public License for more details.

   You should have received a copy of the GNU Lesser General Public
   License along with the GNU C Library; if not, see
   <https://www.gnu.org/licenses/>.  */

#include <errno.h>
#include <not-cancel.h>
#include <procmap-query.h>
#include <procmaps.h>
#include <stdint.h>
#include <stdlib.h>

struct readonly_area_args
{
  uintptr_t start;
  uintptr_t end;
  size_t size;
};

/* Remove the readable mappings that intersect [ARGS->start, ARGS->end)
   from ARGS->size.  */
static bool
check_mapping (uintptr_t start, uintptr_t end, const char *perm, void *arg)
{
  struct readonly_area_args *args = arg;

  if (start < args->end && end > args->start)
    {
      /* Found an entry that at least partially covers the area.  */
      if (perm[0] != 'r' || perm[1] != '-')
	return true;

      if (start <= args->start && end >= args->end)
	args->size = 0;
      else if (start <= args->start)
	args->size -= end - args->start;
      else if (end >= args->end)
	args->size -= args->end - start;
      else
	args->size -= end - start;

      if (args->size == 0)
	return true;
    }

  return false;
}

/* Return the result for a failure to read /proc/self/maps.  */
static enum readonly_error_type
readonly_procfs_error (void)
{
  /* It is the system administrator's choice to not have /proc
     available to this process (e.g., because it runs in a chroot
     environment.  Don't fail in this case.  */
  if (errno == ENOENT
      /* The kernel has a bug in that a process is denied access
	 to the /proc filesystem if it is set[ug]id.  There has
	 been no willingness to change this in the kernel so
	 far.  */
      || errno == EACCES)
    return readonly_procfs_inaccessible;
  /* Process has reached the maximum number of open files or another
     unusual error.  */
  return readonly_procfs_open_fail;
}

/* Check whether the memory mappings that cover [PTR, PTR + SIZE) are all
   readable and not writable, with the PROCMAP_QUERY ioctl on the
   /proc/self/maps file descriptor FD.  Return -1 if the ioctl failed and
   the caller should parse the /proc/self/maps text instead.  */
static int
readonly_area_procmap_query (int fd, const void *ptr, size_t size)
{
  uint64_t addr = (uintptr_t) ptr;
  uint64_t end = addr + size;

  while (addr < end)
    {
      struct procmap_query q;
      int r = procmap_query (fd, addr, 0, &q);
      if (r == -ENOENT)
	/* A part of the area is not mapped.  */
	return readonly_area_writable;
      if (r != 0)
	return -1;
      if ((q.vma_flags & (PROCMAP_QUERY_VMA_READABLE
			  | PROCMAP_QUERY_VMA_WRITABLE))
	  != PROCMAP_QUERY_VMA_READABLE)
	return readonly_area_writable;
      addr = q.vma_end;
    }

  return readonly_noerror;
}

enum readonly_error_type
__readonly_area_fallback (const void *ptr, size_t size)
{
  /* The PROCMAP_QUERY ioctl (Linux 6.11) looks up the mappings without
     formatting and parsing the whole file.  */
  int fd = procmap_open ();
  if (fd == -1)
    return readonly_procfs_error ();
  int r = readonly_area_procmap_query (fd, ptr, size);
  __close_nocancel_nostatus (fd);
  if (r != -1)
    return r;

  /* Linux 6.10 and earlier fail the ioctl with ENOTTY, and so does
     qemu-user, which replaces /proc/self/maps with a generated file.  */
  struct readonly_area_args args =
    {
      .start = (uintptr_t) ptr,
      .end = (uintptr_t) ptr + size,
      .size = size,
    };
  if (__libc_procmaps_iterate (check_mapping, &args) == procutils_read_error)
    return readonly_procfs_error ();

  return args.size == 0 ? readonly_noerror : readonly_area_writable;
}
