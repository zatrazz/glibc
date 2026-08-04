/* Module for tst-create9: constructor calling exit.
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

#include <dlfcn.h>
#include <pthread.h>
#include <stdlib.h>

#include "tst-create-sync.h"

static void *
thread_fn (void *closure)
{
  dlopen ("tst-create9mod-n.so", RTLD_NOW);
  return NULL;
}

int
tst_create9mod_m_fn (void)
{
  return 1;
}

static void __attribute__ ((constructor))
init (void)
{
  pthread_t t;
  if (pthread_create (&t, NULL, thread_fn, NULL) != 0)
    exit (1);
  /* Once loaded, the exit-time destructor processing below observes
     tst-create9mod-n.so as claimed by thread T.  */
  tst_create_wait_loaded ("tst-create9mod-n.so");
  exit (0);
}
