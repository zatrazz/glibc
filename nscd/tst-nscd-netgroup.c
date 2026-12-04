/* Netgroup enumeration through the nscd shared cache (bugs 31572, 33582).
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
#include <netdb.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <support/check.h>
#include <support/namespace.h>
#include <support/nscd_test.h>
#include <support/support.h>
#include <support/xstdio.h>
#include <support/xunistd.h>

/* Number of triples in the "big" and "decoy" netgroups.  */
enum { ntriples = 64 };

/* Length of the host name in the "long" netgroup.  Larger than the
   1024-byte buffer used by getnetgrent.  */
enum { long_host_len = 2000 };

struct triple
{
  char host[64];
  char user[64];
  char domain[64];
};

/* Fill *T with the expected entry I of the netgroup with PREFIX.  Some
   fields are empty, which getnetgrent reports as NULL.  */
static void
expected (const char *prefix, int i, struct triple *t)
{
  if (i % 7 == 3)
    t->host[0] = '\0';
  else
    snprintf (t->host, sizeof (t->host), "%shost-%03d", prefix, i);
  snprintf (t->user, sizeof (t->user), "%suser-%03d", prefix, i);
  if (i % 5 == 1)
    t->domain[0] = '\0';
  else
    snprintf (t->domain, sizeof (t->domain), "%sdomain-%03d", prefix, i);
}

static void
setup_files (void)
{
  FILE *fp = xfopen ("/etc/netgroup", "w");
  fputs ("hero (,batman,) (private,clark,earth)\n", fp);
  static const char *const prefixes[] = { "", "decoy-" };
  static const char *const names[] = { "big", "decoy" };
  for (int g = 0; g < array_length (names); ++g)
    {
      fputs (names[g], fp);
      for (int i = 0; i < ntriples; ++i)
        {
          struct triple t;
          expected (prefixes[g], i, &t);
          fprintf (fp, " (%s,%s,%s)", t.host, t.user, t.domain);
        }
      fputc ('\n', fp);
    }
  fprintf (fp, "long (%0*d,longuser,longdomain)\n", long_host_len, 0);
  xfclose (fp);
}

static void
invalidate_noop (const char *database)
{
}

/* Set to support_nscd_invalidate once nscd is running.  */
static void (*invalidate) (const char *database) = invalidate_noop;

static void
check_string (const char *what, int i, const char *actual,
              const char *expected)
{
  if (expected[0] == '\0')
    expected = NULL;
  if (actual == NULL && expected == NULL)
    return;
  if (actual == NULL || expected == NULL || strcmp (actual, expected) != 0)
    {
      support_record_failure ();
      printf ("error: entry %d: %s is \"%s\", expected \"%s\"\n", i, what,
              actual ?: "(null)", expected ?: "(null)");
    }
}

static void
check_entry (const char *prefix, int i, const char *host, const char *user,
             const char *domain)
{
  struct triple t;
  expected (prefix, i, &t);
  check_string ("host", i, host, t.host);
  check_string ("user", i, user, t.user);
  check_string ("domain", i, domain, t.domain);
}

static void
check_in_buffer (int i, const char *p, const char *buf, size_t buflen)
{
  if (p != NULL && (p < buf || p >= buf + buflen))
    {
      support_record_failure ();
      printf ("error: entry %d: %p is outside the buffer [%p, %p)\n",
              i, p, buf, buf + buflen);
    }
}

static void
enumerate_group (void *closure)
{
  const char *group = closure;
  TEST_COMPARE (setnetgrent (group), 1);
  char *host, *user, *domain;
  int n = 0;
  while (getnetgrent (&host, &user, &domain))
    ++n;
  TEST_COMPARE (n, ntriples);
  endnetgrent ();
}

/* Replace the nscd netgroup cache with the entry for GROUP.  After the
   invalidation the cache is empty, so the new record is placed at the
   start of the data area, where the previous first record was.  */
