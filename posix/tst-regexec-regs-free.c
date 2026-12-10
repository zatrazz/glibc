/* Test re_search register allocation with injected allocation failures.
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

/* This test invokes re_search multiple times with a struct re_registers
   argument, failing one memory allocation in each call.  re_search
   should either succeed or return -2, and in both cases the register
   arrays are still owned by the caller, which releases them with free.
   Previously, re_copy_regs freed a register array on a partial
   allocation failure but left the pointer in the registers, so the
   caller's free was a double free (bug 35136).  */

#include <array_length.h>
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <support/check.h>
#include <support/support.h>

#include "tst-regex-malloc-common.c"

struct test_case
{
  /* POSIX extended regular expression and the string to search.  */
  const char *pattern;
  const char *string;

  /* Number of registers installed with re_set_registers before the
     search, so that re_search has to grow them (REGS_REALLOCATE).  If
     zero, re_search allocates them itself (REGS_UNALLOCATED).  */
  size_t num_regs;

  /* The expected match, for a re_search call that succeeds.  */
  regoff_t match_start;
  regoff_t match_end;
};

/* Perform re_search, failing the allocation number
   regex_malloc->failing_allocation of the call.  */
static void
run_test (void *closure)
{
  const struct test_case *tc = closure;
  char what[128];
  snprintf (what, sizeof (what), "\"%s\" with %zu registers", tc->pattern,
	    tc->num_regs);

  regex_malloc_track_begin ();

  struct re_pattern_buffer buf;
  memset (&buf, 0, sizeof (buf));
  re_set_syntax (RE_SYNTAX_POSIX_EXTENDED);
  const char *err = re_compile_pattern (tc->pattern, strlen (tc->pattern),
					&buf);
  if (err != NULL)
    FAIL_EXIT1 ("re_compile_pattern (\"%s\"): %s", tc->pattern, err);

  struct re_registers regs = { 0 };
  if (tc->num_regs > 0)
    {
      regoff_t *starts = xmalloc (tc->num_regs * sizeof (regoff_t));
      regoff_t *ends = xmalloc (tc->num_regs * sizeof (regoff_t));
      re_set_registers (&buf, &regs, tc->num_regs, starts, ends);
    }

  regoff_t length = strlen (tc->string);
  regex_malloc_inject_begin ();
  regoff_t ret = re_search (&buf, tc->string, length, 0, length, &regs);
  regex_malloc_inject_end ();

  bool ok = true;
  if (ret != -2)
    {
      TEST_COMPARE (ret, tc->match_start);
      /* One extra register is used as the -1 end marker.  */
      TEST_VERIFY_EXIT (regs.num_regs >= buf.re_nsub + 2);
      TEST_COMPARE (regs.start[0], tc->match_start);
      TEST_COMPARE (regs.end[0], tc->match_end);
      TEST_COMPARE (regs.start[buf.re_nsub + 1], -1);
      TEST_COMPARE (regs.end[buf.re_nsub + 1], -1);
    }
  else
    ok = regex_malloc_injected ();

  /* The caller owns the register arrays and releases them, whatever
     the result of re_search.  */
  free (regs.start);
  free (regs.end);
  regfree (&buf);

  regex_malloc_track_end (what);
  if (!ok)
    FAIL ("%s: re_search returned -2 without an allocation failure", what);
}

static int
do_test (void)
{
  static const struct test_case tests[] =
    {
      /* re_copy_regs allocates the registers (bug 35136).  */
      { "(a)(b)(c)", "xxabc", 0, 2, 5 },
      /* re_copy_regs grows the registers set by re_set_registers (bug
	 35136).  */
      { "(a)(b)(c)", "xxabc", 1, 2, 5 },
    };
  for (size_t i = 0; i < array_length (tests); ++i)
    {
      unsigned int count = regex_malloc_run (run_test, (void *) &tests[i]);
      printf ("info: pattern \"%s\" with %zu registers performs %u"
	      " allocations\n", tests[i].pattern, tests[i].num_regs, count);
      TEST_VERIFY (count > 0);
    }

  return 0;
}

#include <support/test-driver.c>
