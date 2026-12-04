/* Determine the stack bounds of the initial thread.
   Copyright (C) 2026 Free Software Foundation, Inc.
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
#include <ldsodefs.h>
#include <libc-pointer-arith.h>
#include <not-cancel.h>
#include <pthreadP.h>
#include <procmap-query.h>
#include <procmaps.h>
#include <stdint.h>
#include <string.h>
#include <sys/auxv.h>
#include <sys/resource.h>

/* Default value of the Linux stack_guard_gap boot parameter (in pages).
   It can be changed with a boot argument and queried through /proc/cmdline.
   A smaller configured gap only makes the computed size conservative,
   however a larger value might make __pthread_main_stack over-report.  */
#define STACK_GUARD_GAP_PAGES 256

struct find_stack_args
{
  uintptr_t stack_end;
  uintptr_t from;
  uintptr_t to;
#if _STACK_GROWS_DOWN
  uintptr_t last_to;
  /* Whether the mapping that ends at LAST_TO is accessible (not
     PROT_NONE).  */
  bool last_accessible;
#endif
  bool found;
};

/* Check whether the mapping address range contains ARGS->stack_end.  */
static bool
find_stack_vma (uintptr_t start, uintptr_t end, const char *perm, void *arg)
{
  struct find_stack_args *args = arg;

  if (start <= args->stack_end && args->stack_end < end)
    {
      args->from = start;
      args->to = end;
      args->found = true;
      return true;
    }
#if _STACK_GROWS_DOWN
  args->last_to = end;
  args->last_accessible = perm[0] == 'r' || perm[1] == 'w' || perm[2] == 'x';
#endif
  return false;
}

/* Same as find_stack_vma over the whole /proc/self/maps, but with the
   PROCMAP_QUERY ioctl on the /proc/self/maps file descriptor FD.  LIMIT is
   the RLIMIT_STACK value.  Return 0 on success, ENOENT if no mapping
   contains ARGS->stack_end, or -1 if the ioctl failed and the caller
   should parse the /proc/self/maps text instead.  */
static int
find_stack_procmap_query (int fd, struct find_stack_args *args, rlim_t limit)
{
  struct procmap_query q;
  int r = procmap_query (fd, args->stack_end, 0, &q);
  if (r == -ENOENT)
    return ENOENT;
  if (r != 0)
    return -1;
  args->from = q.vma_start;
  args->to = q.vma_end;
  args->found = true;

#if _STACK_GROWS_DOWN
  /* PROCMAP_QUERY can only search upwards, so walk the mappings up to the
     stack mapping, starting from the lowest address where a mapping can
     still limit the stack: the kernel limits the stack mapping size to
     RLIMIT_STACK, and keeps the guard gap below it.  The last mapping
     found is the closest one below the stack.  Usually there are none.  */
  uintptr_t gap = STACK_GUARD_GAP_PAGES * GLRO(dl_pagesize);
  uintptr_t addr = args->to > limit ? args->to - limit : 0;
  addr = addr > gap ? addr - gap : 0;
  while (addr < args->from)
    {
      if (procmap_query (fd, addr, PROCMAP_QUERY_COVERING_OR_NEXT_VMA, &q)
	  != 0)
	return -1;
      if (q.vma_start >= args->from)
	break;
      args->last_to = q.vma_end;
      args->last_accessible = (q.vma_flags
			       & (PROCMAP_QUERY_VMA_READABLE
				  | PROCMAP_QUERY_VMA_WRITABLE
				  | PROCMAP_QUERY_VMA_EXECUTABLE)) != 0;
      addr = q.vma_end;
    }
#endif

  return 0;
}

/* Look up the mapping that contains ARGS->stack_end, and the closest one
   below it for _STACK_GROWS_DOWN, in /proc/self/maps.  LIMIT is the
   RLIMIT_STACK value.  Return 0 on success, ENOENT if no mapping contains
   ARGS->stack_end, or -1 with errno set if /proc/self/maps can not be
   read.  */
