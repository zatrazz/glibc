/* Module for tst-create13: constructor running across exit.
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

#include <stdio.h>
#include <unistd.h>

#include "tst-create-sync.h"

static void __attribute__ ((constructor))
init (void)
{
  tst_create_set (0);
  tst_create_wait (1);
  usleep (100 * 1000);
  tst_create_set (2);
}

static void __attribute__ ((destructor))
fini (void)
{
  if (!tst_create_is_set (2))
    {
      puts ("error: destructor ran before the constructor finished");
      _exit (1);
    }
}
