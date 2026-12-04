/* Memory mapping queries with the Linux PROCMAP_QUERY ioctl.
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

#ifndef _PROCMAP_QUERY_H
#define _PROCMAP_QUERY_H

#include <fcntl.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <not-cancel.h>
#include <sysdep.h>

/* Linux 6.11 added the PROCMAP_QUERY ioctl on /proc/<pid>/maps, which
   returns the memory mapping (VMA) that contains an address without
   formatting and parsing the whole text file.  The definitions are
   copied from <linux/fs.h>, because glibc can be built with older kernel
   headers.  */

enum
{
  /* Permission flags returned in vma_flags.  */
  PROCMAP_QUERY_VMA_READABLE = 0x01,
  PROCMAP_QUERY_VMA_WRITABLE = 0x02,
  PROCMAP_QUERY_VMA_EXECUTABLE = 0x04,
  PROCMAP_QUERY_VMA_SHARED = 0x08,

  /* If no mapping contains query_addr, return the closest mapping above
     it instead of failing with ENOENT.  */
  PROCMAP_QUERY_COVERING_OR_NEXT_VMA = 0x10,
  PROCMAP_QUERY_FILE_BACKED_VMA = 0x20,
};

struct procmap_query
{
  uint64_t size;
  uint64_t query_flags;
  uint64_t query_addr;
  uint64_t vma_start;
  uint64_t vma_end;
  uint64_t vma_flags;
  uint64_t vma_page_size;
  uint64_t vma_offset;
  uint64_t inode;
  uint32_t dev_major;
  uint32_t dev_minor;
  uint32_t vma_name_size;
  uint32_t build_id_size;
  uint64_t vma_name_addr;
  uint64_t build_id_addr;
};

#define PROCMAP_QUERY _IOWR ('f', 17, struct procmap_query)

/* Open /proc/self/maps for procmap_query.  Return the file descriptor, or
   -1 with errno set.  */
static inline int
procmap_open (void)
{
  return __open_nocancel ("/proc/self/maps", O_RDONLY | O_CLOEXEC);
}

/* Store in *Q the mapping that contains ADDR, using the /proc/self/maps
   file descriptor FD.  FLAGS is a combination of the PROCMAP_QUERY_*
   query flags.  Return 0 on success, -ENOENT if there is no such
   mapping, or another negative error code.  -ENOTTY means that the kernel
   does not support PROCMAP_QUERY (Linux 6.10 and earlier), and the caller
   needs to parse the /proc/self/maps text instead.  */
static inline int
procmap_query (int fd, uintptr_t addr, uint64_t flags,
	       struct procmap_query *q)
{
  *q = (struct procmap_query) { .size = sizeof (*q),
				.query_flags = flags,
				.query_addr = addr };
  int r = INTERNAL_SYSCALL_CALL (ioctl, fd, PROCMAP_QUERY, q);
  return INTERNAL_SYSCALL_ERROR_P (r) ? -INTERNAL_SYSCALL_ERRNO (r) : 0;
}

#endif /* _PROCMAP_QUERY_H */
