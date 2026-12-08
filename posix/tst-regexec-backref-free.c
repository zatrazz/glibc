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
   interposed to track all the blocks allocated between regcomp and regfree,
   so an invalid free or a leak is detected without depending on the malloc
   consistency checks.  */

#include <array_length.h>
#include <errno.h>
#include <locale.h>
#include <regex.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <support/check.h>
#include <support/support.h>

extern __typeof (malloc) __libc_malloc;
extern __typeof (calloc) __libc_calloc;
extern __typeof (realloc) __libc_realloc;
extern __typeof (free) __libc_free;

/* Blocks allocated while TRACKING is set and not yet freed.  */
enum { max_blocks = 8192 };
static void *blocks[max_blocks];
static size_t nblocks;
static bool tracking;

/* Number of blocks that did not fit in BLOCKS, and number of calls to free
   or realloc with a pointer that is not in BLOCKS.  */
static unsigned int overflows;
static unsigned int invalid_frees;

/* If INJECTING is set, the allocation number FAILING_ALLOCATION fails.  */
static bool injecting;
static unsigned int allocation_count;
static unsigned int failing_allocation;

static bool
fail_this_allocation (void)
{
  if (!injecting || allocation_count++ != failing_allocation)
    return false;
  errno = ENOMEM;
  return true;
}

static void *
add_block (void *ptr)
{
  if (tracking && ptr != NULL)
    {
      if (nblocks < max_blocks)
	blocks[nblocks++] = ptr;
      else
	++overflows;
    }
  return ptr;
}

/* Return false if PTR is not a live block.  */
static bool
remove_block (void *ptr)
{
  if (!tracking || ptr == NULL)
    return true;
  for (size_t i = nblocks; i-- > 0; )
    if (blocks[i] == ptr)
      {
	blocks[i] = blocks[--nblocks];
	return true;
      }
  ++invalid_frees;
  return false;
}

void *
malloc (size_t size)
{
  return fail_this_allocation () ? NULL : add_block (__libc_malloc (size));
}

void *
calloc (size_t a, size_t b)
{
  return fail_this_allocation () ? NULL : add_block (__libc_calloc (a, b));
}

void *
realloc (void *ptr, size_t size)
{
  /* The regex code does not call realloc with a zero size, so PTR is only
     released if the call succeeds.  */
  if (fail_this_allocation () || !remove_block (ptr))
    return NULL;
  void *newptr = __libc_realloc (ptr, size);
  add_block (newptr != NULL ? newptr : ptr);
  return newptr;
}

void
free (void *ptr)
{
  /* Ignore invalid calls, so the test can proceed and report them.  */
  if (remove_block (ptr))
    __libc_free (ptr);
}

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

/* Run the test failing the allocation number INJECT_AT of regexec.  Return
   false if regexec performs fewer allocations.  */
static bool
run_test (const struct test_case *t, unsigned int inject_at)
{
  regex_t reg;
  regmatch_t match[3];

  nblocks = overflows = invalid_frees = 0;
  allocation_count = 0;
  failing_allocation = inject_at;

  tracking = true;
  int ret_comp = regcomp (&reg, t->regexp, REG_EXTENDED);
  int ret = -1;
  if (ret_comp == 0)
    {
      injecting = true;
      ret = regexec (&reg, t->string, array_length (match), match, 0);
      injecting = false;
      regfree (&reg);
    }
  tracking = false;

  TEST_COMPARE (ret_comp, 0);
  bool injected = allocation_count > inject_at;

  /* regexec might recover from the failure, and it reports the ones it can
     not recover from as REG_NOMATCH.  */
  if (!injected || ret != REG_NOMATCH)
    check_match (t, ret, match);

  TEST_COMPARE (invalid_frees, 0);
  TEST_COMPARE (nblocks, 0);
  TEST_COMPARE (overflows, 0);

  if (invalid_frees != 0 || nblocks != 0)
    printf ("info: \"%s\" on \"%s\": failed allocation %u\n", t->regexp,
	    t->string, inject_at);

  return injected;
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

      unsigned int inject_at = 0;
      while (run_test (t, inject_at))
	++inject_at;
      printf ("info: \"%s\" on \"%s\": %u allocations\n", t->regexp,
	      t->string, inject_at);
      TEST_VERIFY (inject_at > 0);
    }

  return 0;
}

#include <support/test-driver.c>
