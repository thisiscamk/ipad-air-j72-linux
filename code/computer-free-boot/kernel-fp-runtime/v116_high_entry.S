/* Offline V116 high-VA entry/return prototype. Not linked or run.
 * x0 = high VA of context page, x1 = dual-width TTBR0 root PA,
 * x2 = low identity code VA, x3 = low identity context VA.
 * Caller has disabled preemption; this function masks exceptions.
 */
    .section .text.v116_high, "ax", %progbits
    .balign 16
    .global v116_high_enter
v116_high_enter:
    stp x19, x20, [sp, #-16]!
    stp x21, x22, [sp, #-16]!
    stp x23, x24, [sp, #-16]!
    stp x25, x26, [sp, #-16]!
    stp x27, x28, [sp, #-16]!
    stp x29, x30, [sp, #-16]!
    mov x19, x0
    mov x20, x1
    mov x21, x2
    mov x22, x3
    mrs x23, daif
    str x23, [x19, #0x88]
    msr daifset, #0xf
    mrs x23, ttbr0_el1
    str x23, [x19, #0x90]
    adr x23, .Lhigh_return
    str x23, [x19, #0x68]
    dsb sy
    msr ttbr0_el1, x20
    dsb sy
    isb
    tlbi vmalle1
    dsb sy
    isb
    ic iallu
    dsb nsh
    isb
    mov x0, x22
    br x21

.Lhigh_return:
    mov x24, x0
    ldr x23, [x19, #0x90]
    msr ttbr0_el1, x23
    dsb sy
    isb
    tlbi vmalle1
    dsb sy
    isb
    ic iallu
    dsb nsh
    isb
    ldr x23, [x19, #0x88]
    msr daif, x23
    mov x0, x24
    ldp x29, x30, [sp], #16
    ldp x27, x28, [sp], #16
    ldp x25, x26, [sp], #16
    ldp x23, x24, [sp], #16
    ldp x21, x22, [sp], #16
    ldp x19, x20, [sp], #16
    ret
