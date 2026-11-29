// Spills the callee-saved registers of the calling thread so a conservative stack scan
// can see object pointers that live only in registers.
//
// Contract:
//   void* kudroid_gc_spill_registers(uintptr_t* out);
//
// `out` must point at kudroid::kuart::kGcSpillWords (12) slots. The callee-saved
// general registers are stored there and the caller's stack pointer is returned. On
// targets without an implementation the slots are zeroed and the address of a local is
// returned, which is still inside the caller's stack.

#if defined(__APPLE__)
#define KUDROID_C_SYMBOL(name) _##name
#else
#define KUDROID_C_SYMBOL(name) name
#endif

#if defined(__aarch64__)

.text
.align 2
.globl KUDROID_C_SYMBOL(kudroid_gc_spill_registers)

KUDROID_C_SYMBOL(kudroid_gc_spill_registers):
    // AAPCS64 callee-saved: x19-x28, x29 (frame pointer), x30 is the return address.
    stp     x19, x20, [x0, #0]
    stp     x21, x22, [x0, #16]
    stp     x23, x24, [x0, #32]
    stp     x25, x26, [x0, #48]
    stp     x27, x28, [x0, #64]
    stp     x29, x30, [x0, #80]
    mov     x0, sp
    ret

#elif defined(__x86_64__)

.text
.p2align 4
.globl KUDROID_C_SYMBOL(kudroid_gc_spill_registers)

KUDROID_C_SYMBOL(kudroid_gc_spill_registers):
    // SysV callee-saved: rbx, rbp, r12-r15.
    movq    %rbx, 0(%rdi)
    movq    %rbp, 8(%rdi)
    movq    %r12, 16(%rdi)
    movq    %r13, 24(%rdi)
    movq    %r14, 32(%rdi)
    movq    %r15, 40(%rdi)
    movq    $0, 48(%rdi)
    movq    $0, 56(%rdi)
    movq    $0, 64(%rdi)
    movq    $0, 72(%rdi)
    movq    $0, 80(%rdi)
    movq    $0, 88(%rdi)
    // The caller's stack pointer: just above the return address pushed by the call.
    leaq    8(%rsp), %rax
    ret

#endif

#if defined(__linux__) && (defined(__aarch64__) || defined(__x86_64__))
.section .note.GNU-stack,"",%progbits
#endif
