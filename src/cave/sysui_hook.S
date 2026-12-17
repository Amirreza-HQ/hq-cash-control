/* x86-64 System V hook for sceSystemServiceGetStatus(SceSystemServiceStatus *status).
 * Must be assembled with -fno-pic -fno-pie so g_cash_ctrl_sym generates one
 * R_X86_64_PC32 relocation, patched at load time by cave_find.h.
 */
    .section .text
    .globl cash_sysui_hook
    .p2align 4
cash_sysui_hook:
    pushq %rbx
    pushq %r12
    subq  $8, %rsp
    movq  %rdi, %rbx
    leaq  g_cash_ctrl_sym(%rip), %r12
    callq *0x78(%r12)            /* rc = orig_sysui(status) */
    testl %eax, %eax
    jnz   .Lsys_done
    testq %rbx, %rbx
    jz    .Lsys_done
    cmpl  $0, 0x74(%r12)         /* clear_sysui == 0? */
    je    .Lsys_done
    movb  $0, 4(%rbx)            /* status->is_system_ui_overlaid = 0 */
.Lsys_done:
    addq  $8, %rsp
    popq  %r12
    popq  %rbx
    retq
