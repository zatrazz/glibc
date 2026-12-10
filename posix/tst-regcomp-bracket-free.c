/* Test regcomp parsing with injected allocation failures (bug 33185).
   Copyright (C) 2025-2026 Free Software Foundation, Inc.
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

/* This test invokes regcomp multiple times, failing one memory
   allocation in each call.  The function call should fail with
   REG_ESPACE (or succeed if it can recover from the allocation
   failure), and must not free memory twice or leak it.  Previously,
   there were double-free bugs on the partial allocation-failure paths
   of parse_bracket_exp (bug 33185), re_dfa_add_node and build_range_exp
   (bugs 31935 and 34991), and leaks on several error paths (bug 14780).

   The allocator is interposed (see tst-regex-malloc-common.c) to track
   every block allocated while a regcomp call is in progress.  */

#include <array_length.h>
#include <locale.h>
#include <regex.h>
#include <stdio.h>
#include <support/check.h>
#include <support/support.h>

#include "tst-regex-malloc-common.c"

struct test_case
{
  const char *regexp;
  int cflags;
  const char *locale;
};

/* Perform regcomp, failing the allocation number
   regex_malloc->failing_allocation.  */
static void
run_test (void *closure)
{
  const struct test_case *t = closure;
  char what[128];
  snprintf (what, sizeof (what), "\"%s\" (locale %s)", t->regexp,
	    t->locale);

  regex_t reg;
  regex_malloc_track_begin ();
  regex_malloc_inject_begin ();
  int ret = regcomp (&reg, t->regexp, t->cflags);
  regex_malloc_inject_end ();
  if (ret == 0)
    regfree (&reg);
  regex_malloc_track_end (what);

  if (ret != 0)
    {
      TEST_COMPARE (ret, REG_ESPACE);
      TEST_VERIFY (regex_malloc_injected ());
    }
}

static int
do_test (void)
{
  static const struct test_case tests[] =
    {
      /* Bracket expression parsing (parse_bracket_exp, bug 33185).  */
      { "[:alpha:]", 0, "C" },
      /* NFA node array growth in re_dfa_add_node (bug 34991).  The
	 initial nodes_alloc is the pattern length + 1; the interval
	 duplicates the 'a' node 64 times, so the node arrays are grown
	 several times.  */
      { "a{64}", REG_EXTENDED, "C" },
      /* Range array growth in build_range_exp (bugs 31935 and 34991).
	 A multibyte locale stores the ranges in the mbcset arrays, and
	 multiple ranges force the growth realloc.  */
      { "[a-bc-de-fg-hi-jk-lm-no-pq-rs-t]", 0, "en_US.UTF-8" },
    };

  for (size_t i = 0; i < array_length (tests); ++i)
    {
      const struct test_case *t = &tests[i];
      xsetlocale (LC_ALL, t->locale);

      /* Perform the allocations done on the first use of the locale,
	 which are not released by regfree.  */
      regex_t reg;
      TEST_COMPARE (regcomp (&reg, t->regexp, t->cflags), 0);
      regfree (&reg);

      unsigned int count = regex_malloc_run (run_test, (void *) t);
      printf ("info: pattern \"%s\" (locale %s) performs %u allocations\n",
	      t->regexp, t->locale, count);
      TEST_VERIFY (count > 0);
    }

  return 0;
}

#include <support/test-driver.c>
