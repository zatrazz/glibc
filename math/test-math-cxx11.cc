/* Test C99 math functions are available in C++11 without _GNU_SOURCE.
   Copyright (C) 2017-2026 Free Software Foundation, Inc.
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

#undef _GNU_SOURCE
#undef _DEFAULT_SOURCE
#undef _XOPEN_SOURCE
#undef _POSIX_SOURCE
#undef _POSIX_C_SOURCE
// __STRICT_ANSI__ gets defined by -std=c++11 in CFLAGS
#include <math.h>
#include <stdio.h>

static int
do_test (void)
{
#ifdef _GNU_SOURCE
  printf ("FAIL: _GNU_SOURCE is defined.\n");
  return 1;
#endif

#if __cplusplus >= 201103L
  /* Verify that C11 math functions and types are defined for C++11,
     without _GNU_SOURCE being defined. [BZ #21326]  The functions are
     called rather than referred to, since a C++ <math.h> (such as the
     libc++ one) may overload them for float and long double.  */
  int q;
  (void) FP_INFINITE;
  (void) FP_NAN;
  (void) FP_NORMAL;
  (void) FP_SUBNORMAL;
  (void) FP_ZERO;
  double_t d = 1.0;
  (void) d;
  float_t f = 1.0f;
  (void) f;
  (void) acosh (1.0);
  (void) acoshf (1.0f);
  (void) acoshl (1.0L);
  (void) asinh (1.0);
  (void) asinhf (1.0f);
  (void) asinhl (1.0L);
  (void) atanh (1.0);
  (void) atanhf (1.0f);
  (void) atanhl (1.0L);
  (void) cbrt (1.0);
  (void) cbrtf (1.0f);
  (void) cbrtl (1.0L);
  (void) copysign (1.0, 1.0);
  (void) copysignf (1.0f, 1.0f);
  (void) copysignl (1.0L, 1.0L);
  (void) erf (1.0);
  (void) erff (1.0f);
  (void) erfl (1.0L);
  (void) erfc (1.0);
  (void) erfcf (1.0f);
  (void) erfcl (1.0L);
  (void) exp2 (1.0);
  (void) exp2f (1.0f);
  (void) exp2l (1.0L);
  (void) expm1 (1.0);
  (void) expm1f (1.0f);
  (void) expm1l (1.0L);
  (void) fdim (1.0, 1.0);
  (void) fdimf (1.0f, 1.0f);
  (void) fdiml (1.0L, 1.0L);
  (void) fma (1.0, 1.0, 1.0);
  (void) fmaf (1.0f, 1.0f, 1.0f);
  (void) fmal (1.0L, 1.0L, 1.0L);
  (void) fmax (1.0, 1.0);
  (void) fmaxf (1.0f, 1.0f);
  (void) fmaxl (1.0L, 1.0L);
  (void) fmin (1.0, 1.0);
  (void) fminf (1.0f, 1.0f);
  (void) fminl (1.0L, 1.0L);
  (void) hypot (1.0, 1.0);
  (void) hypotf (1.0f, 1.0f);
  (void) hypotl (1.0L, 1.0L);
  (void) ilogb (1.0);
  (void) ilogbf (1.0f);
  (void) ilogbl (1.0L);
  (void) lgamma (1.0);
  (void) lgammaf (1.0f);
  (void) lgammal (1.0L);
  (void) llrint (1.0);
  (void) llrintf (1.0f);
  (void) llrintl (1.0L);
  (void) llround (1.0);
  (void) llroundf (1.0f);
  (void) llroundl (1.0L);
  (void) log1p (1.0);
  (void) log1pf (1.0f);
  (void) log1pl (1.0L);
  (void) log2 (1.0);
  (void) log2f (1.0f);
  (void) log2l (1.0L);
  (void) logb (1.0);
  (void) logbf (1.0f);
  (void) logbl (1.0L);
  (void) lrint (1.0);
  (void) lrintf (1.0f);
  (void) lrintl (1.0L);
  (void) lround (1.0);
  (void) lroundf (1.0f);
  (void) lroundl (1.0L);
  (void) nan ("");
  (void) nanf ("");
  (void) nanl ("");
  (void) nearbyint (1.0);
  (void) nearbyintf (1.0f);
  (void) nearbyintl (1.0L);
  (void) nextafter (1.0, 1.0);
  (void) nextafterf (1.0f, 1.0f);
  (void) nextafterl (1.0L, 1.0L);
  (void) nexttoward (1.0, 1.0L);
  (void) nexttowardf (1.0f, 1.0L);
  (void) nexttowardl (1.0L, 1.0L);
  (void) remainder (1.0, 1.0);
  (void) remainderf (1.0f, 1.0f);
  (void) remainderl (1.0L, 1.0L);
  (void) remquo (1.0, 1.0, &q);
  (void) remquof (1.0f, 1.0f, &q);
  (void) remquol (1.0L, 1.0L, &q);
  (void) rint (1.0);
  (void) rintf (1.0f);
  (void) rintl (1.0L);
  (void) round (1.0);
  (void) roundf (1.0f);
  (void) roundl (1.0L);
  (void) scalbln (1.0, 1L);
  (void) scalblnf (1.0f, 1L);
  (void) scalblnl (1.0L, 1L);
  (void) scalbn (1.0, 1);
  (void) scalbnf (1.0f, 1);
  (void) scalbnl (1.0L, 1);
  (void) tgamma (1.0);
  (void) tgammaf (1.0f);
  (void) tgammal (1.0L);
  (void) trunc (1.0);
  (void) truncf (1.0f);
  (void) truncl (1.0L);
  printf ("PASS: C11 math functions present in C++11 without _GNU_SOURCE.\n");
#else
  printf ("UNSUPPORTED: C++11 not enabled.\n");
#endif
  return 0;
}

#include <support/test-driver.c>
