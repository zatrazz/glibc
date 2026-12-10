/* Test regcomp and regexec with injected allocation failures.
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

/* For each pattern and locale, this test fails every allocation of
   regcomp in turn, and then every allocation of regexec in turn, each in
   a subprocess.  The call must not crash, free memory twice or leak it
   (bug 14780), and it must either report the failure or give the same
   result as without failures.  The patterns cover the main constructs
   of the parser and the matcher, in single-byte and multibyte
   locales.

   regcomp allocates the parse tree nodes in blocks, so most of the
   paths where building the tree fails are only reached if a block is
   full at that point.  The patterns with character sets, which leak if
   they are lost, are also compiled with prefixes of different lengths
   to move the block boundary across them.  */

#include <array_length.h>
#include <locale.h>
#include <regex.h>
#include <stdio.h>
#include <string.h>
#include <support/check.h>
#include <support/support.h>

#include "tst-regex-malloc-common.c"

struct test_case
{
  const char *pattern;
  int cflags;
  const char *string;
};

static const struct test_case tests[] =
  {
    { "abc", 0, "xxabcxx" },
    { "a.c", REG_NEWLINE, "a\nc abc" },
    { "^ab*c$", REG_EXTENDED, "abbbc" },
    { "a+b?c*", REG_EXTENDED | REG_NOSUB, "aaacc" },
    { "(a|bc)*d", REG_EXTENDED, "abcad" },
    { "((a)|b)+c", REG_EXTENDED, "abac" },
    { "(a*)*b", REG_EXTENDED, "aab" },
    { "a{64}", REG_EXTENDED, "aaaa" },
    { "x{2,5}y{0,3}", REG_EXTENDED, "xxxyy" },
    { "\\(a\\)\\{2\\}b", 0, "aab" },
    { "(a)(b)\\2\\1", REG_EXTENDED, "abba" },
    { "\\(a*\\)\\1b", 0, "aaaab" },
    /* Back-references that need the fail stack of set_regs.  */
    { "(a*)(a*)\\1", REG_EXTENDED, "aaaa" },
    { "(a|aa)+\\1", REG_EXTENDED, "aaaa" },
    { "\\<wo\\w*\\>", 0, "a word" },
    { "\\bfo\\B.", 0, "foo" },
    { "\\`a\\'", 0, "a" },
    { "\\s\\S\\W", 0, " a." },
    { "[[:alpha:]]+[^[:digit:]]", REG_EXTENDED, "ab1c" },
    { "[a-bc-de-fg-hi-jk-lm-no-pq-rs-t]+", REG_EXTENDED, "mnop" },
    { "[[.a.][=e=]x-z]", 0, "e" },
    { "[^a-z]", REG_ICASE, "aB1" },
    { "[[:upper:]]b", REG_ICASE | REG_EXTENDED, "Ab" },
    /* U+00DF, U+00E4, U+00F6, U+00E5 and U+00E9 in UTF-8, which are
       other characters (or invalid ranges) in the other locales.  */
    { "Stra\xc3\x9f" "e", REG_ICASE, "STRASSE stra\xc3\x9f" "e" },
    { "[\xc3\xa4-\xc3\xb6]+", REG_EXTENDED, "x\xc3\xa5\xc3\xa4" },
    { ".\xc3\xa9.", REG_EXTENDED, "a\xc3\xa9z" },
    { "^[ab]*(c)$", REG_ICASE | REG_EXTENDED, "abAc" },
  };

static const char *const locales[] =
  { "C", "en_US.UTF-8", "de_DE.ISO-8859-1", "ja_JP.EUC-JP" };

/* Patterns compiled with prefixes, with REG_EXTENDED, and matched
   against the same prefix followed by STRING.  */
static const struct test_case prefixed_tests[] =
  {
    { "[ab]|[cd]e", 0, "a" },
    { "([ab]c)+", 0, "a" },
    { "[ab]{2,3}d", 0, "a" },
    { "\\w\\b[[:alpha:]]", 0, "a" },
    { "(\\W|[x-z])*", 0, "a" },
    { "\\wb", 0, "ab" },
  };

struct run_args
{
  const struct test_case *tc;
  const char *locale;
  /* Inject the failures in regexec instead of regcomp.  */
  bool fail_regexec;
  /* The result without failures.  */
  int expected_ret;
  regmatch_t expected_match[3];
};

