/* Module for tst-create11: thread creation, then a recursive dlopen.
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
#include <stdio.h>
#include <stdlib.h>

#include "tst-create-sync.h"

int
tst_create11mod_x_fn (void)
{
  return 1;
}

static void *
thread_fn (void *closure)
{
  tst_create_wait (1);
  return NULL;
}

static void __attribute__ ((constructor))
init (void)
{
  pthread_t t;
  if (pthread_create (&t, NULL, thread_fn, NULL) != 0)
    exit (1);
  if (dlopen ("tst-create11mod-plugin.so", RTLD_NOW) == NULL)
    {
      printf ("error: dlopen: %s\n", dlerror ());
      exit (1);
    }
  tst_create_set (1);
  pthread_join (t, NULL);
  tst_create_set (0);
}