static void
reset_cache_with (const char *group)
{
  invalidate ("netgroup");
  support_isolate_in_subprocess (enumerate_group, (void *) group);
}

/* getnetgrent_r must store the strings in the caller's buffer, and the
   results must stay valid after other netgroup calls (bug 31572).  */
static void
test_buffer (void)
{
  reset_cache_with ("big");

  static struct
  {
    char buf[128];
    char *host, *user, *domain;
  } results[ntriples];

  TEST_COMPARE (setnetgrent ("big"), 1);
  for (int i = 0; i < ntriples; ++i)
    {
      memset (results[i].buf, 0xcc, sizeof (results[i].buf));
      TEST_COMPARE (getnetgrent_r (&results[i].host, &results[i].user,
                                   &results[i].domain, results[i].buf,
                                   sizeof (results[i].buf)), 1);
      check_in_buffer (i, results[i].host, results[i].buf,
                       sizeof (results[i].buf));
      check_in_buffer (i, results[i].user, results[i].buf,
                       sizeof (results[i].buf));
      check_in_buffer (i, results[i].domain, results[i].buf,
                       sizeof (results[i].buf));
      check_entry ("", i, results[i].host, results[i].user,
                   results[i].domain);
    }
  {
    char buf[128];
    char *host, *user, *domain;
    TEST_COMPARE (getnetgrent_r (&host, &user, &domain, buf, sizeof (buf)),
                  0);
  }
  endnetgrent ();

  /* Let another process reuse the cache memory of "big".  */
  reset_cache_with ("decoy");
  TEST_VERIFY (innetgr ("hero", NULL, "batman", NULL));

  for (int i = 0; i < ntriples; ++i)
    check_entry ("", i, results[i].host, results[i].user, results[i].domain);
}

/* The enumeration must not change if nscd reuses the cache memory in
   the middle of it (bug 33582).  */
static void
test_iteration_gc (void)
{
  reset_cache_with ("big");

  TEST_COMPARE (setnetgrent ("big"), 1);
  char *host, *user, *domain;
  int i = 0;
  for (; i < ntriples / 2; ++i)
    {
      TEST_COMPARE (getnetgrent (&host, &user, &domain), 1);
      check_entry ("", i, host, user, domain);
    }

  reset_cache_with ("decoy");

  for (; i < ntriples; ++i)
    {
      TEST_COMPARE (getnetgrent (&host, &user, &domain), 1);
      check_entry ("", i, host, user, domain);
    }
  TEST_COMPARE (getnetgrent (&host, &user, &domain), 0);
  endnetgrent ();
}

/* A buffer that is too small fails with ERANGE, and the caller can
   retry the same entry with a larger buffer.  */
static void
test_erange (void)
{
  reset_cache_with ("big");
  /* Cache "long" in addition to "big".  */
  {
    TEST_COMPARE (setnetgrent ("long"), 1);
    endnetgrent ();
  }

  TEST_COMPARE (setnetgrent ("long"), 1);
  char *host, *user, *domain;
  char small[64];
  errno = 0;
  TEST_COMPARE (getnetgrent_r (&host, &user, &domain, small, sizeof (small)),
                0);
  TEST_COMPARE (errno, ERANGE);

  /* The 1024-byte buffer used by getnetgrent is too small, too.  */
  errno = 0;
  TEST_COMPARE (getnetgrent (&host, &user, &domain), 0);
  TEST_COMPARE (errno, ERANGE);

  char *large = xmalloc (long_host_len + 100);
  TEST_COMPARE (getnetgrent_r (&host, &user, &domain, large,
                               long_host_len + 100), 1);
  check_in_buffer (0, host, large, long_host_len + 100);
  TEST_COMPARE (strlen (host), long_host_len);
  TEST_COMPARE_STRING (user, "longuser");
  TEST_COMPARE_STRING (domain, "longdomain");
  TEST_COMPARE (getnetgrent_r (&host, &user, &domain, large,
                               long_host_len + 100), 0);
  endnetgrent ();
  free (large);
}

