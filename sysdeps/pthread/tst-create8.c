/* dlopen from a dlclose destructor during a concurrent constructor.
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

/* Thread A dlopens MOD-SLOW, whose constructor waits until the
   destructor of MOD-Y has started.  The main thread dlcloses MOD-Y,
   and its destructor calls dlopen on MOD-SLOW.

   dlclose runs destructors with dl_load_lock held, so the nested
   dlopen holds it recursively.  It must not wait for the constructor
   of MOD-SLOW: releasing the lock once does not let thread A finish
   the constructor, and the process would deadlock (BZ 15686).  */

#include <dlfcn.h>
#include <support/xdlfcn.h>
#include <support/xthread.h>

#include "tst-create-sync.h"

atomic_int tst_create_flag[8];

static void *
thread_a (void *closure)
{
  xdlclose (xdlopen ("tst-create8mod-slow.so", RTLD_NOW));
  return NULL;
}

static int
do_test (void)
{
  void *h = xdlopen ("tst-create8mod-y.so", RTLD_NOW);
  pthread_t a = xpthread_create (NULL, thread_a, NULL);
  tst_create_wait (0);
  xdlclose (h);
  xpthread_join (a);
  return 0;
}

#include <support/test-driver.c>
