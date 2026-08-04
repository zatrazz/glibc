/* Local scope of a dependency claimed by another thread.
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

/* Thread A dlopens MOD-X (MOD-X -> MOD-D -> MOD-C), and the
   constructor of MOD-C blocks until thread B's dlopen of MOD-Y
   (MOD-Y -> MOD-D) has loaded MOD-Y.  At that point A has claimed
   MOD-D for initialization, but its constructors have not run.

   MOD-D was not loaded by B's dlopen call, so B must add the local
   scope of MOD-Y to the scope of MOD-D, as it does for any object
   loaded earlier.  MOD-D references a symbol defined only in MOD-Y,
   bound lazily on first use (BZ 15686).  */

#include <dlfcn.h>
#include <support/check.h>
#include <support/xdlfcn.h>
#include <support/xthread.h>

#include "tst-create-sync.h"

atomic_int tst_create_flag[8];

static void *
thread_a (void *closure)
{
  return xdlopen ("tst-create14mod-x.so", RTLD_LAZY);
}

static int
do_test (void)
{
  pthread_t a = xpthread_create (NULL, thread_a, NULL);
  tst_create_wait (0);
  void *hy = xdlopen ("tst-create14mod-y.so", RTLD_LAZY);
  void *hx = xpthread_join (a);

  int (*fn) (void) = xdlsym (hx, "tst_create14mod_d_call");
  TEST_COMPARE (fn (), 42);

  xdlclose (hy);
  xdlclose (hx);
  return 0;
}

#include <support/test-driver.c>
