/* J72 V116 repeatable signed XNU check-in, with recoverable owned vector. */
    .section .text.v116_low, "ax", %progbits
    .balign 4096
    .global v116_low_start
v116_low_start:
    mov x20, x0
    mov x21, sp
    str x21, [x20, #0x38]
    add x21, x20, #0x1000
    mov sp, x21
    mrs x21, mair_el1
    str x21, [x20, #0x00]
    mrs x21, tcr_el1
    str x21, [x20, #0x08]
    mrs x21, ttbr0_el1
    str x21, [x20, #0x10]
    mrs x21, ttbr1_el1
    str x21, [x20, #0x18]
    mrs x21, vbar_el1
    str x21, [x20, #0x20]
    mrs x21, sctlr_el1
    str x21, [x20, #0x28]
    mrs x21, daif
    str x21, [x20, #0x30]
    mrs x21, tpidr_el1
    str x21, [x20, #0xd8]
    mrs x21, mdscr_el1
    str x21, [x20, #0x148]
    mrs x21, s3_0_c15_c3_0
    str x21, [x20, #0x150]
    mrs x21, cntkctl_el1
    str x21, [x20, #0x158]
    mov x21, #1
    str x21, [x20, #0x78]
    ldr x21, [x20, #0xe8]
    msr vbar_el1, x21
    ldr x21, [x20, #0x40]
    msr mair_el1, x21
    ldr x21, [x20, #0x50]
    msr ttbr1_el1, x21
    ldr x21, [x20, #0x48]
    msr tcr_el1, x21
    dsb sy
    isb
    tlbi vmalle1
    dsb sy
    isb
    ic iallu
    dsb nsh
    isb
    mov x21, #2
    str x21, [x20, #0x78]
    ldr x21, [x20, #0x58]
    ldr w22, [x21]
    ldr w23, [x20, #0x60]
    cmp w22, w23
    b.ne .Lopcode_mismatch
    str w22, [x20, #0x70]
    mov x21, #3
    str x21, [x20, #0x78]
    mrs x21, isr_el1
    str x21, [x20, #0x98]
    mov x21, #-1
    str x21, [x20, #0xa8]
    ldr x21, [x20, #0xe0]
    str x19, [x21, #160]
    str x20, [x21, #168]
    stp x25, x26, [x21, #208]
    stp x27, x28, [x21, #224]
    stp x29, x30, [x21, #240]
    stp q0, q1, [x21, #320]
    stp q2, q3, [x21, #352]
    stp q4, q5, [x21, #384]
    stp q6, q7, [x21, #416]
    stp q8, q9, [x21, #448]
    stp q10, q11, [x21, #480]
    stp q12, q13, [x21, #512]
    stp q14, q15, [x21, #544]
    stp q16, q17, [x21, #576]
    stp q18, q19, [x21, #608]
    stp q20, q21, [x21, #640]
    stp q22, q23, [x21, #672]
    stp q24, q25, [x21, #704]
    stp q26, q27, [x21, #736]
    stp q28, q29, [x21, #768]
    stp q30, q31, [x21, #800]
    mrs x22, fpsr
    str w22, [x21, #832]
    mrs x22, fpcr
    str w22, [x21, #836]
    ldr x22, [x20, #0xd0]
    cbz x22, 1f
    msr sctlr_el1, x22
    isb
1:
    ldr x22, [x20, #0x178]
    tbz x22, #0, 4f
    msr mdscr_el1, xzr
4:
    tbz x22, #1, 5f
    ldr x23, [x20, #0x150]
    orr x23, x23, #(1 << 54)
    msr s3_0_c15_c3_0, x23
5:
    tbz x22, #2, 6f
    mov x23, #0xd
    msr cntkctl_el1, x23
6:
    isb
    add x3, x21, #0x400
    msr tpidr_el1, x3
    mov x18, x3
    isb
    ldr x22, [x20, #0x190]
    cmp x22, #1
    b.eq .Lonly_self_tock
    mov x0, #0x300000
    ldr x22, [x20, #0x58]
    br x22
.Lonly_self_tock:
    bl .Ldo_self_tock
    mov x22, #1
    str x22, [x20, #0x188]
    b .Lresume_exit_xnu
.Lopcode_mismatch:
    mov x21, #0xeeff
    str x21, [x20, #0x78]
    b .Labort_resume

    .org 0x280
    .global v116_low_resume
v116_low_resume:
    mrs x21, isr_el1
    ldr x22, [x20, #0xa0]
    orr x22, x22, x21
    str x22, [x20, #0xa0]
    ldr x22, [x20, #0x190]
    cmp x22, #2
    b.ne .Lno_self_tock
    bl .Ldo_self_tock
.Lno_self_tock:
    ldr x22, [x20, #0x188]
    add x22, x22, #1
    str x22, [x20, #0x188]
    ldr x23, [x20, #0x180]
    cmp x22, x23
    b.hs .Lresume_exit_xnu
    mrs x22, cntvct_el0
    ldr x23, [x20, #0x1a0]
    add x23, x22, x23
.Lspin_100ms:
    mrs x22, cntvct_el0
    cmp x22, x23
    b.lo .Lspin_100ms
    mrs x21, isr_el1
    ldr x22, [x20, #0xa0]
    orr x22, x22, x21
    str x22, [x20, #0xa0]
    ldr x21, [x20, #0xe0]
    add x3, x21, #0x400
    mov x18, x3
    mov x0, #0x300000
    ldr x22, [x20, #0x58]
    br x22
.Ldo_self_tock:
    ldr x25, [x20, #0x1d0]
    cmp x25, #1
    b.eq .Lsw_assert
    ldr x21, [x20, #0x198]
    movz w22, #0x8000, lsl #16
    str w22, [x21, #0x28]
    str w22, [x21, #0x08]
    b .Lassert_readback
.Lsw_assert:
    ldr x21, [x20, #0x1d8]
    ldr x26, [x20, #0x198]
    ldr x27, [x20, #0x1e0]
    ldr w22, [x20, #0x1e8]
    add x28, x21, x27
    str w22, [x28, #0x000]
    str w22, [x28, #0x180]
.Lassert_readback:
    cmp x25, #1
    csel x26, x26, x21, eq
    ldr w23, [x26]
    dsb sy
    isb
    mov x23, #4096
.Lpoll_set:
    mrs x24, isr_el1
    tbnz x24, #7, .Lset_seen
    subs x23, x23, #1
    b.ne .Lpoll_set
    ldr x23, [x20, #0x1c0]
    add x23, x23, #1
    str x23, [x20, #0x1c0]
.Lset_seen:
    ldr x23, [x20, #0x1b0]
    orr x23, x23, x24
    str x23, [x20, #0x1b0]
    .rept 16
    nop
    .endr
    isb
    cmp x25, #1
    b.eq .Lsw_clear
    cmp x25, #3
    b.ne .Lipi_clear
    ldr w23, [x21, #0x04]
    str x23, [x20, #0x1f0]
.Lipi_clear:
    str w22, [x21, #0x0c]
    str w22, [x21, #0x24]
    b .Lclear_readback
.Lsw_clear:
    str w22, [x28, #0x080]
    str w22, [x28, #0x100]
.Lclear_readback:
    ldr w23, [x26]
    dsb sy
    isb
    mov x23, #4096
.Lpoll_clear:
    mrs x24, isr_el1
    tbz x24, #7, .Lclear_seen
    subs x23, x23, #1
    b.ne .Lpoll_clear
    ldr x23, [x20, #0x1c8]
    add x23, x23, #1
    str x23, [x20, #0x1c8]
.Lclear_seen:
    ldr x23, [x20, #0x1b8]
    orr x23, x23, x24
    str x23, [x20, #0x1b8]
    ldr x23, [x20, #0x1a8]
    add x23, x23, #1
    str x23, [x20, #0x1a8]
    ret
.Lresume_exit_xnu:
    ldr x21, [x20, #0xd0]
    cbz x21, 2f
    ldr x21, [x20, #0x28]
    msr sctlr_el1, x21
    isb
2:
    ldr x22, [x20, #0x178]
    tbz x22, #0, 4f
    ldr x21, [x20, #0x148]
    msr mdscr_el1, x21
4:
    tbz x22, #1, 5f
    ldr x21, [x20, #0x150]
    msr s3_0_c15_c3_0, x21
5:
    tbz x22, #2, 6f
    ldr x21, [x20, #0x158]
    msr cntkctl_el1, x21
6:
    isb
    ldr x21, [x20, #0x08]
    msr tcr_el1, x21
    ldr x21, [x20, #0x00]
    msr mair_el1, x21
    ldr x21, [x20, #0x18]
    msr ttbr1_el1, x21
    dsb sy
    isb
    tlbi vmalle1
    dsb sy
    isb
    ic iallu
    dsb nsh
    isb
    ldr x21, [x20, #0x20]
    msr vbar_el1, x21
    isb
    ldr x21, [x20, #0xd8]
    msr tpidr_el1, x21
    isb
    mov x21, #6
    str x21, [x20, #0x78]
    ldr x21, [x20, #0x38]
    mov sp, x21
    mov x0, #0
    ldr x21, [x20, #0x68]
    br x21

    .org 0x680
    .global v116_abort_resume
v116_abort_resume:
.Labort_resume:
    ldr x21, [x20, #0xd0]
    cbz x21, 3f
    ldr x21, [x20, #0x28]
    msr sctlr_el1, x21
    isb
3:
    ldr x22, [x20, #0x178]
    tbz x22, #0, 4f
    ldr x21, [x20, #0x148]
    msr mdscr_el1, x21
4:
    tbz x22, #1, 5f
    ldr x21, [x20, #0x150]
    msr s3_0_c15_c3_0, x21
5:
    tbz x22, #2, 6f
    ldr x21, [x20, #0x158]
    msr cntkctl_el1, x21
6:
    isb
    ldr x21, [x20, #0x08]
    msr tcr_el1, x21
    ldr x21, [x20, #0x00]
    msr mair_el1, x21
    ldr x21, [x20, #0x18]
    msr ttbr1_el1, x21
    dsb sy
    isb
    tlbi vmalle1
    dsb sy
    isb
    ic iallu
    dsb nsh
    isb
    ldr x21, [x20, #0x20]
    msr vbar_el1, x21
    isb
    ldr x21, [x20, #0xd8]
    msr tpidr_el1, x21
    isb
    ldr x21, [x20, #0x38]
    mov sp, x21
    mov x0, #-5
    ldr x21, [x20, #0x68]
    br x21
    .space 4096 - (. - v116_low_start), 0

    .section .text.v116_vector, "ax", %progbits
    .balign 2048
    .global v116_vector_start
v116_vector_start:
    .set slot, 0
    .rept 16
    mov x17, #slot
    b .Lvector_handle
    .space 120, 0
    .set slot, slot + 1
    .endr
    .org 0x880
.Lexpected_elr: .quad 0
.Lresume_va: .quad 0
.Labort_resume_va: .quad 0
.Lctx_pa: .quad 0
    .org 0x900
.Lvector_handle:
    b .Lvector_unexpected
.Lvector_unexpected:
    ldr x20, .Lctx_pa
    str x17, [x20, #0xa8]
    str x0, [x20, #0xf0]
    str x1, [x20, #0xf8]
    str x2, [x20, #0x100]
    str x3, [x20, #0x108]
    mrs x16, esr_el1
    str x16, [x20, #0xb0]
    mrs x16, far_el1
    str x16, [x20, #0xb8]
    mrs x16, elr_el1
    str x16, [x20, #0xc0]
    mrs x16, spsr_el1
    str x16, [x20, #0xc8]
    mrs x16, tpidr_el1
    str x16, [x20, #0x110]
    mrs x16, sctlr_el1
    str x16, [x20, #0x118]
    mrs x16, tcr_el1
    str x16, [x20, #0x120]
    mrs x16, ttbr0_el1
    str x16, [x20, #0x128]
    mrs x16, ttbr1_el1
    str x16, [x20, #0x130]
    mrs x16, vbar_el1
    str x16, [x20, #0x138]
    mrs x16, mair_el1
    str x16, [x20, #0x140]
    mrs x16, mdscr_el1
    str x16, [x20, #0x160]
    mrs x16, s3_0_c15_c3_0
    str x16, [x20, #0x168]
    mrs x16, cntkctl_el1
    str x16, [x20, #0x170]
    mov x16, #0xee00
    orr x16, x16, x17
    str x16, [x20, #0x78]
    mov x16, #0x3c5
    msr spsr_el1, x16
    ldr x16, .Labort_resume_va
    msr elr_el1, x16
    isb
    eret
    .space 4096 - (. - v116_vector_start), 0
