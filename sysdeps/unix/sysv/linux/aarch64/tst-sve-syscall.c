/* Check that SVE state live across inline syscalls is preserved.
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

/* The kernel zeroes the bits above 127 of Z0-Z31, P0-P15 and FFR on a
   syscall, so the inline syscall macros must tell the compiler about it
   when SVE code generation is enabled.  The helper is built with SVE
   enabled and keeps a predicate and a full vector live across an
   INTERNAL_SYSCALL_CALL.  The predicate check also covers 128-bit
   vectors, where only P0-P15 and FFR are lost.  */

#include <stdio.h>
#include <string.h>
#include <sys/auxv.h>
#include <support/check.h>
#include <tst-sve-syscall.h>

static void
check_acle (size_t vl)
{
  unsigned char in[TST_SVE_VL_MAX];
  unsigned char out[TST_SVE_VL_MAX];
  size_t expected = 0;

  for (size_t i = 0; i < sizeof (in); i++)
    {
      in[i] = i % 3 == 0 ? 0 : 1 + i % 200;
      if (i < vl && in[i] != 0)
	expected++;
    }
  memset (out, 0xa5, sizeof (out));

  TEST_COMPARE (sve_syscall_acle (in, out), expected);
  for (size_t i = 0; i < vl; i++)
    if (out[i] != (in[i] != 0 ? in[i] : 0xa5))
      {
	support_record_failure ();
	printf ("error: out[%zu] = %#x, expected %#x\n", i, out[i],
		in[i] != 0 ? in[i] : 0xa5);
      }
}

static int
do_test (void)
{
  if ((getauxval (AT_HWCAP) & HWCAP_SVE) == 0)
    FAIL_UNSUPPORTED ("kernel or CPU does not support SVE");

  size_t vl = sve_vector_length ();
  printf ("info: SVE vector length: %zu bytes\n", vl);
  TEST_VERIFY_EXIT (vl <= TST_SVE_VL_MAX);

  check_acle (vl);

  return 0;
}

#include <support/test-driver.c>
