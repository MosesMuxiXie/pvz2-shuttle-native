/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifdef __APPLE__
#define SYM(s) _##s
#else
#define SYM(s) s
#endif

.text
.p2align 4
.globl SYM(shuttle_intel_invoke)
SYM(shuttle_intel_invoke):
    .cfi_startproc
    pushq %rbp
    .cfi_def_cfa_offset 16
    .cfi_offset %rbp, -16
    movq %rsp, %rbp
    .cfi_def_cfa_register %rbp
    pushq %r12
    .cfi_offset %r12, -24
    subq $8, %rsp
    movq %r8, %r12           /* result buffer survives the indirect call */
    movq %rdi, %r11          /* function */
    movq %rsi, %r10          /* register arguments */
    leaq 15(,%rcx,8), %rax
    andq $-16, %rax
    subq %rax, %rsp
    movq %rsp, %rdi
    movq %rdx, %rsi
    rep movsq                /* stack arguments, in ascending address order */
    movq 48(%r10), %xmm0
    movq 56(%r10), %xmm1
    movq 64(%r10), %xmm2
    movq 72(%r10), %xmm3
    movq 80(%r10), %xmm4
    movq 88(%r10), %xmm5
    movq 96(%r10), %xmm6
    movq 104(%r10), %xmm7
    movq (%r10), %rdi
    movq 8(%r10), %rsi
    movq 16(%r10), %rdx
    movq 24(%r10), %rcx
    movq 32(%r10), %r8
    movq 40(%r10), %r9
    movl $8, %eax            /* upper bound on the number of vector arguments */
    callq *%r11
    movdqu %xmm0, (%r12)
    movq -8(%rbp), %r12
    leave
    .cfi_def_cfa %rsp, 8
    ret
    .cfi_endproc

.p2align 3
.globl SYM(shuttle_intel_callbacks)
SYM(shuttle_intel_callbacks):
    .rept 4096
    callq Lshuttle_callback
    .space 3, 0x90
    .endr

Lshuttle_callback:
    popq %r11                /* table return address identifies the callback */
    pushq %rbp
    movq %rsp, %rbp
    subq $112, %rsp
    movq %rdi, (%rsp)
    movq %rsi, 8(%rsp)
    movq %rdx, 16(%rsp)
    movq %rcx, 24(%rsp)
    movq %r8, 32(%rsp)
    movq %r9, 40(%rsp)
    movq %xmm0, 48(%rsp)
    movq %xmm1, 56(%rsp)
    movq %xmm2, 64(%rsp)
    movq %xmm3, 72(%rsp)
    movq %xmm4, 80(%rsp)
    movq %xmm5, 88(%rsp)
    movq %xmm6, 96(%rsp)
    movq %xmm7, 104(%rsp)
    leaq SYM(shuttle_intel_callbacks)+5(%rip), %rax
    subq %rax, %r11
    shrq $3, %r11
    movq %r11, %rdi
    movq %rsp, %rsi
    leaq 16(%rbp), %rdx
    callq SYM(shuttle_intel_dispatch)
    movq %rax, %xmm0         /* tl_guest_callv returns FP results as bits */
    leave
    ret
