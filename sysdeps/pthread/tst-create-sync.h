/* Synchronization helpers for the BZ 15686 constructor tests.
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

#ifndef _TST_CREATE_SYNC_H
#define _TST_CREATE_SYNC_H

#include <link.h>
#include <stdatomic.h>
#include <string.h>
#include <unistd.h>

/* Flags shared between a test program and its modules.  Defined in
   the test program and exported to the modules through the dynamic
   symbol table (-Wl,-export-dynamic).  */
extern atomic_int tst_create_flag[8];

static inline void
tst_create_set (int i)
{
  atomic_store_explicit (&tst_create_flag[i], 1, memory_order_release);
}

static inline int
tst_create_is_set (int i)
{
  return atomic_load_explicit (&tst_create_flag[i], memory_order_acquire);
}

static inline void
tst_create_wait (int i)
{
  while (!tst_create_is_set (i))
    usleep (1000);
}

static inline int
tst_create_loaded_cb (struct dl_phdr_info *info, size_t size, void *name)
{
  const char *base = strrchr (info->dlpi_name, '/');
  base = base != NULL ? base + 1 : info->dlpi_name;
  return strcmp (base, name) == 0;
}

/* Wait until the object NAME has been mapped by some thread's dlopen
   call.  dl_iterate_phdr does not take dl_load_lock, so this does not
   block on the loading thread.  */
static inline void
tst_create_wait_loaded (const char *name)
{
  while (dl_iterate_phdr (tst_create_loaded_cb, (void *) name) == 0)
    usleep (1000);
}

#endif
