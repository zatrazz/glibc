/* Test ldconfig handling of include cycles and deep include nesting.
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
#include <ldconfig.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <support/capture_subprocess.h>
#include <support/check.h>
#include <support/support.h>
#include <support/temp_file.h>
#include <support/xunistd.h>

static char *ldconfig_path;
static char *tmpdir;
static char *tunconf;

static char *
test_path (const char *name)
{
  return xasprintf ("%s/%s", tmpdir, name);
}

static char *
make_dir (const char *name)
{
  char *path = test_path (name);
  xmkdir (path, 0700);
  add_temp_file (path);
  return path;
}

static void
make_file (const char *name, const char *contents)
{
  char *path = test_path (name);
  support_write_file_string (path, contents);
  add_temp_file (path);
  free (path);
}

/* Run ldconfig in verbose mode (-v) with the library configuration CONFIG and
   the tunables configuration TUNCONF, without updating the cache or creating]
   links.  The -f, -t, and -i avoid touching system files.  */
static struct support_capture_subprocess
run_ldconfig (const char *config, const char *tunconf)
{
  char *argv[] =
    {
      ldconfig_path,
      (char *) "-v",
      (char *) "-N",
      (char *) "-X",
      (char *) "-i",
      (char *) "-f",
      (char *) config,
      (char *) "-t",
      (char *) tunconf,
      NULL
    };
  struct support_capture_subprocess result
    = support_capture_subprogram (ldconfig_path, argv, NULL);
  printf ("info: ldconfig -f %s -t %s, standard error:\n%s",
	  config, tunconf, result.err.buffer);
  support_capture_subprocess_check (&result, config, 0,
				    sc_allow_stdout | sc_allow_stderr);
  /* A configuration file parsed more than once adds its directories again.
     The system directories may be reported as well, for instance if /lib64
     is a symbolic link to /usr/lib64.  */
  char *duplicate = xasprintf ("Path `%s/", tmpdir);
  TEST_VERIFY (strstr (result.err.buffer, duplicate) == NULL);
  free (duplicate);
  return result;
}

/* Return how many times ldconfig reported searching DIR.  */
static int
count_dir (const char *output, const char *dir)
{
  char *needle = xasprintf ("%s: (from ", dir);
  int count = 0;
  for (const char *p = output; (p = strstr (p, needle)) != NULL; ++p)
    if (p == output || p[-1] == '\n')
      ++count;
  free (needle);
  return count;
}

/* A file that includes itself.  */
static void
test_self_include (void)
{
  char *lib = make_dir ("lib-self");
  char *conf = test_path ("self.conf");
  char *contents = xasprintf ("include %s\n%s\n", conf, lib);
  make_file ("self.conf", contents);

  struct support_capture_subprocess result = run_ldconfig (conf, tunconf);
  TEST_COMPARE (count_dir (result.out.buffer, lib), 1);
  TEST_VERIFY (strstr (result.err.buffer, "include nesting") == NULL);
  support_capture_subprocess_free (&result);

  free (contents);
  free (conf);
  free (lib);
}

/* Two files whose include directive matches both of them.  */
static void
test_glob_cycle (void)
{
  free (make_dir ("cycle"));
  char *pattern = test_path ("cycle/*.conf");
  char *libs[2];
  for (int i = 0; i < array_length (libs); ++i)
    {
      char *name = xasprintf ("lib-cycle%d", i);
      libs[i] = make_dir (name);
      free (name);
      name = xasprintf ("cycle/%d.conf", i);
      char *contents = xasprintf ("include %s\n%s\n", pattern, libs[i]);
      make_file (name, contents);
      free (contents);
      free (name);
    }
  char *conf = test_path ("cycle.conf");
  char *contents = xasprintf ("include %s\n", pattern);
  make_file ("cycle.conf", contents);

  struct support_capture_subprocess result = run_ldconfig (conf, tunconf);
  for (int i = 0; i < array_length (libs); ++i)
    {
      TEST_COMPARE (count_dir (result.out.buffer, libs[i]), 1);
      free (libs[i]);
    }
  TEST_VERIFY (strstr (result.err.buffer, "include nesting") == NULL);
  support_capture_subprocess_free (&result);

  free (contents);
  free (conf);
  free (pattern);
}

/* Levels of two files, each including both files of the next level.  Without
   a cycle, the number of paths through the levels still grows exponentially,
   so each file must be parsed only once.  */
enum
{
  dag_levels = 32,
  inner_dag_size = 2,
};
_Static_assert (dag_levels < LDCONFIG_MAX_INCLUDE_DEPTH,
		"DAG fits in include nesting limit");

