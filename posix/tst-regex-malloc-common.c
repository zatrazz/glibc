/* Allocation failure injection and heap checking for the regex tests.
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

/* This file is included by the tests that check how the regex functions
   handle allocation failures.  It interposes malloc, calloc, realloc and
   free, which the regex functions also use, to:

   - fail one allocation: the allocations made between
     regex_malloc_inject_begin and regex_malloc_inject_end are counted,
     and the one numbered regex_malloc->failing_allocation fails with
     ENOMEM;

   - check the heap: between regex_malloc_track_begin and
     regex_malloc_track_end every block allocated is recorded, a free or
     realloc of a block that is not live (a double free, or a stale or
     foreign pointer) is reported and ignored, and the blocks still live
     at the end are reported as leaks.  The test must release, before
     regex_malloc_track_end, every block allocated after
     regex_malloc_track_begin, and must not release in between a block
     allocated before.

   regex_malloc_run calls the test function in a subprocess, first
   without failures to count its allocations, and then once for each of
   them, failing it.  */

#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <support/check.h>
#include <support/support.h>
#include <support/xunistd.h>
#include <sys/wait.h>

extern __typeof (malloc) __libc_malloc;
extern __typeof (calloc) __libc_calloc;
extern __typeof (realloc) __libc_realloc;
extern __typeof (free) __libc_free;

/* State shared with the subprocesses, allocated with MAP_SHARED.  */
struct regex_malloc_state
{
  /* Number of allocations made while injecting failures.  */
  unsigned int allocation_count;

  /* The allocation that fails, or UINT_MAX.  */
  unsigned int failing_allocation;
};

static struct regex_malloc_state *regex_malloc;

static bool regex_malloc_injecting;
static bool regex_malloc_tracking;

/* The blocks allocated while tracking and not yet freed, with the address
   of the function that allocated them.  */
enum { regex_malloc_max_blocks = 16384 };
static struct
{
  void *ptr;
  void *caller;
} regex_malloc_blocks[regex_malloc_max_blocks];
static size_t regex_malloc_nblocks;

/* Number of blocks that did not fit in regex_malloc_blocks, and number of
   calls to free or realloc with a pointer that is not a live block, with
   the address of the first such caller.  */
static unsigned int regex_malloc_overflows;
static unsigned int regex_malloc_invalid_frees;
static void *regex_malloc_invalid_free_caller;

static bool
fail_this_allocation (void)
{
  if (!regex_malloc_injecting
      || regex_malloc->allocation_count++ != regex_malloc->failing_allocation)
    return false;
  errno = ENOMEM;
  return true;
}

static void *
add_block (void *ptr, void *caller)
{
  if (regex_malloc_tracking && ptr != NULL)
    {
      if (regex_malloc_nblocks < regex_malloc_max_blocks)
	{
	  regex_malloc_blocks[regex_malloc_nblocks].ptr = ptr;
	  regex_malloc_blocks[regex_malloc_nblocks].caller = caller;
	  ++regex_malloc_nblocks;
	}
      else
	++regex_malloc_overflows;
    }
  return ptr;
}

/* Return false if PTR is not a live block.  */
static bool
remove_block (void *ptr, void *caller)
{
  if (!regex_malloc_tracking || ptr == NULL)
    return true;
  for (size_t i = regex_malloc_nblocks; i-- > 0; )
    if (regex_malloc_blocks[i].ptr == ptr)
      {
	regex_malloc_blocks[i] = regex_malloc_blocks[--regex_malloc_nblocks];
	return true;
      }
  if (regex_malloc_invalid_frees++ == 0)
    regex_malloc_invalid_free_caller = caller;
  return false;
}

void *
malloc (size_t size)
{
  if (fail_this_allocation ())
    return NULL;
  return add_block (__libc_malloc (size), __builtin_return_address (0));
}

void *
calloc (size_t a, size_t b)
{
  if (fail_this_allocation ())
    return NULL;
  return add_block (__libc_calloc (a, b), __builtin_return_address (0));
}

void *
realloc (void *ptr, size_t size)
{
  void *caller = __builtin_return_address (0);
  /* The regex code does not call realloc with a zero size, so PTR is only
     released if the call succeeds.  */
  if (fail_this_allocation () || !remove_block (ptr, caller))
    return NULL;
  void *newptr = __libc_realloc (ptr, size);
  add_block (newptr != NULL ? newptr : ptr, caller);
  return newptr;
}

