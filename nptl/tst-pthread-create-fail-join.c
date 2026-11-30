/* Check pthread_join and pthread_detach on the handle of a failed
   pthread_create.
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

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdbool.h>
#include <stdio.h>
#include <sys/resource.h>
#include <support/check.h>
#include <support/xthread.h>

/* The stack cache size is 4 MiB (glibc.pthread.stack_cache_size), so the
   stack of a failed pthread_create stays in the cache.  If each pthread_join
   or pthread_detach queued it again, the cache would go over its limit after
   a few attempts and unmap the TCB the next call uses.  */
enum
{
  stack_size = 1024 * 1024,
  attempts = 16
};

static void *
noop (void *closure)
{
  return NULL;
}

/* Return false if pthread_create did not fail as expected.  */
static bool
do_one_test (pthread_attr_t *attr, int expected, bool join)
{
  printf ("info: %s\n", join ? "pthread_join" : "pthread_detach");
  for (int i = 0; i < attempts; i++)
    {
      pthread_t thr;
      int ret = pthread_create (&thr, attr, noop, NULL);
      if (ret == 0)
	{
	  xpthread_join (thr);
	  return false;
	}
      TEST_COMPARE (ret, expected);

      /* This is undefined, since pthread_create failed, but glibc stores
	 the handle before it creates the thread, and programs that do not
	 check the result of pthread_create use it.  */
      if (join)
	TEST_COMPARE (pthread_join (thr, NULL), 0);
      else
	TEST_COMPARE (pthread_detach (thr), 0);
    }
  return true;
}

static int
do_test (void)
{
  pthread_attr_t attr;
  xpthread_attr_init (&attr);
  xpthread_attr_setstacksize (&attr, stack_size);

  /* Thread setup failure: the thread starts, but setting an empty affinity
     mask fails, so it exits before it runs the start routine.  */
  {
    puts ("info: setup failure");
    cpu_set_t none;
    CPU_ZERO (&none);
    if (sched_setaffinity (0, sizeof none, &none) == 0)
      FAIL_EXIT1 ("sched_setaffinity with an empty mask succeeded");
    TEST_COMPARE (errno, EINVAL);
    pthread_attr_t affinity_attr;
    xpthread_attr_init (&affinity_attr);
    xpthread_attr_setstacksize (&affinity_attr, stack_size);
    xpthread_attr_setaffinity_np (&affinity_attr, sizeof none, &none);
    for (int join = 0; join < 2; join++)
      TEST_VERIFY (do_one_test (&affinity_attr, EINVAL, join));
    xpthread_attr_destroy (&affinity_attr);
  }

  /* Thread creation failure: make clone fail with EAGAIN.  The process
     count of the user is at least 2 (this test and the test driver).  */
  {
    puts ("info: clone failure");
    struct rlimit orig;
    if (getrlimit (RLIMIT_NPROC, &orig) != 0)
      FAIL_EXIT1 ("getrlimit (RLIMIT_NPROC): %m");
    struct rlimit one = { .rlim_cur = 1, .rlim_max = orig.rlim_max };
    if (setrlimit (RLIMIT_NPROC, &one) != 0)
      FAIL_UNSUPPORTED ("setrlimit (RLIMIT_NPROC): %m");
    bool failed = true;
    for (int join = 0; join < 2 && failed; join++)
      failed = do_one_test (&attr, EAGAIN, join);
    if (setrlimit (RLIMIT_NPROC, &orig) != 0)
      FAIL_EXIT1 ("setrlimit (RLIMIT_NPROC): %m");
    if (!failed)
      FAIL_UNSUPPORTED ("RLIMIT_NPROC does not limit thread creation"
			" (privileged process?)");
  }

  xpthread_attr_destroy (&attr);

  return 0;
}

#include <support/test-driver.c>
