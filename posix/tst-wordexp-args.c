/* Test wordexp expansion of $@ where no field splitting is done (BZ 35043).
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

/* The testsuite runs this with the positional parameters "1", "+" and
   "2" (see tst-wordexp-args-ARGS in the Makefile).  Where wordexp
   does no field splitting (arithmetic expansion and the word of a
   parameter expansion), $@ expands to the parameters joined by spaces,
   "1 + 2".  It used to be expanded as "$@" there, which dereferenced a
   null word list and crashed with two or more positional parameters.  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wordexp.h>

#include <array_length.h>
#include <support/check.h>

static void
check (const char *words, size_t wordc, const char *const wordv[])
{
  wordexp_t we = { 0 };

  int ret = wordexp (words, &we, 0);
  if (ret != 0)
    {
      support_record_failure ();
      printf ("error: wordexp (\"%s\") returned %d\n", words, ret);
      return;
    }
  TEST_COMPARE (we.we_wordc, wordc);
  for (size_t i = 0; i < wordc && i < we.we_wordc; i++)
    TEST_COMPARE_STRING (we.we_wordv[i], wordv[i]);
  TEST_VERIFY (we.we_wordv[we.we_wordc] == NULL);

  wordfree (&we);
}

#define CHECK(words, ...)						\
  ({									\
    static const char *const expected[] = { __VA_ARGS__ };		\
    check (words, array_length (expected), expected);			\
  })

static int
do_test (int argc, char *argv[])
{
  /* Make sure the positional parameters are the expected ones.  */
  TEST_COMPARE (argc, 4);
  if (argc != 4 || strcmp (argv[1], "1") != 0 || strcmp (argv[2], "+") != 0
      || strcmp (argv[3], "2") != 0)
    FAIL_UNSUPPORTED ("test must be run with the arguments: 1 + 2");

  /* Field splitting is done for these, so each parameter is a field.  */
  CHECK ("$@", "1", "+", "2");
  CHECK ("\"$@\"", "1", "+", "2");
  CHECK ("x\"$@\"y", "x1", "+", "2y");
  CHECK ("${#@}", "3");

  /* Arithmetic expansion.  */
  CHECK ("$(($@))", "3");
  CHECK ("$((10*($@)))", "30");
  CHECK ("$[$@]", "3");
  CHECK ("\"$(($@))\"", "3");

  /* The joined parameters are not a valid expression twice over.  */
  {
    wordexp_t we = { 0 };
    TEST_COMPARE (wordexp ("$(($@ $@))", &we, 0), WRDE_SYNTAX);
  }

  /* The word of a parameter expansion.  The joined value of an unquoted
     expansion is then subject to field splitting.  */
  unsetenv ("x");
  CHECK ("${x:-$@}", "1", "+", "2");
  CHECK ("${x:-\"$@\"}", "1", "+", "2");
  /* POSIX asks for separate fields here, as bash does.  wordexp
     cannot generate several fields from the word of a parameter
     expansion, so it is only checked not to fail.  */
  {
    wordexp_t we = { 0 };
    TEST_COMPARE (wordexp ("\"${x:-$@}\"", &we, 0), 0);
    wordfree (&we);
  }
  check ("${x#$@}", 0, NULL);

  setenv ("x", "set", 1);
  CHECK ("${x:+$@}", "1", "+", "2");

  setenv ("x", "1 + 2 tail", 1);
  CHECK ("${x#$@}", "tail");
  CHECK ("\"${x#$@}\"", " tail");

  unsetenv ("x");
  CHECK ("${x=$@}", "1", "+", "2");
  TEST_COMPARE_STRING (getenv ("x"), "1 + 2");

  unsetenv ("x");
  return 0;
}

#define TEST_FUNCTION_ARGV do_test
#include <support/test-driver.c>
