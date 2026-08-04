/* Recursive dlopen after a constructor created a thread.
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

/* The process is single-threaded when it dlopens MOD-X.  The
   constructor of MOD-X creates a thread, which makes the process
   multi-threaded, and then dlopens MOD-PLUGIN, which depends on MOD-X.
   The recursive dlopen must recognize that the constructor of MOD-X
   runs in the current thread and not wait for it (BZ 15686).  */

#include <dlfcn.h>
#include <support/check.h>
#include <support/xdlfcn.h>

#include "tst-create-sync.h"

atomic_int tst_create_flag[8];

static int
do_test (void)
{
  void *h = xdlopen ("tst-create11mod-x.so", RTLD_NOW);
  TEST_VERIFY (tst_create_is_set (0));
  xdlclose (h);
  return 0;
}

#include <support/test-driver.c>