/* Run regcomp and regexec, failing the allocation number
   regex_malloc->failing_allocation of one of them.  */
static void
run_test (void *closure)
{
  const struct run_args *a = closure;
  char what[128];
  snprintf (what, sizeof (what), "\"%s\" (locale %s, %s)", a->tc->pattern,
	    a->locale, a->fail_regexec ? "regexec" : "regcomp");

  regex_t re;
  regmatch_t match[3];
  memset (match, 0xff, sizeof (match));

  regex_malloc_track_begin ();
  if (!a->fail_regexec)
    regex_malloc_inject_begin ();
  int ret = regcomp (&re, a->tc->pattern, a->tc->cflags);
  regex_malloc_inject_end ();
  if (ret == 0)
    {
      if (a->fail_regexec)
	regex_malloc_inject_begin ();
      ret = regexec (&re, a->tc->string, array_length (match), match, 0);
      regex_malloc_inject_end ();
      regfree (&re);
    }
  regex_malloc_track_end (what);

  /* regcomp reports an allocation failure as REG_ESPACE, and regexec
     reports all errors as REG_NOMATCH.  */
  if (regex_malloc_injected ()
      && (ret == REG_ESPACE || (a->fail_regexec && ret == REG_NOMATCH)))
    return;

  if (ret != a->expected_ret
      || (ret == 0 && (a->tc->cflags & REG_NOSUB) == 0
	  && memcmp (match, a->expected_match, sizeof (match)) != 0))
    {
      support_record_failure ();
      printf ("error: %s, failing allocation %u: result %d [%d, %d],"
	      " expected %d [%d, %d]\n", what,
	      regex_malloc->failing_allocation, ret, (int) match[0].rm_so,
	      (int) match[0].rm_eo, a->expected_ret,
	      (int) a->expected_match[0].rm_so,
	      (int) a->expected_match[0].rm_eo);
    }
}

/* Compute the expected result of A, which also performs the
   allocations done on the first use of the locale.  A pattern might not
   be valid in all the locales.  */
static void
compute_expected (struct run_args *a)
{
  regex_t re;
  memset (a->expected_match, 0xff, sizeof (a->expected_match));
  a->expected_ret = regcomp (&re, a->tc->pattern, a->tc->cflags);
  if (a->expected_ret == 0)
    {
      a->expected_ret = regexec (&re, a->tc->string,
				 array_length (a->expected_match),
				 a->expected_match, 0);
      regfree (&re);
    }
  TEST_VERIFY (a->expected_ret != REG_ESPACE);
}

static int
do_test (void)
{
  for (size_t l = 0; l < array_length (locales); ++l)
    {
      xsetlocale (LC_ALL, locales[l]);
      for (size_t i = 0; i < array_length (tests); ++i)
	{
	  struct run_args a = { .tc = &tests[i], .locale = locales[l] };
	  compute_expected (&a);
	  unsigned int count_regcomp = regex_malloc_run (run_test, &a);
	  a.fail_regexec = true;
	  unsigned int count_regexec = regex_malloc_run (run_test, &a);
	  printf ("info: pattern \"%s\" (locale %s): %u regcomp and %u regexec"
		  " allocations\n", a.tc->pattern, a.locale, count_regcomp,
		  count_regexec);
	}
    }

  /* Each prefix of x characters adds two nodes, and z* adds three.  */
  xsetlocale (LC_ALL, "en_US.UTF-8");
  for (size_t i = 0; i < array_length (prefixed_tests); ++i)
    for (int odd = 0; odd < 2; ++odd)
      for (int len = 0; len <= 16; ++len)
	{
	  char pattern[64];
	  snprintf (pattern, sizeof (pattern), "%.*s%s%s", len,
		    "xxxxxxxxxxxxxxxx", odd ? "z*" : "",
		    prefixed_tests[i].pattern);
	  char string[64];
	  snprintf (string, sizeof (string), "%.*s%s", len,
		    "xxxxxxxxxxxxxxxx", prefixed_tests[i].string);
	  struct test_case tc = { pattern, REG_EXTENDED, string };
	  struct run_args a = { .tc = &tc, .locale = "en_US.UTF-8" };
	  compute_expected (&a);
	  TEST_COMPARE (a.expected_ret == 0 || a.expected_ret == REG_NOMATCH,
			true);
	  regex_malloc_run (run_test, &a);
	}

  return 0;
}

#include <support/test-driver.c>
