/* RTLD_GLOBAL from a concurrent dlopen during the constructor.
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

/* Thread A dlopens MOD-X with RTLD_LOCAL, and its constructor blocks.
   Thread B then dlopens MOD-X with RTLD_GLOBAL.  B's dlopen waits for
   the constructor to finish, and MOD-X must not be added to the global
   scope (where dlsym (RTLD_DEFAULT) and other objects' symbol lookups
   find it) before that (BZ 15686).

   The main thread probes the global scope for a while after B called
   dlopen.  A missing wait would publish MOD-X within microseconds, so
   the probe reliably detects it; it cannot fail if the wait is
   present.  */

#include <dlfcn.h>
#include <support/check.h>
#include <support/xdlfcn.h>
#include <support/xthread.h>

#include "tst-create-sync.h"

atomic_int tst_create_flag[8];

static void *
thread_a (void *closure)
{
  return xdlopen ("tst-create10mod-x.so", RTLD_NOW | RTLD_LOCAL);
}

static void *
thread_b (void *closure)
{
  tst_create_set (3);
  return xdlopen ("tst-create10mod-x.so", RTLD_NOW | RTLD_GLOBAL);
}

static int
do_test (void)
{
  pthread_t a = xpthread_create (NULL, thread_a, NULL);
  tst_create_wait (0);
  pthread_t b = xpthread_create (NULL, thread_b, NULL);
  tst_create_wait (3);

  for (int i = 0; i < 200; ++i)
    {
      void *sym = dlsym (RTLD_DEFAULT, "tst_create10mod_x_fn");
      if (sym != NULL && !tst_create_is_set (2))
	FAIL_EXIT1 ("object in global scope before its constructor"
		    " finished");
      usleep (1000);
    }

  tst_create_set (1);
  void *ha = xpthread_join (a);
  void *hb = xpthread_join (b);
  TEST_VERIFY (dlsym (RTLD_DEFAULT, "tst_create10mod_x_fn") != NULL);
  xdlclose (hb);
  xdlclose (ha);
  return 0;
}

#include <support/test-driver.c>
