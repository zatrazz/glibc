/* Check a program with a DT_NEEDED entry for the kernel vDSO (BZ 33335).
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

/* This program is linked twice (see the Makefile): with the vDSO right
   before the dynamic loader in the search list, and right after it.
   In both cases the dynamic loader used to fail an assertion at
   startup.  */

#include <array_length.h>
#include <dlfcn.h>
#include <link.h>
#include <stdio.h>
#include <string.h>
#include <sys/auxv.h>
#include <support/check.h>
#include <support/xdlfcn.h>

/* VDSO_SONAME is the soname of the kernel vDSO for the ABI, set by the
   Makefile.  tst-vdso-stub.so has the same soname, and only exists so
   that the static linker records a DT_NEEDED entry for the vDSO.  */
#ifndef VDSO_SONAME
# error "VDSO_SONAME must be defined"
#endif

/* Return the link map of HANDLE.  */
static struct link_map *
handle_map (void *handle)
{
  struct link_map *map;
  if (dlinfo (handle, RTLD_DI_LINKMAP, &map) != 0)
    FAIL_EXIT1 ("dlinfo (RTLD_DI_LINKMAP): %s", dlerror ());
  return map;
}

/* Return the link map of the kernel vDSO.  Exit with UNSUPPORTED if the
   kernel does not provide a vDSO, or if its soname is not VDSO_SONAME.
   In both cases the dynamic loader loaded tst-vdso-stub.so from the
   library search path instead, which is expected.  */
static struct link_map *
vdso_kernel_map (void)
{
  void *ehdr = (void *) getauxval (AT_SYSINFO_EHDR);
  if (ehdr == NULL)
    FAIL_UNSUPPORTED ("kernel does not provide a vDSO");

  struct dl_find_object dlfo;
  if (_dl_find_object (ehdr, &dlfo) != 0)
    FAIL_EXIT1 ("_dl_find_object failed for the vDSO at %p", ehdr);
  struct link_map *map = dlfo.dlfo_link_map;
  if (strcmp (map->l_name, VDSO_SONAME) != 0)
    FAIL_UNSUPPORTED ("kernel vDSO soname is \"%s\", not \"%s\"",
		      map->l_name, VDSO_SONAME);
  return map;
}

/* Check the link map chain that debuggers read through _r_debug: the
   back links must be consistent, and the only object with the vDSO
   soname must be VDSO, the kernel vDSO.  tst-vdso-stub.so must not be
   loaded.  */
static void
vdso_check_chain (struct link_map *vdso)
{
  void *self = xdlopen (NULL, RTLD_NOW);
  struct link_map *main_map = handle_map (self);
  xdlclose (self);

  int count = 0;
  for (struct link_map *l = main_map; l != NULL; l = l->l_next)
    {
      if (l->l_next != NULL && l->l_next->l_prev != l)
	FAIL ("inconsistent link map chain after \"%s\"", l->l_name);
      const char *base = strrchr (l->l_name, '/');
      base = base != NULL ? base + 1 : l->l_name;
      if (strcmp (base, VDSO_SONAME) == 0)
	{
	  if (l != vdso)
	    FAIL ("\"%s\" loaded instead of the kernel vDSO", l->l_name);
	  ++count;
	}
    }
  TEST_COMPARE (count, 1);

  /* tst-vdso-stub.so defines this symbol, the kernel vDSO does not.  */
  TEST_VERIFY (dlsym (RTLD_DEFAULT, "tst_vdso_stub_marker") == NULL);
}

/* Symbols that the kernel vDSO exports on some architecture.  */
static const char *const vdso_symbols[] =
  {
    "__vdso_clock_gettime",
    "__kernel_clock_gettime",
    "__vdso_rt_sigreturn",
    "__kernel_vsyscall",
    "__kernel_rt_sigreturn",
  };

/* Open the kernel vDSO by its soname with RTLD_NOLOAD and check that the
   handle refers to VDSO.  Store in *NAME and *ADDR the first symbol from
   vdso_symbols that the vDSO defines, or NULL if there is none.  Return
   the handle.  */
static void *
vdso_open (struct link_map *vdso, const char **name, void **addr)
{
  void *handle = dlopen (VDSO_SONAME, RTLD_NOW | RTLD_NOLOAD);
  if (handle == NULL)
    {
      const char *err = dlerror ();
      FAIL_EXIT1 ("dlopen (\"%s\", RTLD_NOLOAD): %s", VDSO_SONAME,
		  err != NULL ? err : "object not loaded");
    }
  TEST_VERIFY (handle_map (handle) == vdso);

  *name = NULL;
  *addr = NULL;
  for (size_t i = 0; i < array_length (vdso_symbols); i++)
    {
      *addr = dlsym (handle, vdso_symbols[i]);
      if (*addr != NULL)
	{
	  *name = vdso_symbols[i];
	  printf ("info: using vDSO symbol %s at %p\n", *name, *addr);
	  break;
	}
    }
  if (*name == NULL)
    puts ("info: no known vDSO symbol, skipping the symbol checks");
  return handle;
}

static int
do_test (void)
{
  struct link_map *vdso = vdso_kernel_map ();
  vdso_check_chain (vdso);

  /* The DT_NEEDED entry adds the kernel vDSO to the global scope.  */
  const char *name;
  void *addr;
  void *handle = vdso_open (vdso, &name, &addr);
  if (name != NULL)
    TEST_VERIFY (dlsym (RTLD_DEFAULT, name) == addr);
  xdlclose (handle);

  return 0;
}

#include <support/test-driver.c>
