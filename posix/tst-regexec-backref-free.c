/* Test regexec back-references with injected allocation failures.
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

/* While it checks a back-reference, check_arrival temporarily replaces the
   state log of the match context with an array owned by the context.  It
   used to return without restoring the state log if an allocation failed, so
   the array was freed twice and the state log was leaked.

   Also, check_matching used to ignore some allocation failures and proceed
   with an inconsistent match context.

   This test fails each allocation done by regexec in turn.  The allocator is
   interposed (see tst-regex-malloc-common.c) to track all the blocks
   allocated between regcomp and regfree, so an invalid free or a leak is
   detected without depending on the malloc consistency checks.  */

#include <array_length.h>
#include <locale.h>
#include <regex.h>
#include <stdio.h>
#include <support/check.h>
#include <support/support.h>

#include "tst-regex-malloc-common.c"

struct test_case
{
  const char *locale;
  const char *regexp;
  const char *string;
  /* Expected offsets of the match.  */
  regoff_t so;
  regoff_t eo;
};

static const struct test_case test_cases[] =
{
  { "C", "(a|b)(z*)\\2\\1", "xx aa bzzzzb", 3, 5 },
  { "C", "(a|b)(z*)\\2\\1", "xx bzzzzb", 3, 9 },
  /* Back-references that match the empty string, or that are followed by
     another back-reference.  */
  { "C", "(a*)(b*)\\1\\2\\1c", "aabaabaac", 0, 9 },
  { "C", "((a*)\\2b)*\\1c", "aabaabc", 0, 7 },
  /* Multibyte characters, U+00E9 and U+00E8.  */
  { "en_US.UTF-8", "(.)(.*)\\2\\1", "x\u00e9\u00e8\u00e8\u00e9", 1, 9 },
  /* The string is long enough to require extending the buffers.  */
  { "en_US.UTF-8", "(.+)\\1",
    "\u00e9\u00e8\u00e9\u00e8\u00e9\u00e8\u00e9\u00e8\u00e9\u00e8\u00e9\u00e8"
    "abc", 0, 24 },
};

static void
check_match (const struct test_case *t, int ret, const regmatch_t *match)
{
  TEST_COMPARE (ret, 0);
  if (ret == 0)
    {
      TEST_COMPARE (match->rm_so, t->so);
      TEST_COMPARE (match->rm_eo, t->eo);
    }
}

/* Run the test T, failing the allocation number
   regex_malloc->failing_allocation of regexec.  */
static void
run_test (void *closure)
{
  const struct test_case *t = closure;
  regex_t reg;
  regmatch_t match[3];

  char what[128];
  snprintf (what, sizeof (what), "\"%s\" on \"%s\"", t->regexp, t->string);

  regex_malloc_track_begin ();
  int ret_comp = regcomp (&reg, t->regexp, REG_EXTENDED);
  int ret = -1;
  if (ret_comp == 0)
    {
      regex_malloc_inject_begin ();
      ret = regexec (&reg, t->string, array_length (match), match, 0);
      regex_malloc_inject_end ();
      regfree (&reg);
    }

  regex_malloc_track_end (what);

  TEST_COMPARE (ret_comp, 0);

  /* regexec might recover from the failure, and it reports the ones it can
     not recover from as REG_NOMATCH.  */
  if (!regex_malloc_injected () || ret != REG_NOMATCH)
    check_match (t, ret, match);
}

static int
do_test (void)
{
  for (size_t i = 0; i < array_length (test_cases); ++i)
    {
      const struct test_case *t = &test_cases[i];
      xsetlocale (LC_ALL, t->locale);

      /* Perform the allocations done on the first use of the locale, which
	 are not released by regfree.  */
      regex_t reg;
      TEST_COMPARE (regcomp (&reg, t->regexp, REG_EXTENDED), 0);
      TEST_COMPARE (regexec (&reg, t->string, 0, NULL, 0), 0);
      regfree (&reg);

      unsigned int count = regex_malloc_run (run_test, (void *) t);
      printf ("info: \"%s\" on \"%s\": %u allocations\n", t->regexp,
	      t->string, count);
      TEST_VERIFY (count > 0);
    }

  return 0;
}

#include <support/test-driver.c>
