/* Test regcomp with deeply nested patterns (bug 30833).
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

/* regcomp computed the epsilon closures of the DFA nodes recursively,
   with a recursion as deep as the longest chain of epsilon transitions,
   so a long pattern could exhaust the stack.  The patterns are compiled
   in a thread with a small stack, so they do not need to be large.  */

#include <regex.h>
#include <stdlib.h>
#include <string.h>
#include <support/check.h>
#include <support/support.h>
#include <support/xthread.h>

/* The number of optional elements in the pattern "a?a?...a?b".  The
   epsilon closure of each optional element includes the next one, so
   the chain of epsilon transitions is as long as the pattern.  */
enum { optional_count = 3000 };

static void *
optional_chain_thread (void *closure)
{
  char *pattern = xmalloc (2 * optional_count + 2);
  for (int i = 0; i < optional_count; ++i)
    memcpy (pattern + 2 * i, "a?", 2);
  strcpy (pattern + 2 * optional_count, "b");

  regex_t re;
  TEST_COMPARE (regcomp (&re, pattern, REG_EXTENDED | REG_NOSUB), 0);
  TEST_COMPARE (regexec (&re, "xaaab", 0, NULL, 0), 0);
  TEST_COMPARE (regexec (&re, "xaaa", 0, NULL, 0), REG_NOMATCH);
  regfree (&re);
  free (pattern);
  return NULL;
}

static int
do_test (void)
{
  pthread_attr_t attr;
  xpthread_attr_init (&attr);
  support_set_small_thread_stack_size (&attr, false);
  xpthread_join (xpthread_create (&attr, optional_chain_thread, NULL));
  xpthread_attr_destroy (&attr);
  return 0;
}

#include <support/test-driver.c>
