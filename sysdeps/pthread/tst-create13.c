/* exit while another thread runs a dlopen constructor.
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

/* Thread A dlopens MOD-X.  While its constructor runs, the main thread
   calls exit.  The destructor of MOD-X must not run before the
   constructor finished (BZ 15686).  The constructor keeps running for
   a while after the main thread started exiting, so that a missing
   wait reliably runs the destructor too early.  */

#include <dlfcn.h>
#include <stdlib.h>
#include <support/xdlfcn.h>
#include <support/xthread.h>

#include "tst-create-sync.h"

atomic_int tst_create_flag[8];

static void *
thread_a (void *closure)
{
  xdlopen ("tst-create13mod-x.so", RTLD_NOW);
  return NULL;
}

static int
do_test (void)
{
  xpthread_create (NULL, thread_a, NULL);
  tst_create_wait (0);
  tst_create_set (1);
  exit (0);
}

#include <support/test-driver.c>