static void
test_dag (void)
{
  char *libs[dag_levels][inner_dag_size];
  for (int level = 0; level < dag_levels; ++level)
    {
      char *name = xasprintf ("dag%d", level);
      free (make_dir (name));
      free (name);
      char *next = xasprintf ("%s/dag%d/*.conf", tmpdir, level + 1);
      for (int i = 0; i < inner_dag_size; ++i)
	{
	  name = xasprintf ("lib-dag%d-%d", level, i);
	  libs[level][i] = make_dir (name);
	  free (name);
	  name = xasprintf ("dag%d/%d.conf", level, i);
	  char *contents = xasprintf ("include %s\n%s\n", next,
				      libs[level][i]);
	  make_file (name, contents);
	  free (contents);
	  free (name);
	}
      free (next);
    }
  char *conf = test_path ("dag.conf");
  char *contents = xasprintf ("include %s/dag0/*.conf\n", tmpdir);
  make_file ("dag.conf", contents);

  struct support_capture_subprocess result = run_ldconfig (conf, tunconf);
  for (int level = 0; level < dag_levels; ++level)
    for (int i = 0; i < inner_dag_size; ++i)
      {
	TEST_COMPARE (count_dir (result.out.buffer, libs[level][i]), 1);
	free (libs[level][i]);
      }
  TEST_VERIFY (strstr (result.err.buffer, "include nesting") == NULL);
  support_capture_subprocess_free (&result);

  free (contents);
  free (conf);
}

/* A chain of distinct files, one level deeper than allowed.  */
enum { chain_length = LDCONFIG_MAX_INCLUDE_DEPTH + 2 };

static void
test_chain (void)
{
  char *libs[chain_length];
  for (int i = 0; i < chain_length; ++i)
    {
      char *name = xasprintf ("lib-chain%d", i);
      libs[i] = make_dir (name);
      free (name);
      name = xasprintf ("chain%d.conf", i);
      char *contents = xasprintf ("%s\ninclude %s/chain%d.conf\n",
				  libs[i], tmpdir, i + 1);
      make_file (name, contents);
      free (contents);
      free (name);
    }
  char *conf = test_path ("chain0.conf");

  struct support_capture_subprocess result = run_ldconfig (conf, tunconf);
  /* chainN.conf has include nesting depth N.  */
  for (int i = 0; i < chain_length; ++i)
    {
      TEST_COMPARE (count_dir (result.out.buffer, libs[i]),
		    i <= LDCONFIG_MAX_INCLUDE_DEPTH);
      free (libs[i]);
    }
  char *warning
    = xasprintf ("%s/chain%d.conf:2: include nesting deeper than %d levels, "
		 "ignoring %s/chain%d.conf\n",
		 tmpdir, LDCONFIG_MAX_INCLUDE_DEPTH,
		 LDCONFIG_MAX_INCLUDE_DEPTH, tmpdir,
		 LDCONFIG_MAX_INCLUDE_DEPTH + 1);
  /* Only the include directive past the limit is ignored.  */
  const char *found = strstr (result.err.buffer, warning);
  TEST_VERIFY (found != NULL);
  if (found != NULL)
    TEST_VERIFY (strstr (found + strlen (warning), "include nesting")
		 == NULL);
  free (warning);
  support_capture_subprocess_free (&result);

  free (conf);
}

/* The tunables configuration uses the same parser.  */
static void
test_tunconf_cycle (void)
{
  free (make_dir ("tuncycle"));
  char *pattern = test_path ("tuncycle/*.conf");
  char *contents = xasprintf ("include %s\n", pattern);
  make_file ("tuncycle/0.conf", contents);
  make_file ("tuncycle/1.conf", contents);
  char *conf = test_path ("tuncycle.conf");
  make_file ("tuncycle.conf", contents);

  struct support_capture_subprocess result = run_ldconfig ("/dev/null", conf);
  TEST_VERIFY (strstr (result.err.buffer, "include nesting") == NULL);
  support_capture_subprocess_free (&result);

  free (conf);
  free (contents);
  free (pattern);
}

static void
do_prepare (int argc, char *argv[])
{
  ldconfig_path = xasprintf ("%s/elf/ldconfig", support_objdir_root);
  tmpdir = support_create_temp_directory ("tst-ldconfig-include-");

  /* Keep ldconfig from reading the system tunables configuration.  */
  tunconf = test_path ("no-tunables.conf");
}
#define PREPARE do_prepare

static int
do_test (void)
{
  test_self_include ();
  test_glob_cycle ();
  test_dag ();
  test_chain ();
  test_tunconf_cycle ();

  free (tunconf);
  free (tmpdir);
  free (ldconfig_path);

  return 0;
}

#include <support/test-driver.c>
