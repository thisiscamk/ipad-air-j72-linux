/* J72 owned-entry bridge: gate secondary CPUs before ANY result-page write.
 * The V3 bridge wrote MPIDR and saved registers before its Aff0 check, so a
 * secondary could overwrite the primary's result after target execution.
 * x9/x10/x16 are preserved on the secondary Apple-continuation path; x15/x17
 * are scratch under the existing hook ABI. Layout remains 4224 bytes.
 */
    .section .text.j72_owned_entry_bridge, "ax", %progbits
    .balign 64
    .global j72_owned_entry_bridge_start
j72_owned_entry_bridge_start:
    adr x17, j72_owned_entry_bridge_config
    ldr w15, [x17, #24]
    mrs x17, MPIDR_EL1
    and w17, w17, #0xff
    cmp w17, w15
    b.ne .Lsecondary_continue

    adr x17, j72_owned_entry_bridge_result
    str x9, [x17, #64]
    str x10, [x17, #72]
    str x16, [x17, #88]
    adr x17, j72_owned_entry_bridge_config
    ldr x15, [x17, #0]
    ldr x16, [x17, #8]
    ldr x9, [x17, #16]
    ldr w10, [x17, #24]
    adr x17, j72_owned_entry_bridge_result
    str x9, [x17, #48]
    mrs x9, MPIDR_EL1
    str x9, [x17, #8]
    and w9, w9, #0xff
    cmp w9, w10
    b.ne .Lcontinue
    mrs x9, CurrentEL
    str x9, [x17, #16]
    cmp x9, #4
    b.ne .Lcontinue
    mrs x9, SCTLR_EL1
    str x9, [x17, #24]
    movz x10, #0x1005
    tst x9, x10
    b.ne .Lcontinue
    mrs x9, TTBR0_EL1
    str x9, [x17, #32]
    mrs x10, TTBR1_EL1
    str x10, [x17, #40]
    orr x9, x9, x10
    cbnz x9, .Lcontinue
    mov w9, #1
    str w9, [x17, #56]
    dsb sy
    isb
    br x16
.Lcontinue:
    ldr x16, [x17, #88]
    ldr x10, [x17, #72]
    ldr x9, [x17, #64]
    br x15
.Lsecondary_continue:
    adr x17, j72_owned_entry_bridge_result
    ldr x15, [x17, #120]
    cbnz x15, .Lsecondary_go
    adr x17, j72_owned_entry_bridge_config
    ldr x15, [x17, #0]
.Lsecondary_go:
    br x15

    .space 320 - (. - j72_owned_entry_bridge_start), 0
    .global j72_owned_entry_bridge_config
j72_owned_entry_bridge_config:
    .quad 0
    .quad 0
    .quad 0
    .quad 0
    .rept 10
    .quad 0
    .endr

    .balign 4096
    .global j72_owned_entry_bridge_result
j72_owned_entry_bridge_result:
    .space 128
    .global j72_owned_entry_bridge_end
j72_owned_entry_bridge_end:
    .section .note.GNU-stack, "", %progbits
