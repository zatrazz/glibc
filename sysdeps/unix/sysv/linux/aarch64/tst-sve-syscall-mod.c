/* SVE state live across inline syscalls (SVE enabled helper).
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

/* This file is built with SVE code generation enabled, so its functions
   must only be called after checking for HWCAP_SVE.  */

#include <arm_sve.h>
#include <sysdep.h>
#include <tst-sve-syscall.h>

size_t
sve_vector_length (void)
{
  return svcntb ();
}

/* Keep a predicate and a full vector, both derived from memory, live
   across a syscall.  The "memory" clobber prevents the compiler from
   reloading them afterwards.  */
size_t
sve_syscall_acle (const unsigned char *in, unsigned char *out)
{
  svbool_t all = svptrue_b8 ();
  svuint8_t v = svld1 (all, in);
  svbool_t pg = svcmpne (all, v, 0);

  INTERNAL_SYSCALL_CALL (getpid);

  svst1 (pg, out, v);
  return svcntp_b8 (all, pg);
}
