/* exit from a constructor while another thread dlopens a dependent.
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

/* The constructor of MOD-M starts a thread that dlopens MOD-N, which
   depends on MOD-M.  That thread claims MOD-N and then waits for the
   constructor of MOD-M, which calls exit.  The exit-time destructor
   processing must not wait for the constructors of MOD-N: they have
   not started, and their thread waits for this one (BZ 15686).  */

#include <dlfcn.h>
#include <support/check.h>
#include <support/xdlfcn.h>

#include "tst-create-sync.h"

atomic_int tst_create_flag[8];

static int
do_test (void)
{
  xdlopen ("tst-create9mod-m.so", RTLD_NOW);
  FAIL_EXIT1 ("exit from constructor returned");
}

#include <support/test-driver.c>
