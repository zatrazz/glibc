/* Test the users of the PROCMAP_QUERY ioctl.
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

#include <array_length.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <procmap-query.h>
#include <stackinfo.h>
#include <support/check.h>
#include <support/namespace.h>
#include <support/support.h>
#include <support/xunistd.h>

/* The default Linux stack guard gap in pages, which pthread_getattr_np
   assumes.  */
#define STACK_GUARD_GAP_PAGES 256

static size_t pagesize;

/* Return true if PROCMAP_QUERY works on /proc/self/maps.  */
static bool
procmap_query_works (void)
{
  int fd = xopen ("/proc/self/maps", O_RDONLY, 0);
  struct procmap_query q;
  int r = procmap_query (fd, (uintptr_t) &q, 0, &q);
  xclose (fd);
  if (r != 0 && r != -ENOTTY)
    printf ("info: PROCMAP_QUERY failed: %s\n", strerror (-r));
  return r == 0;
}

/* Install the seccomp FILTER of LEN instructions.  Return false if seccomp
   is not available.  */
static bool
install_filter (struct sock_filter *filter, size_t len)
{
  struct sock_fprog prog =
    {
      .len = len,
      .filter = filter,
    };
  if (prctl (PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0
      || prctl (PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &prog) != 0)
    {
      printf ("info: cannot install a seccomp filter: %m\n");
      return false;
    }
  return true;
}

/* Make PROCMAP_QUERY fail with ENOTTY, as on Linux 6.10 and earlier.
   Return false if seccomp is not available.  */
static bool
disable_procmap_query (void)
{
  /* The low half of the 64-bit request argument.  */
  enum
  {
    request_offset = offsetof (struct seccomp_data, args[1])
#if __BYTE_ORDER == __BIG_ENDIAN
		     + sizeof (uint32_t)
#endif
  };
  struct sock_filter filter[] =
    {
      BPF_STMT (BPF_LD | BPF_W | BPF_ABS, offsetof (struct seccomp_data, nr)),
      BPF_JUMP (BPF_JMP | BPF_JEQ | BPF_K, __NR_ioctl, 0, 3),
      BPF_STMT (BPF_LD | BPF_W | BPF_ABS, request_offset),
      BPF_JUMP (BPF_JMP | BPF_JEQ | BPF_K, PROCMAP_QUERY, 0, 1),
      BPF_STMT (BPF_RET | BPF_K, SECCOMP_RET_ERRNO | ENOTTY),
      BPF_STMT (BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
    };
  if (!install_filter (filter, array_length (filter)))
    return false;
  TEST_VERIFY_EXIT (!procmap_query_works ());
  return true;
}

/* Make opening any file fail with ENOENT, as if /proc were not mounted.
   Return false if seccomp is not available.  */
static bool
disable_open (void)
{
  struct sock_filter filter[] =
    {
      BPF_STMT (BPF_LD | BPF_W | BPF_ABS, offsetof (struct seccomp_data, nr)),
#ifdef __NR_open
      BPF_JUMP (BPF_JMP | BPF_JEQ | BPF_K, __NR_open, 2, 0),
#endif
      BPF_JUMP (BPF_JMP | BPF_JEQ | BPF_K, __NR_openat, 1, 0),
      BPF_STMT (BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
      BPF_STMT (BPF_RET | BPF_K, SECCOMP_RET_ERRNO | ENOENT),
    };
  return install_filter (filter, array_length (filter));
}

/* The results of all checks, to compare them across both methods.  */
struct results
{
  /* The initial thread stack from pthread_getattr_np.  */
  uintptr_t stack_low;
  size_t stack_size;
  /* The same, with a PROT_NONE mapping in the range the stack can grow
     into.  */
  uintptr_t stack_low_none;
  size_t stack_size_none;
  /* The same, with an accessible mapping in that range.  */
  uintptr_t stack_low_gap;
  size_t stack_size_gap;
  /* The same, with an accessible mapping just below the range.  */
  uintptr_t stack_low_gap_below;
  size_t stack_size_gap_below;
};

static void
get_initial_stack (uintptr_t *low, size_t *size)
{
  pthread_attr_t attr;
  TEST_COMPARE (pthread_getattr_np (pthread_self (), &attr), 0);
  void *addr;
  TEST_COMPARE (pthread_attr_getstack (&attr, &addr, size), 0);
  TEST_COMPARE (pthread_attr_destroy (&attr), 0);
  *low = (uintptr_t) addr;
}

/* The address of a page in the range the initial thread stack can grow
   into, chosen by the first run of check_initial_stack, or NULL to skip
   the stack limit check.  */
static void *below_stack;
static bool below_stack_chosen;

/* Get the initial thread stack in *LOW and *SIZE with a page mapped with
   protection PROT at ADDR.  Return false if the page can not be mapped.  */
static bool
get_initial_stack_below (void *addr, int prot, uintptr_t *low, size_t *size)
{
  void *p = mmap (addr, pagesize, prot,
		  MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (p != addr)
    {
      printf ("info: cannot map %p, skipping the stack limit check\n",
	      addr);
      if (p != MAP_FAILED)
	xmunmap (p, pagesize);
      below_stack = NULL;
      return false;
    }
  get_initial_stack (low, size);
  xmunmap (addr, pagesize);
  return true;
}

static void
check_initial_stack (struct results *res)
{
  get_initial_stack (&res->stack_low, &res->stack_size);
  printf ("info: initial thread stack: %#" PRIxPTR " size %zu\n",
	  res->stack_low, res->stack_size);
  uintptr_t local = (uintptr_t) &local;
  TEST_VERIFY (res->stack_low <= local);
  TEST_VERIFY (local < res->stack_low + res->stack_size);

#if _STACK_GROWS_DOWN
  /* glibc limits the reported stack size to the end of the closest
     mapping below the stack, plus the stack guard gap if the mapping is
     accessible.  The text of /proc/self/maps shows it directly, but
     PROCMAP_QUERY has to search for it.  */
  uintptr_t top = res->stack_low + res->stack_size;
  if (!below_stack_chosen)
    {
      below_stack_chosen = true;
      if (res->stack_size >= 2 * 1024 * 1024
	  && res->stack_size <= 1024 * 1024 * 1024)
	below_stack = (void *) ((top - res->stack_size / 2) & -pagesize);
      else
	puts ("info: unusual stack size, skipping the stack limit check");
    }
  if (below_stack == NULL)
    return;

  if (!get_initial_stack_below (below_stack, PROT_NONE,
				&res->stack_low_none, &res->stack_size_none))
    return;
  TEST_COMPARE (res->stack_low_none, (uintptr_t) below_stack + pagesize);
  TEST_COMPARE (res->stack_low_none + res->stack_size_none, top);

  /* The gap would reach the stack mapping itself, which also limits the
     result.  */
  size_t gap = STACK_GUARD_GAP_PAGES * pagesize;
  if (res->stack_size / 2 < 2 * gap)
    {
      puts ("info: stack too small, skipping the stack guard gap check");
      return;
    }
  if (!get_initial_stack_below (below_stack, PROT_READ,
				&res->stack_low_gap, &res->stack_size_gap))
    return;
  TEST_COMPARE (res->stack_low_gap,
		(uintptr_t) below_stack + pagesize + gap);
  TEST_COMPARE (res->stack_low_gap + res->stack_size_gap, top);

  /* A mapping below the lowest address RLIMIT_STACK allows still limits
     the stack with the guard gap.  */
  if (!get_initial_stack_below ((void *) (res->stack_low - pagesize),
				PROT_READ, &res->stack_low_gap_below,
				&res->stack_size_gap_below))
    return;
  TEST_COMPARE (res->stack_low_gap_below, res->stack_low + gap);
  TEST_COMPARE (res->stack_low_gap_below + res->stack_size_gap_below, top);
#endif
}

static void
run_checks (struct results *res)
{
  memset (res, 0, sizeof (*res));
  check_initial_stack (res);
}

static void
compare_results (const struct results *a, const struct results *b)
{
  TEST_COMPARE (a->stack_low, b->stack_low);
  TEST_COMPARE (a->stack_size, b->stack_size);
  TEST_COMPARE (a->stack_low_none, b->stack_low_none);
  TEST_COMPARE (a->stack_size_none, b->stack_size_none);
  TEST_COMPARE (a->stack_low_gap, b->stack_low_gap);
  TEST_COMPARE (a->stack_size_gap, b->stack_size_gap);
  TEST_COMPARE (a->stack_low_gap_below, b->stack_low_gap_below);
  TEST_COMPARE (a->stack_size_gap_below, b->stack_size_gap_below);
}

static struct results with_procmap_query;

/* Run the checks again, with PROCMAP_QUERY failing as on older kernels,
   so glibc parses the text of /proc/self/maps.  */
static void
run_without_procmap_query (void *closure)
{
  if (!disable_procmap_query ())
    return;
  struct results res;
  run_checks (&res);
  compare_results (&with_procmap_query, &res);
}

/* The end of the initial thread stack mapping, or 0 if unknown.  */
static uintptr_t stack_mapping_end;

/* Without /proc/self/maps, pthread_getattr_np takes the top of the stack
   mapping from AT_EXECFN, and only RLIMIT_STACK limits the stack size.  */
static void
run_without_proc (void *closure)
{
  if (!disable_open ())
    return;

  struct rlimit rl;
  TEST_COMPARE (getrlimit (RLIMIT_STACK, &rl), 0);
  pthread_attr_t attr;
  int r = pthread_getattr_np (pthread_self (), &attr);
  if (rl.rlim_cur == RLIM_INFINITY)
    {
      /* There is nothing to bound the stack size.  */
      TEST_COMPARE (r, ENOENT);
      return;
    }
  TEST_COMPARE (r, 0);
  void *addr;
  size_t size;
  TEST_COMPARE (pthread_attr_getstack (&attr, &addr, &size), 0);
  TEST_COMPARE (pthread_attr_destroy (&attr), 0);
  printf ("info: initial thread stack without /proc: %p size %zu\n",
	  addr, size);

  uintptr_t top = with_procmap_query.stack_low
		  + with_procmap_query.stack_size;
  TEST_COMPARE ((uintptr_t) addr + size, top);
  if (stack_mapping_end != 0)
    TEST_COMPARE (size, (rl.rlim_cur - (stack_mapping_end - top))
			& -pagesize);
}

static int
do_test (void)
{
  support_need_proc ("needs /proc/self/maps");
  pagesize = sysconf (_SC_PAGESIZE);

  if (procmap_query_works ())
    {
      int fd = xopen ("/proc/self/maps", O_RDONLY, 0);
      struct procmap_query q;
      TEST_COMPARE (procmap_query (fd, (uintptr_t) &q, 0, &q), 0);
      stack_mapping_end = q.vma_end;
      xclose (fd);
    }
  else
    puts ("info: PROCMAP_QUERY is not supported, testing the fallback only");
  run_checks (&with_procmap_query);

  /* The subprocesses inherit the memory mappings.  */
  support_isolate_in_subprocess (run_without_procmap_query, NULL);
  support_isolate_in_subprocess (run_without_proc, NULL);

  return 0;
}

#include <support/test-driver.c>