static int
find_stack (struct find_stack_args *args, rlim_t limit)
{
  /* The PROCMAP_QUERY ioctl (Linux 6.11) looks up a mapping without
     formatting and parsing the whole file.  */
  int fd = procmap_open ();
  if (fd == -1)
    return -1;
  int r = find_stack_procmap_query (fd, args, limit);
  __close_nocancel_nostatus (fd);
  if (r != -1)
    return r;

  /* Linux 6.10 and earlier fail the ioctl with ENOTTY, and so does
     qemu-user, which replaces /proc/self/maps with a generated file.  */
  *args = (struct find_stack_args) { .stack_end = args->stack_end };
  if (__libc_procmaps_iterate (find_stack_vma, args) == procutils_read_error)
    return -1;
  return args->found ? 0 : ENOENT;
}

int
__pthread_main_stack (void **stackaddr, size_t *stacksize)
{
  /* Stack size limit.  */
  struct rlimit rl;

  /* We need the limit of the stack in any case.  */
  if (__getrlimit (RLIMIT_STACK, &rl) != 0)
    return errno;

  /* We consider the main process stack to have ended with the page
     containing __libc_stack_end.  There is stuff below it in the stack
     too, like the program arguments, environment variables and auxv
     info, but we ignore those pages when returning size so that the
     output is consistent when the stack is marked executable due to a
     loaded DSO requiring it.  */
  void *stack_end = (void *) ((uintptr_t) __libc_stack_end
			      & -(uintptr_t) GLRO(dl_pagesize));
#if _STACK_GROWS_DOWN
  stack_end += GLRO(dl_pagesize);
#endif
  /* The safest way to get the top of the stack is to look up the mapping
     that contains __libc_stack_end in /proc/self/maps.  */
  struct find_stack_args args =
    {
      .stack_end = (uintptr_t) __libc_stack_end,
    };

  uintptr_t to;
#if _STACK_GROWS_DOWN
  uintptr_t from = 0;
  uintptr_t last_to = 0;
  bool last_accessible = false;
  bool has_last_to = false;
#endif

  int r = find_stack (&args, rl.rlim_cur);
  if (r == -1)
    {
      int saved_errno = errno;
#if _STACK_GROWS_DOWN
      /* The kernel copies the AT_EXECFN string at the top of the argument
	 area. The clamp against the mapping below the stack is not possible
	 in this case, so an unlimited RLIMIT_STACK can not be bounded.  */
      const char *execfn = (const char *) __getauxval (AT_EXECFN);
      if (rl.rlim_cur == RLIM_INFINITY || execfn == NULL)
	return saved_errno;
      to = ALIGN_UP ((uintptr_t) execfn + strlen (execfn) + 1,
		     GLRO(dl_pagesize));
      if (to < (uintptr_t) stack_end
	  || (rlim_t) (to - (uintptr_t) stack_end) >= rl.rlim_cur)
	return saved_errno;
#else
      return saved_errno;
#endif
    }
  else if (r != 0)
    /* No entry was found (there should always be one).  */
    return r;
  else
    {
      to = args.to;
#if _STACK_GROWS_DOWN
      from = args.from;
      last_to = args.last_to;
      last_accessible = args.last_accessible;
      has_last_to = true;
#endif
    }

  size_t size = rl.rlim_cur - (size_t) (to - (uintptr_t) stack_end);

  /* Cut it down to align it to page size since otherwise we risk going
     beyond rlimit when the kernel rounds up the stack extension
     request.  */
  size &= -(uintptr_t) GLRO(dl_pagesize);
#if _STACK_GROWS_DOWN
  /* The limit might be too high: the stack can not grow into the mapping
     below it, and the kernel also keeps the stack guard gap from that
     mapping if it is accessible.  The pages already mapped are always
     usable.  */
  if (has_last_to)
    {
      uintptr_t lowest = last_to;
      if (last_accessible)
	lowest += STACK_GUARD_GAP_PAGES * GLRO(dl_pagesize);
      if (lowest > from)
	lowest = from;
      if (size > (uintptr_t) stack_end - lowest)
	size = (uintptr_t) stack_end - lowest;
    }
#else
  /* The limit might be too low.  */
  if (size < to - (uintptr_t) stack_end)
    size = to - (uintptr_t) stack_end;
#endif

  *stackaddr = stack_end;
  *stacksize = size;
  return 0;
}
