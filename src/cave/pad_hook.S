/* x86-64 System V hook for scePadReadState(int32_t handle, uint8_t *data).
 * Must be assembled with -fno-pic -fno-pie so g_cash_ctrl_sym generates one
 * R_X86_64_PC32 relocation, patched at load time by cave_find.h.
 */
    .section .text
    .globl cash_pad_hook
    .p2align 4
cash_pad_hook:
    pushq %rbx
    pushq %r12
    pushq %r13
    movl  %edi, %ebx
    movq  %rsi, %r12
    leaq  g_cash_ctrl_sym(%rip), %r13

    callq *0x08(%r13)           /* rc = orig_pad(handle, data) */
    incq  0x40(%r13)            /* total_calls++ */

    testl %eax, %eax
    jnz   .Lcheck_rpc
    testq %r12, %r12
    jz    .Lcheck_rpc
    cmpl  $0, 0x04(%r13)        /* active == 0? */
    je    .Lcheck_rpc

    movl  (%r12), %edx          /* own = *(uint32_t *)data */
    movl  %edx, %ecx
    andl  $0x7fffffff, %ecx     /* own_btns */
    movzbl 8(%r12), %r8d        /* raw analog L2 */
    movzbl 9(%r12), %r9d        /* raw analog R2 */

    /* Claim primary_handle when a handle shows input or none is set yet. */
    testl %ecx, %ecx
    jnz   .Lclaim
    cmpl  $40, %r8d
    jae   .Lclaim
    cmpl  $40, %r9d
    jae   .Lclaim
    cmpl  $-1, 0x24(%r13)
    jne   .Lcheck_primary
.Lclaim:
    movl  %ebx, 0x24(%r13)

.Lcheck_primary:
    cmpl  %ebx, 0x24(%r13)
    jne   .Lmask
    movl  %ecx, 0x18(%r13)      /* raw_buttons */
    movb  %r8b, 0x20(%r13)      /* raw_l2 */
    movb  %r9b, 0x21(%r13)      /* raw_r2 */
    incl  0x1c(%r13)            /* raw_seq++ */

.Lmask:
    movl  0x14(%r13), %r10d     /* mask_buttons */
    movl  %r10d, %r11d
    notl  %r11d
    andl  %r11d, %edx

    testl $0x300, %r10d         /* L2 (0x100) or R2 (0x200) masked? */
    jz    .Lcheck_lstick
    movb  $0, 8(%r12)
    movb  $0, 9(%r12)

.Lcheck_lstick:
    cmpb  $0, 0x22(%r13)        /* mask_lstick != 0? */
    je    .Lcheck_pulse
    movb  $0x80, 4(%r12)        /* center left stick X */

.Lcheck_pulse:
    cmpl  %ebx, 0x24(%r13)
    jne   .Lstore
    movl  0x2c(%r13), %ecx      /* pulse_req */
    cmpl  0x30(%r13), %ecx      /* == pulse_ack? */
    je    .Ldec_pulse
    movl  %ecx, 0x30(%r13)      /* pulse_ack = pulse_req */
    movl  0x38(%r13), %r11d     /* pulse_reads */
    movl  %r11d, 0x34(%r13)     /* pulse_left = pulse_reads */

.Ldec_pulse:
    movl  0x34(%r13), %ecx      /* pulse_left */
    testl %ecx, %ecx
    jz    .Lstore
    decl  %ecx
    movl  %ecx, 0x34(%r13)
    andl  $0x7fffffff, %edx    /* clear SCE_PAD_INTERCEPTED on synthetic pulse frame only */
    orl   0x28(%r13), %edx      /* own |= inject_btn */
    incq  0x48(%r13)            /* total_pulses++ */

.Lstore:
    movl  %edx, (%r12)

.Lcheck_rpc:
    cmpl  $1, 0x70(%r13)        /* rpc_state == CASH_RPC_REQ? */
    jne   .Ldone
    movl  %eax, %ebx            /* preserve orig_pad return code */
    movl  $1, %eax
    movl  $2, %ecx
    lock cmpxchgl %ecx, 0x70(%r13) /* atomically claim 1 -> 2 */
    jne   .Lrpc_restore
    movq  0x50(%r13), %r10      /* rpc_fn */
    testq %r10, %r10
    jz    .Lrpc_done
    movq  0x58(%r13), %rdi      /* rpc_arg0 */
    movq  0x60(%r13), %rsi      /* rpc_arg1 */
    callq *%r10                 /* %rsp is 16-byte aligned (3 pushes from 8 mod 16) */
    movq  %rax, 0x68(%r13)      /* rpc_ret */
.Lrpc_done:
    movl  $3, 0x70(%r13)        /* rpc_state = CASH_RPC_DONE */
.Lrpc_restore:
    movl  %ebx, %eax            /* restore orig_pad return code */

.Ldone:
    popq  %r13
    popq  %r12
    popq  %rbx
    retq
