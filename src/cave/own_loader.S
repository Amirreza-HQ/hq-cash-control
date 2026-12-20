/* One-shot System V x86-64 trampoline chained onto scePadReadState GOT.
 * Runs fn_call(map_addr, map_sz, prot, map_flags, -1, 0) once on the game's
 * pad thread (used to mmap HQ Cash Control's dedicated 64 KiB RWX own block
 * and run a tiny exec test), then tail-jumps to orig_pad transparently.
 *
 * Must be assembled with -fno-pic -fno-pie so g_cash_ctrl_sym generates one
 * R_X86_64_PC32 relocation, patched at load time by cave_find.h.
 *
 * struct cash_own_req layout:
 *   +0x00: uint64_t orig_pad
 *   +0x08: uint64_t fn_call
 *   +0x10: uint64_t map_addr
 *   +0x18: uint64_t map_res
 *   +0x20: uint32_t req       (1=asked, 3=running, 2=done)
 *   +0x24: uint32_t prot
 *   +0x28: uint32_t map_sz
 *   +0x2C: uint32_t map_flags
 */
    .section .text
    .globl cash_own_loader
    .p2align 4
cash_own_loader:
    pushq %rax
    pushq %rcx
    leaq  g_cash_ctrl_sym(%rip), %r11
    movl  $1, %eax
    movl  $3, %ecx
    lock cmpxchgl %ecx, 0x20(%r11)   /* req: 1 -> 3 (one thread, one shot) */
    jne   .Lskip

    pushq %rdx
    pushq %rsi
    pushq %rdi
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %rbx
    pushq %rbp
    movq  %r11, %rbx
    movq  %rsp, %rbp
    andq  $-16, %rsp

    movq  0x10(%rbx), %rdi           /* map_addr */
    movl  0x28(%rbx), %esi           /* map_sz */
    movl  0x24(%rbx), %edx           /* prot */
    movl  0x2C(%rbx), %ecx           /* map_flags */
    movq  $-1, %r8                   /* fd = -1 */
    xorl  %r9d, %r9d                 /* offset = 0 */
    callq *0x08(%rbx)                /* fn_call(...) */
    movq  %rax, 0x18(%rbx)           /* map_res = rax */
    movl  $2, 0x20(%rbx)             /* req = 2 (done) */

    movq  %rbp, %rsp
    movq  %rbx, %r11
    popq  %rbp
    popq  %rbx
    popq  %r10
    popq  %r9
    popq  %r8
    popq  %rdi
    popq  %rsi
    popq  %rdx

.Lskip:
    movq  0x00(%r11), %r11           /* orig_pad */
    popq  %rcx
    popq  %rax
    jmpq  *%r11