void
free (void *ptr)
{
  /* Ignore invalid calls, so the test can proceed and report them.  */
  if (remove_block (ptr, __builtin_return_address (0)))
    __libc_free (ptr);
}

/* Print the shared object and offset of the address CALLER.  */
static void
regex_malloc_print_caller (const char *what, void *caller)
{
  Dl_info info;
  if (dladdr (caller, &info) != 0 && info.dli_fname != NULL)
    printf ("  %s from %s+%#lx\n", what, info.dli_fname,
	    (unsigned long) ((uintptr_t) caller
			     - (uintptr_t) info.dli_fbase));
  else
    printf ("  %s from %p\n", what, caller);
}

static void
regex_malloc_track_begin (void)
{
  regex_malloc_nblocks = 0;
  regex_malloc_overflows = 0;
  regex_malloc_invalid_frees = 0;
  regex_malloc_tracking = true;
}

/* Stop tracking, and report the invalid frees and the leaks, for the test
   described by WHAT.  */
static void
regex_malloc_track_end (const char *what)
{
  regex_malloc_tracking = false;

  if (regex_malloc_invalid_frees == 0 && regex_malloc_nblocks == 0
      && regex_malloc_overflows == 0)
    return;
  support_record_failure ();
  printf ("error: %s", what);
  if (regex_malloc->failing_allocation != UINT_MAX)
    printf (", failing allocation %u", regex_malloc->failing_allocation);
  puts (":");
  if (regex_malloc_invalid_frees != 0)
    {
      printf ("  %u invalid free(s)\n", regex_malloc_invalid_frees);
      regex_malloc_print_caller ("first", regex_malloc_invalid_free_caller);
    }
  if (regex_malloc_nblocks != 0)
    {
      printf ("  %zu leaked block(s)\n", regex_malloc_nblocks);
      regex_malloc_print_caller ("first allocated",
				 regex_malloc_blocks[0].caller);
    }
  if (regex_malloc_overflows != 0)
    printf ("  %u blocks were not tracked\n", regex_malloc_overflows);
}

static void
regex_malloc_inject_begin (void)
{
  regex_malloc_injecting = true;
}

static void
regex_malloc_inject_end (void)
{
  regex_malloc_injecting = false;
}

/* Return true if the allocation to fail has been reached.  */
static bool
regex_malloc_injected (void)
{
  return regex_malloc->allocation_count > regex_malloc->failing_allocation;
}

/* Call TEST (CLOSURE) in a subprocess, failing the allocation number
   FAILING_ALLOCATION, or none if it is UINT_MAX.  */
static void
regex_malloc_subprocess (void (*test) (void *), void *closure,
			 unsigned int failing_allocation)
{
  regex_malloc->allocation_count = 0;
  regex_malloc->failing_allocation = failing_allocation;
  fflush (stdout);
  pid_t pid = xfork ();
  if (pid == 0)
    {
      test (closure);
      fflush (stdout);
      _exit (0);
    }
  int status;
  xwaitpid (pid, &status, 0);
  if (status != 0)
    {
      support_record_failure ();
      if (WIFSIGNALED (status))
	printf ("error: failing allocation %u: subprocess terminated by"
		" signal %d\n", failing_allocation, WTERMSIG (status));
      else
	printf ("error: failing allocation %u: subprocess exited with"
		" status %d\n", failing_allocation, WEXITSTATUS (status));
    }
}

/* Call TEST (CLOSURE) without allocation failures, and then once for each
   allocation it made between regex_malloc_inject_begin and
   regex_malloc_inject_end, failing it.  Each call runs in a subprocess.
   Return the number of allocations.  */
static unsigned int
regex_malloc_run (void (*test) (void *), void *closure)
{
  if (regex_malloc == NULL)
    regex_malloc = support_shared_allocate (sizeof (*regex_malloc));

  regex_malloc_subprocess (test, closure, UINT_MAX);
  unsigned int count = regex_malloc->allocation_count;
  for (unsigned int i = 0; i < count; ++i)
    regex_malloc_subprocess (test, closure, i);
  return count;
}
