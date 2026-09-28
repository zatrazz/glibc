/* Check pthread_create after a pthread_cancel of the calling thread
   (BZ 34783).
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
#include <sys/single_threaded.h>
#include <time.h>
#include <unistd.h>
#include <support/check.h>
#include <support/timespec.h>
#include <support/xthread.h>
#include <support/xtime.h>

#define SETUID_TIMEOUT 10

static void *
thread_func (void *closure)
{
  /* setuid has to change the credentials of the main thread too.  */
  if (setuid (getuid ()) != 0)
    FAIL_EXIT1 ("setuid: %m");
  return NULL;
}

static int
do_test (void)
{
  /* Disable cancellation so the request stays pending.  */
  TEST_COMPARE (pthread_setcancelstate (PTHREAD_CANCEL_DISABLE, NULL), 0);
  TEST_COMPARE (pthread_cancel (pthread_self ()), 0);

  pthread_t thr = xpthread_create (NULL, thread_func, NULL);

  TEST_VERIFY (!__libc_single_threaded);

  /* If the process was not switched to multi-threaded mode, setuid
     either terminates the process or never returns.  */
  struct timespec deadline = timespec_add (xclock_now (CLOCK_MONOTONIC),
					   make_timespec (SETUID_TIMEOUT, 0));
  int r = pthread_clockjoin_np (thr, NULL, CLOCK_MONOTONIC, &deadline);
  if (r == ETIMEDOUT)
    FAIL_EXIT1 ("setuid did not return in %d seconds", SETUID_TIMEOUT);
  TEST_COMPARE (r, 0);

  return 0;
}

#include <support/test-driver.c>
