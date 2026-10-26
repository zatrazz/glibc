/* Test a program with a dependency with a writable and executable segment.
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

#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <support/capture_subprocess.h>
#include <support/check.h>
#include <support/subprocess.h>
#include <support/support.h>

#include "tst-rtld-wx-segments.h"

/* Defined in MODULE, which is a DT_NEEDED dependency of this program, so
   the program does not start with glibc.rtld.refuse_rwx_segments=1.  */
int tst_rtld_wx_segments_value (void);

static int restart;
#define CMDLINE_OPTIONS \
  { "restart", no_argument, &restart, 1 },

static int
do_test (void)
{
  if (restart)
    FAIL_EXIT1 ("program started with glibc.rtld.refuse_rwx_segments=1");

  TEST_COMPARE (tst_rtld_wx_segments_value (), 42);

  /* On some ABIs, the program would be rejected regardless of MODULE.  */
  struct wx_objects objs = find_wx_objects ();
  TEST_VERIFY (objs.module);
  if (objs.count != 0)
    FAIL_UNSUPPORTED ("loaded objects have writable and executable segments");

  /* Run the program again with the tunable set, under the built loader.  */
  char *program = xasprintf ("%s/elf/tst-rtld-wx-segments-needed",
			     support_objdir_root);
  char *args[] =
    { program, (char *) "--direct", (char *) "--restart", NULL };
  char *env[] =
    { (char *) "GLIBC_TUNABLES=glibc.rtld.refuse_rwx_segments=1", NULL };
  struct support_spawn_wrapped *w = support_spawn_wrap (program, args, env, 0);
  struct support_capture_subprocess result
    = support_capture_subprogram (w->path, w->argv, w->envp);
  support_spawn_wrapped_free (w);
  support_capture_subprocess_check (&result, "tst-rtld-wx-segments-needed",
				    127, sc_allow_stderr);
  printf ("info: stderr: %s", result.err.buffer);
  TEST_VERIFY (strstr (result.err.buffer,
		       MODULE ": writable and executable segments are not"
		       " allowed") != NULL);
  support_capture_subprocess_free (&result);
  free (program);

  return 0;
}

#include <support/test-driver.c>
