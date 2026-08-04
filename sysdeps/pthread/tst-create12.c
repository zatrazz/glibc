/* Overlapping dlopen calls with RTLD_GLOBAL.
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

/* Thread B dlopens MOD-Y, whose constructor blocks.  The main thread
   then dlopens MOD-X with RTLD_GLOBAL, which reserves a slot in the
   global scope, and its constructor blocks until B's dlopen returned.
   B's dlopen completing must not release the reservation of the main
   thread's call, which is still in flight and adds MOD-X to the global
   scope after its constructor (BZ 15686).  */

#include <dlfcn.h>
#include <support/check.h>
#include <support/xdlfcn.h>
#include <support/xthread.h>

#include "tst-create-sync.h"

atomic_int tst_create_flag[8];

static void *
thread_b (void *closure)
{
  void *h = xdlopen ("tst-create12mod-y.so", RTLD_NOW);
  tst_create_set (2);
  return h;
}

static int
do_test (void)
{
  pthread_t b = xpthread_create (NULL, thread_b, NULL);
  tst_create_wait (0);
  void *h = xdlopen ("tst-create12mod-x.so", RTLD_NOW | RTLD_GLOBAL);
  xdlclose (xpthread_join (b));
  TEST_VERIFY (dlsym (RTLD_DEFAULT, "tst_create12mod_x_fn") != NULL);
  xdlclose (h);
  return 0;
}

#include <support/test-driver.c>
