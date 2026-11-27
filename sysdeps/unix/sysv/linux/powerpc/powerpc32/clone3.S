/* The clone3 syscall wrapper.  Linux/powerpc32 version.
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

#include <sysdep.h>
#define _ERRNO_H	1
#include <bits/errno.h>

/* The userland implementation is:
   int clone3 (struct clone_args *cl_args, size_t size,
	       int (*func)(void *arg), void *arg);

   the kernel entry is:
   int clone3 (struct clone_args *cl_args, size_t size);

   The parameters are passed in registers from userland:
   r3: cl_args
   r4: size
   r5: func
   r6: arg  */

	.text
ENTRY (__clone3)
	/* Sanity check args.  */
	cmpwi	cr0, r3, 0
	cmpwi	cr1, r5, 0
	cror	cr0*4+eq, cr1*4+eq, cr0*4+eq
	beq-	cr0, L(badargs)

	/* Set up stack frame for parent.  */
	stwu	r1, -32(r1)
	cfi_adjust_cfa_offset (32)
	stmw	r30, 24(r1)
	cfi_offset (r30, -8)
	cfi_offset (r31, -4)

	/* Save func and arg across syscall.  */
	mr	r30, r5		/* Function in r30.  */
	mr	r31, r6		/* Argument in r31.  */

	/* End FDE now, because in the child the unwind info will be
	   wrong.  */
	cfi_endproc

	/* Set up a minimal stack frame for the child: align the top of the
	   stack, store a null back chain word below it, and reduce the
	   stack size so that the kernel starts the child with the stack
	   pointer at that word.  The clone_args fields are 64-bit, with the
	   low word at offset 4.  */
	lwz	r7, 44(r3)	/* Low word of stack.  */
	lwz	r8, 52(r3)	/* Low word of stack_size.  */
	add	r9, r7, r8
	clrrwi	r9, r9, 4
	li	r0, 0
	stwu	r0, -16(r9)
	subf	r8, r7, r9
	stw	r8, 52(r3)

	/* Do the system call, the kernel expects:
	   r0: system call number
	   r3: cl_args
	   r4: size  */
	DO_CALL (SYS_ify (clone3))

	/* Check for child process.  */
	cmpwi	cr1, r3, 0
	crandc	cr1*4+eq, cr1*4+eq, cr0*4+so
	bne-	cr1, L(parent)	/* The '-' is to minimise the race.  */

	/* Call procedure.  */
	mtctr	r30
	mr	r3, r31
	bctrl
	DO_CALL (SYS_ify (exit))

L(parent):
	/* Parent.  Restore registers & return.  */
	lmw	r30, 24(r1)
	addi	r1, r1, 32
	bnslr+
	b	__syscall_error@local

L(badargs):
	li	r3, EINVAL
	b	__syscall_error@local

	cfi_startproc
END (__clone3)

libc_hidden_def (__clone3)
