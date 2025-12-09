/* Link-time stand-in for the kernel vDSO (BZ 33335).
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

/* The soname of this object is the soname of the kernel vDSO.  The
   tst-vdso-* tests link against it only to get a DT_NEEDED entry for
   the vDSO: the dynamic loader must use the kernel vDSO instead, and
   never load this object.  The tests look up this symbol to detect
   it.  */
int tst_vdso_stub_marker = 1;
