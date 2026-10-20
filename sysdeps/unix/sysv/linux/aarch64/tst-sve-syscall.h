/* SVE state live across inline syscalls.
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

#ifndef TST_SVE_SYSCALL_H
#define TST_SVE_SYSCALL_H

#include <stddef.h>

/* Architectural maximum SVE vector length in bytes.  */
#define TST_SVE_VL_MAX 256

/* Return the current SVE vector length in bytes.  */
size_t sve_vector_length (void);

/* Load one vector from IN, issue a syscall, and then store the nonzero
   bytes to OUT.  Return the number of nonzero bytes.  */
size_t sve_syscall_acle (const unsigned char *in, unsigned char *out);

#endif
