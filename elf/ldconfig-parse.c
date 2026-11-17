/* Copyright (C) 2026 Free Software Foundation, Inc.
   This file is part of the GNU C Library.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published
   by the Free Software Foundation; version 2 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, see <https://www.gnu.org/licenses/>.  */

#include <stdbool.h>
#include <glob.h>
#include <stdio.h>
#include <error.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <locale.h>
#include <libintl.h>
#include <ctype.h>
#include <stdio_ext.h>
#include <libgen.h>
#include <search.h>

#include <ldconfig.h>

/* Identity of a configuration file that has been parsed.  */
struct parsed_file
{
  dev_t dev;
  ino64_t ino;
};

/* The configuration files parsed by the current ldconfig_parse_config call.
   Each file is parsed only once, which breaks include cycles and keeps a file
   matched by several include directives from being parsed again for each.  */
static void *parsed_files;

/* Include nesting depth of the file being parsed, zero for the file
   passed to ldconfig_parse_config.  */
static unsigned int include_depth;

static int
parsed_file_compare (const void *left, const void *right)
{
  const struct parsed_file *l = left;
  const struct parsed_file *r = right;
  if (l->dev != r->dev)
    return l->dev < r->dev ? -1 : 1;
  if (l->ino != r->ino)
    return l->ino < r->ino ? -1 : 1;
  return 0;
}

/* Record FILE, opened from NAME, as parsed.  Return false if it should be
   skipped, because it was already parsed or cannot be identified.  */
static bool
record_parsed_file (FILE *file, const char *name)
{
  struct stat st;
  if (fstat (fileno (file), &st) != 0)
    {
      error (0, errno, _("Can't stat %s"), name);
      return false;
    }

  struct parsed_file *entry = xmalloc (sizeof (*entry));
  entry->dev = st.st_dev;
  entry->ino = st.st_ino;
  struct parsed_file **node = tsearch (entry, &parsed_files,
				       parsed_file_compare);
  if (node == NULL)
    error (EXIT_FAILURE, 0, _("memory exhausted"));
  if (*node != entry)
    {
      free (entry);
      if (opt_verbose)
	error (0, 0, _("Configuration file %s already parsed, ignoring it"),
	       name);
      return false;
    }
  return true;
}

static void
parse_conf_include (const char *config_file, unsigned int lineno,
		    bool do_chroot, const char *pattern,
		    char *opt_chroot, ldconfig_parse_config_cb cb);

static void
ldconfig_parse_config_1 (const char *filename, bool do_chroot,
			 char *opt_chroot,
			 ldconfig_parse_config_cb callback);

/* Parse a configuration file.

   Parameters:

     filename - The name of the file.  It may be a full path or relative.

     opt_chroot - If non-NULL, all paths are relative to this.

     callback - for each non-blank line in the file, this function is
	called with the line and it's location.  Will also be called
	with a NULL line at the start and end of each file, for
	file-scoped config items.

   Each file is parsed at most once, the first time it is reached.
   Include directives nested deeper than LDCONFIG_MAX_INCLUDE_DEPTH
   levels are ignored with a warning.
 */

void
ldconfig_parse_config (const char *filename, char *opt_chroot,
		       ldconfig_parse_config_cb callback)
{
  ldconfig_parse_config_1 (filename, true, opt_chroot, callback);
  tdestroy (parsed_files, free);
  parsed_files = NULL;
}