static void
all_tests (void *ignored)
{
  test_buffer ();
  test_iteration_gc ();
  test_erange ();
}

/* State shared by the two halves of a test that runs across an nscd
   restart.  */
static struct
{
  char buf[128];
  char *host, *user, *domain;
} first_entry;

/* Run FIRST in a subprocess, stop nscd, and run SECOND in the same
   subprocess.  nscd is restarted afterwards.  */
static void
run_across_nscd_stop (const char *name, void (*first) (void),
                      void (*second) (void))
{
  printf ("info: running %s\n", name);
  int to_parent[2];
  int to_child[2];
  xpipe (to_parent);
  xpipe (to_child);
  pid_t pid = xfork ();
  if (pid == 0)
    {
      xclose (to_parent[0]);
      xclose (to_child[1]);
      first ();
      char c = 0;
      xwrite (to_parent[1], &c, 1);
      xread (to_child[0], &c, 1);
      second ();
      _exit (0);
    }
  xclose (to_parent[1]);
  xclose (to_child[0]);
  char c;
  xread (to_parent[0], &c, 1);
  support_nscd_stop ();
  xwrite (to_child[1], &c, 1);
  int status;
  xwaitpid (pid, &status, 0);
  if (status != 0)
    {
      support_record_failure ();
      printf ("error: %s: subprocess exited with status %d\n", name, status);
    }
  xclose (to_parent[0]);
  xclose (to_child[1]);
  support_nscd_start ();
}

/* Start an enumeration from the nscd cache.  */
static void
unmap_first (void)
{
  reset_cache_with ("big");
  TEST_COMPARE (setnetgrent ("big"), 1);
  TEST_COMPARE (getnetgrent_r (&first_entry.host, &first_entry.user,
                               &first_entry.domain, first_entry.buf,
                               sizeof (first_entry.buf)), 1);
  check_entry ("", 0, first_entry.host, first_entry.user,
               first_entry.domain);
}

/* With nscd stopped, innetgr discards the stale cache mapping.  The
   enumeration must continue, and the earlier result stays valid.  */
static void
unmap_second (void)
{
  TEST_VERIFY (innetgr ("hero", NULL, "batman", NULL));
  char *host, *user, *domain;
  for (int i = 1; i < ntriples; ++i)
    {
      TEST_COMPARE (getnetgrent (&host, &user, &domain), 1);
      check_entry ("", i, host, user, domain);
    }
  TEST_COMPARE (getnetgrent (&host, &user, &domain), 0);
  endnetgrent ();
  check_entry ("", 0, first_entry.host, first_entry.user,
               first_entry.domain);
}

/* Enumerate a group through nscd.  */
static void
fallback_first (void)
{
  reset_cache_with ("big");
  enumerate_group ((void *) "big");
}

/* With nscd stopped, setnetgrent falls back to the NSS modules.  This
   used to trigger an assertion failure because the nscd data of the
   previous enumeration was still recorded (bug 33460).  */
static void
fallback_second (void)
{
  TEST_COMPARE (setnetgrent ("hero"), 1);
  char *host, *user, *domain;
  TEST_COMPARE (getnetgrent (&host, &user, &domain), 1);
  TEST_COMPARE_STRING (host, NULL);
  TEST_COMPARE_STRING (user, "batman");
  TEST_COMPARE_STRING (domain, NULL);
  endnetgrent ();
}

static int
do_test (void)
{
  setup_files ();

  /* Check the test expectations without nscd.  */
  support_isolate_in_subprocess (all_tests, NULL);

  support_nscd_copy_configuration ();
  support_nscd_start ();
  invalidate = support_nscd_invalidate;

  support_isolate_in_subprocess (all_tests, NULL);
  run_across_nscd_stop ("fallback", fallback_first, fallback_second);
  run_across_nscd_stop ("unmap", unmap_first, unmap_second);

  support_nscd_stop ();

  return 0;
}

#include <support/test-driver.c>
