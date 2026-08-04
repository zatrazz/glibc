/* Constructor claim takeover across threads (BZ 15686).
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

/* Thread A dlopens MOD-D1.  Its constructor waits until thread B's
   dlopen of MOD-Q has loaded MOD-Z (MOD-Q -> MOD-Z -> MOD-D1), so that
   B has claimed MOD-Z for initialization and then blocks waiting for
   the constructor of MOD-D1, which A is running.  The constructor
   then dlopens MOD-R (MOD-R -> MOD-Z).

   MOD-Z has been claimed by B, but its constructors have not started.
   If A waited for B to run them, A would wait for B while B waits for
   A.  A has to take MOD-Z over and run its constructors itself, which
   is also what a dlopen serialized by dl_load_lock would have done:
   run MOD-Z's constructor from the recursive dlopen while MOD-D1 is
   still being constructed.  */

#include <dlfcn.h>
#include <support/check.h>
#include <support/xdlfcn.h>
#include <support/xthread.h>

#include "tst-create-sync.h"

atomic_int tst_create_flag[8];

static void *
thread_b (void *closure)
{
  tst_create_wait (0);
  tst_create_set (1);
  return xdlopen ("tst-create7mod-q.so", RTLD_NOW);
}

static int
do_test (void)
{
  pthread_t b = xpthread_create (NULL, thread_b, NULL);
  void *h = xdlopen ("tst-create7mod-d1.so", RTLD_NOW);
  void *hq = xpthread_join (b);

  /* tst-create7mod-z.so is in the search list of tst-create7mod-q.so.  */
  int *count = xdlsym (hq, "tst_create7mod_z_count");
  TEST_COMPARE (*count, 1);

  xdlclose (hq);
  xdlclose (h);
  return 0;
}

#include <support/test-driver.c>