static void
ldconfig_parse_config_1 (const char *filename, bool do_chroot,
			 char *opt_chroot, ldconfig_parse_config_cb callback)
{
  FILE *file = NULL;
  char *line = NULL;
  const char *canon;
  size_t len = 0;
  unsigned int lineno;

  if (do_chroot && opt_chroot)
    {
      canon = chroot_canon (opt_chroot, filename);
      if (canon)
	file = fopen (canon, "r");
      else
	canon = filename;
    }
  else
    {
      canon = filename;
      file = fopen (filename, "r");
    }

  if (file == NULL)
    {
      if (errno != ENOENT)
	error (0, errno, _("\
Warning: ignoring configuration file that cannot be opened: %s"),
	       canon);
      if (canon != filename)
	free ((char *) canon);
      return;
    }

  bool parse = record_parsed_file (file, canon);

  if (canon != filename)
    free ((char *) canon);

  if (!parse)
    {
      fclose (file);
      return;
    }

  /* No threads use this stream.  */
  __fsetlocking (file, FSETLOCKING_BYCALLER);

  lineno = 0;
  do
    {
      ssize_t n = getline (&line, &len, file);
      if (n < 0)
	break;

      ++lineno;
      if (line[n - 1] == '\n')
	line[n - 1] = '\0';

      /* Because the file format does not know any form of quoting we
	 can search forward for the next '#' character and if found
	 make it terminating the line.  */
      *strchrnul (line, '#') = '\0';

      /* Remove leading whitespace.  NUL is no whitespace character.  */
      char *cp = line;
      while (isspace (*cp))
	++cp;

      /* If the line is blank it is ignored.  */
      if (cp[0] == '\0')
	continue;

      if (!strncmp (cp, "include", 7) && isblank (cp[7]))
	{
	  char *dir;
	  cp += 8;
	  while ((dir = strsep (&cp, " \t")) != NULL)
	    if (dir[0] != '\0')
	      parse_conf_include (filename, lineno, do_chroot, dir, opt_chroot, callback);
	}
      else
	(*callback) (cp, filename, lineno);
    }
  while (!feof_unlocked (file));

  /* Free buffer and close file.  */
  free (line);
  fclose (file);
}

/* Handle one word in an `include' line, a glob pattern of additional
   config files to read.  */
void
parse_conf_include (const char *config_file, unsigned int lineno,
		    bool do_chroot, const char *pattern, char *opt_chroot,
		    ldconfig_parse_config_cb callback)
{
  /* Each nesting level keeps its file open, so bound the depth.  */
  if (include_depth >= LDCONFIG_MAX_INCLUDE_DEPTH)
    {
      error (0, 0, _("%s:%u: include nesting deeper than %d levels, "
		     "ignoring %s"),
	     config_file, lineno, LDCONFIG_MAX_INCLUDE_DEPTH, pattern);
      return;
    }

  if (opt_chroot != NULL && pattern[0] != '/')
    error (EXIT_FAILURE, 0,
	   _("need absolute file name for configuration file when using -r"));

  char *copy = NULL;
  if (pattern[0] != '/' && strchr (config_file, '/') != NULL)
    {
      if (asprintf (&copy, "%s/%s", dirname (strdupa (config_file)),
		    pattern) < 0)
	error (EXIT_FAILURE, 0, _("memory exhausted"));
      pattern = copy;
    }

  glob64_t gl;
  int result;
  if (do_chroot && opt_chroot)
    {
      char *canon = chroot_canon (opt_chroot, pattern);
      if (canon == NULL)
	return;
      result = glob64 (canon, 0, NULL, &gl);
      free (canon);
    }
  else
    result = glob64 (pattern, 0, NULL, &gl);

  switch (result)
    {
    case 0:
      ++include_depth;
      for (size_t i = 0; i < gl.gl_pathc; ++i)
	ldconfig_parse_config_1 (gl.gl_pathv[i], false, opt_chroot, callback);
      --include_depth;
      globfree64 (&gl);
      break;

    case GLOB_NOMATCH:
      break;

    case GLOB_NOSPACE:
      errno = ENOMEM;
      [[fallthrough]];
    case GLOB_ABORTED:
      if (opt_verbose)
	error (0, errno, _("%s:%u: cannot read directory %s"),
	       config_file, lineno, pattern);
      break;

    default:
      abort ();
      break;
    }

  free (copy);
}
