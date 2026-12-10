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

/* regcomp parses the subexpressions recursively, and it computed the
   epsilon closures of the DFA nodes recursively, with a recursion as
   deep as the longest chain of epsilon transitions.  A long pattern
   could exhaust the stack in both cases.  The nesting depth of the
   subexpressions is now limited, and the epsilon closures are computed
   without recursion.  The patterns are compiled in threads with a
   limited stack, so they do not need to be large.  */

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

/* Compile COUNT nested subexpressions around "a", with OPEN and CLOSE
   as the parentheses, and return the result of regcomp.  */
static int
compile_nested (int count, const char *open, const char *close,
		int cflags)
{
  size_t open_len = strlen (open);
  size_t close_len = strlen (close);
  char *pattern = xmalloc (count * (open_len + close_len) + 2);
  char *p = pattern;
  for (int i = 0; i < count; ++i)
    p = mempcpy (p, open, open_len);
  *p++ = 'a';
  for (int i = 0; i < count; ++i)
    p = mempcpy (p, close, close_len);
  *p = '\0';

  regex_t re;
  int ret = regcomp (&re, pattern, cflags);
  if (ret == 0)
    {
      TEST_COMPARE (regexec (&re, "xa", 0, NULL, 0), 0);
      TEST_COMPARE (regexec (&re, "x", 0, NULL, 0), REG_NOMATCH);
      regfree (&re);
    }
  free (pattern);
  return ret;
}

static void *
nested_thread (void *closure)
{
  /* The nesting depth is limited to 1000.  */
  TEST_COMPARE (compile_nested (1000, "(", ")", REG_EXTENDED), 0);
  TEST_COMPARE (compile_nested (1001, "(", ")", REG_EXTENDED), REG_ESIZE);
  TEST_COMPARE (compile_nested (100000, "(", ")", REG_EXTENDED), REG_ESIZE);
  TEST_COMPARE (compile_nested (1000, "\\(", "\\)", 0), 0);
  TEST_COMPARE (compile_nested (100000, "\\(", "\\)", 0), REG_ESIZE);
  return NULL;
}

static int
do_test (void)
{
  pthread_attr_t attr;
  xpthread_attr_init (&attr);
  support_set_small_thread_stack_size (&attr, false);
  xpthread_join (xpthread_create (&attr, optional_chain_thread, NULL));

  /* The parser needs about 700 bytes of stack for each level on
     aarch64, and the 100000 levels would need much more than this.  */
  xpthread_attr_setstacksize (&attr, 4 * 1024 * 1024);
  xpthread_join (xpthread_create (&attr, nested_thread, NULL));
  xpthread_attr_destroy (&attr);
  return 0;
}

#include <support/test-driver.c>
