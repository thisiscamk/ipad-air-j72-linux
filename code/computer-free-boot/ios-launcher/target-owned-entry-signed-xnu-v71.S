/* Step-1 V13 terminal target: Direct Warm-Wake -> m1n1 + Linux (bypasses Apple iBEC).
 *
 *   1. Validates all payload/transition/descriptor/XOR64/USB-cfg0 fields before commit;
 *      any pre-commit refusal restores caller registers and returns cleanly via `br x15`.
 *   2. Phase A (proven live in V12b): gathers 11.2-MiB cold-proven boot-omarchy-installed-root.bin
 *      + boot_args + ADT to [0x80c000000, image_end) with ARMv8-A MMU-off cache ordering:
 *      pre-copy `dc civac; dsb sy`, copy, zero inter-padding, post-copy `dsb sy; dc ivac;
 *      dsb sy; ic iallu; dsb sy; isb`, and loader first-qword readback at 0x80c000800.
 *   3. Milestone 1 (Option A tethered USB DWC2 witness, proven live in V12b):
 *      emits one 600 ms D+ connect pulse using live-ADT cfg0/cfg1 & J72 usb-complex 0x20c900000,
 *      then cleanly disconnects and soft-resets DWC2 (CSFTRST) + 2500 ms quiet gap.
 *   4. Phase B (Direct m1n1 Handoff): rearms 120 s safety watchdog, sets x0 = boot_args_pa
 *      (relocated), x1 = x2 = x3 = 0, and branches directly to 0x80c000800 (m1n1 EL1 entry).
 */

#ifdef HOST_UNIT_TEST
    .macro arm_watchdog low, high
    nop
    .endm
    .macro do_dc_civac reg
    nop
    .endm
    .macro do_dc_ivac reg
    nop
    .endm
    .macro do_ic_iallu
    nop
    .endm
    .macro do_terminal_branch reg
    str x0, [x17, #120]             /* record incoming boot_args_pa (x0) for test */
    mov x0, \reg                    /* return loader entry address */
    adr x16, .Lscratch
    ldr x30, [x16, #112]
    ret
    .endm
    .macro do_park
    adr x16, .Lscratch
    ldr x30, [x16, #112]
    mov x0, #-2
    ret
    .endm
    .macro do_reject_branch reg
    adr x16, .Lscratch
    ldr x30, [x16, #112]
    mov x0, #-1
    ret
    .endm
#else
    .macro arm_watchdog low, high
    movz x9, #0x7000
    movk x9, #0x0e02, lsl #16
    movk x9, #0x2, lsl #32
    str wzr, [x9, #0x0c]
    movz w10, #\low
    movk w10, #\high, lsl #16
    str w10, [x9, #0x04]
    movz w10, #0x8000, lsl #16
    str w10, [x9, #0x00]
    movz w10, #4
    str w10, [x9, #0x0c]
    str wzr, [x9, #0x00]
    ldr wzr, [x9, #0x0c]
    .endm
    .macro do_dc_civac reg
    dc civac, \reg
    .endm
    .macro do_dc_ivac reg
    dc ivac, \reg
    .endm
    .macro do_ic_iallu
    ic iallu
    .endm
    .macro do_terminal_branch reg
    br \reg
    .endm
    .macro do_park
    wfe
    b .Lpark
    .endm
    .macro do_reject_branch reg
    br \reg
    .endm
#endif

    .section .text.j72_owned_entry_direct_m1n1_v13, "ax", %progbits
    .balign 64
    .global j72_v13_direct_m1n1_start
j72_v13_direct_m1n1_start:
.Ltarget_start:
    /* Save all caller registers we use before commit for lossless .Lreject. */
    adr x16, .Lscratch
    stp x0, x1, [x16, #0]
    stp x2, x3, [x16, #16]
    stp x4, x5, [x16, #32]
    stp x6, x7, [x16, #48]
    stp x8, x11, [x16, #64]
    stp x12, x13, [x16, #80]
    str x14, [x16, #96]
    mrs x9, nzcv
    str x9, [x16, #104]
    str x30, [x16, #112]

    adr x8, .Lv13_config

    /* 1. Validate core payload/transition config and USB PHY cfg0 tunable. */
    ldr x0, [x8, #0x00]             /* transition_pa */
    cbz x0, .Lreject
    tst x0, #0xffff
    b.ne .Lreject
    ldr x1, [x8, #0x08]             /* descriptor_table_pa */
    add x2, x0, #0x3, lsl #12
    cmp x1, x2
    b.ne .Lreject

    ldr w2, [x8, #0x10]             /* descriptor_count */
    cbz w2, .Lreject
    mov w9, #640
    cmp w2, w9
    b.hi .Lreject
    ldr w9, [x8, #0x14]             /* descriptor_bytes */
    lsl w10, w2, #5
    cmp w9, w10
    b.ne .Lreject
    mov w10, #0x5000
    cmp w9, w10
    b.hi .Lreject

    ldr x3, [x8, #0x20]             /* image_pa */
    cbz x3, .Lreject
    tst x3, #0x3fff
    b.ne .Lreject
    ldr x4, [x8, #0x28]             /* image_end */
    tst x4, #0xfff
    b.ne .Lreject
    cmp x4, x3
    b.ls .Lreject
    ldr x5, [x8, #0x30]             /* image_bytes */
    cmp x5, #0x808
    b.lo .Lreject
    adds x9, x3, x5                 /* image_pa + image_bytes */
    b.cs .Lreject
    ldr x6, [x8, #0x38]             /* boot_args_pa */
    cmp x9, x6
    b.hi .Lreject
    cmp x6, x4
    b.hs .Lreject

    ldr x9, [x8, #0x40]             /* expected_loader_qword */
    cbz x9, .Lreject

    ldr w9, [x8, #0xb8]             /* usb_cfg0_device (nonzero on J72) */
    cbz w9, .Lreject

    /* 2. Verify descriptor table XOR64 checksum and every descriptor entry. */
    mov x11, x1                     /* descriptor_table_pa */
    mov w10, w2                     /* descriptor_count */
    mov x12, xzr                    /* running xor64 */
.Lcheck_desc:
    ldp x0, x1, [x11]               /* x0=src, x1=dst */
    ldp x6, x7, [x11, #16]          /* x6=len, x7=cap */
    eor x12, x12, x0
    eor x12, x12, x1
    eor x12, x12, x6
    eor x12, x12, x7

    movz x9, #0x1, lsl #16
    cmp x7, x9
    b.ne .Lreject
    cbz x6, .Lreject
    cmp x6, x7
    b.hi .Lreject
    tst x0, #7
    b.ne .Lreject
    tst x1, #7
    b.ne .Lreject

    and x9, x0, #0xffff
    adds x9, x9, x6
    b.cs .Lreject
    cmp x9, x7
    b.hi .Lreject

    cmp x1, x3
    b.lo .Lreject
    adds x9, x1, x6
    b.cs .Lreject
    cmp x9, x4
    b.hi .Lreject

    /* Source chunk disjoint from destination [image_pa, image_end). */
    and x9, x0, #0xffffffffffff0000
    adds x0, x9, x7
    b.cs .Lreject
    cmp x9, x4
    b.hs .Ldesc_no_img_ov
    cmp x0, x3
    b.hi .Lreject
.Ldesc_no_img_ov:
    add x11, x11, #32
    subs w10, w10, #1
    b.ne .Lcheck_desc

    ldr x9, [x8, #0x18]             /* expected descriptor_xor64 */
    cmp x12, x9
    b.ne .Lreject

    /* ================= COMMITTED TERMINAL BOUNDARY ================= */
    adr x9, .Ltarget_start
    str x9, [x17, #80]
    dsb sy

    /* ---------- Phase A: Payload + boot_args + ADT gather to 0x80c000000 ---------- */
    mov x11, x3
.Lpay_pre_civac:
    do_dc_civac x11
    add x11, x11, #64
    cmp x11, x4
    b.lo .Lpay_pre_civac
    dsb sy

    ldr x11, [x8, #0x08]            /* descriptor_table_pa */
    ldr w12, [x8, #0x10]            /* descriptor_count */
.Lpay_desc:
    ldp x0, x1, [x11]               /* x0=src, x1=dst */
    ldr x2, [x11, #16]              /* x2=len */
.Lpay_qword:
    cmp x2, #8
    b.lo .Lpay_byte
    ldr x9, [x0], #8
    str x9, [x1], #8
    sub x2, x2, #8
    b .Lpay_qword
.Lpay_byte:
    cbz x2, .Lpay_next
    ldrb w9, [x0], #1
    strb w9, [x1], #1
    sub x2, x2, #1
    b .Lpay_byte
.Lpay_next:
    add x11, x11, #32
    subs w12, w12, #1
    b.ne .Lpay_desc

    /* Zero inter-padding [image_pa + image_bytes, boot_args_pa). */
    add x0, x3, x5
    ldr x1, [x8, #0x38]             /* boot_args_pa */
.Lpay_zero:
    cmp x0, x1
    b.hs .Lpay_zero_done
    strb wzr, [x0], #1
    b .Lpay_zero
.Lpay_zero_done:

    /* Post-copy DSB + DC IVAC (invalidate-only!) + DSB + IC IALLU + DSB + ISB. */
    dsb sy
    mov x11, x3
.Lpay_post_ivac:
    do_dc_ivac x11
    add x11, x11, #64
    cmp x11, x4
    b.lo .Lpay_post_ivac
    dsb sy
    do_ic_iallu
    dsb sy
    isb

    /* Verify m1n1 loader first qword at image_pa + 0x800 before USB pulse & jump. */
    add x0, x3, #0x800
    ldr x1, [x0]
    ldr x2, [x8, #0x40]
    cmp x1, x2
    b.ne .Lpark

    /* V103: skip the early wake-time CPACR probe. The first check-in occurs
     * inside the reused V102 module after its EL1 register restore. */
    nop

    /* ---------- Milestone 1: USB DWC2 Connect Pulse #1 + Clean Reset ---------- */
    bl .Lusb_dwc2_init_hw
    bl .Lusb_dwc2_pulse_and_reset

    /* ---------- Phase B: Rearm 120 s safety WDT & Direct Enter m1n1 ---------- */
    /* 120.3 s @ 24 MHz = 0xac180000 ticks (m1n1 wdt_disable clears on startup). */
    arm_watchdog 0x0000, 0xac18
    ldr x0, [x8, #0x38]             /* x0 = boot_args_pa (relocated) */
    /* V71: move only the copied m1n1 heap start past the verified XNU
     * TTBR1 root/L2/L3 pages. Reject any different live boot-args value. */
    ldr x9, [x0, #0x20]
    movz x10, #0x4000
    movk x10, #0x0544, lsl #16
    movk x10, #0x0008, lsl #32
    cmp x9, x10
    b.ne .Lpark
    movz x10, #0x0000
    movk x10, #0x0d00, lsl #16
    movk x10, #0x0008, lsl #32
    str x10, [x0, #0x20]
    dc cvac, x0
    dsb sy
    isb
    mov x1, xzr
    mov x2, xzr
    mov x3, xzr
    ldr x16, [x8, #0x20]            /* image_pa (0x80c000000) */
    add x16, x16, #0x800            /* m1n1 entry = image_pa + 0x800 (0x80c000800) */
#ifndef HOST_UNIT_TEST
    /* Commit CPU1 routing only after all refusal paths and the USB witness. */
    add x9, x16, #0xfc             /* m1n1 _start_cpu = image_pa + 0x8fc */
    str x9, [x17, #120]
    add x10, x17, #120
    dc cvac, x10
    dsb sy
    isb
#endif
    do_terminal_branch x16

.Lpark:
    do_park

.Lreject:
    adr x16, .Lscratch
    ldr x9, [x16, #104]
    msr nzcv, x9
    ldr x14, [x16, #96]
    ldp x12, x13, [x16, #80]
    ldp x8, x11, [x16, #64]
    ldp x6, x7, [x16, #48]
    ldp x4, x5, [x16, #32]
    ldp x2, x3, [x16, #16]
    ldp x0, x1, [x16, #0]
    ldr x16, [x17, #88]
    ldr x10, [x17, #72]
    ldr x9, [x17, #64]
    do_reject_branch x15

/* =========================================================================
 * Bounded bare-metal S5L8960X PMGR + AUSB-PHY + DWC2 witness helpers.
 * ========================================================================= */
#ifdef HOST_UNIT_TEST
.Lusb_dwc2_init_hw:
    ldr x9, [x17, #96]
    add x9, x9, #1
    str x9, [x17, #96]
    ldr x9, [x8, #0xb8]
    str x9, [x17, #112]
    ret

.Lusb_dwc2_pulse_and_reset:
    ldr x9, [x17, #104]
    add x9, x9, #1
    str x9, [x17, #104]
    ret
#else
.Ldelay_ticks:
    mrs x1, cntpct_el0
    add x1, x1, x0
.Ldelay_spin:
    mrs x2, cntpct_el0
    cmp x2, x1
    b.lo .Ldelay_spin
    ret

.Lpmgr_on:
    ldr w9, [x0]
    movz w10, #0x030f
    movk w10, #0x1000, lsl #16
    bic w9, w9, w10
    orr w9, w9, #0xf
    str w9, [x0]
    dsb sy
    mrs x1, cntpct_el0
    movz x2, #12000                 /* 500 us @ 24 MHz */
    add x1, x1, x2
.Lpmgr_poll:
    ldr w9, [x0]
    ubfx w9, w9, #4, #4
    cmp w9, #0xf
    b.eq .Lpmgr_done
    mrs x2, cntpct_el0
    cmp x2, x1
    b.lo .Lpmgr_poll
.Lpmgr_done:
    ret

.Lusb_dwc2_init_hw:
    mov x7, x30

    /* 1. Power on ps_usb (0x20e020158), ps_usbctrl (0x160), ps_usbotg (0x188). */
    movz x6, #0x2, lsl #32
    movk x6, #0x0e02, lsl #16
    add x0, x6, #0x158
    bl .Lpmgr_on
    add x0, x6, #0x160
    bl .Lpmgr_on
    add x0, x6, #0x188
    bl .Lpmgr_on

    /* Synchronous reset pulse on ps_usbotg. */
    add x11, x6, #0x188
    ldr w9, [x11]
    bic w9, w9, #0x300
    orr w9, w9, #0x400
    str w9, [x11]
    dsb sy
    orr w9, w9, #0x80000000
    str w9, [x11]
    dsb sy
    movz x0, #1200
    bl .Ldelay_ticks
    ldr w9, [x11]
    bic w9, w9, #0x300
    bic w9, w9, #0x80000000
    str w9, [x11]
    dsb sy
    bic w9, w9, #0x400
    str w9, [x11]
    dsb sy
    movz x0, #1200
    bl .Ldelay_ticks

    /* 2. USB complex S5L8960X DRAM remap (0x20c900000 on J72). */
    movz x6, #0x2, lsl #32
    movk x6, #0x0c90, lsl #16
    movz w9, #0x108
    str w9, [x6, #0x1c]
    str w9, [x6, #0x3c]
    str w9, [x6, #0x5c]
    str w9, [x6, #0x7c]

    /* 3. AUSB PHY init at 0x20c000020 using live-ADT cfg0/cfg1 tunables. */
    movk x6, #0x0c00, lsl #16
    add x11, x6, #0x20
    ldr w9, [x8, #0xb8]
    str w9, [x11, #0x08]
    ldr w9, [x8, #0xbc]
    str w9, [x11, #0x0c]
    ldr w9, [x11, #0x00]
    orr w9, w9, #1
    str w9, [x11, #0x00]
    dsb sy
    movz x0, #480
    bl .Ldelay_ticks
    ldr w9, [x11, #0x00]
    bic w9, w9, #0x0c
    str w9, [x11, #0x00]
    dsb sy
    movz x0, #480
    bl .Ldelay_ticks
    ldr w9, [x11, #0x00]
    bic w9, w9, #1
    str w9, [x11, #0x00]
    dsb sy
    movz x0, #480
    bl .Ldelay_ticks
    ldr w9, [x11, #0x04]
    bic w9, w9, #2
    str w9, [x11, #0x04]
    dsb sy
    movz x0, #36000
    bl .Ldelay_ticks

    /* 4. DWC2 init at 0x20c100000. */
    add x12, x6, #0x100, lsl #12
    ldr w9, [x12, #0x40]
    and w9, w9, #0xffff0000
    movz w10, #0x4f54, lsl #16
    cmp w9, w10
    b.ne .Lusb_init_ret

    ldr w9, [x12, #0x804]
    orr w9, w9, #2
    str w9, [x12, #0x804]
    ldr w9, [x12, #0x10]
    orr w9, w9, #1
    str w9, [x12, #0x10]
    dsb sy
    mrs x1, cntpct_el0
    movz x2, #0xa980
    movk x2, #0x0003, lsl #16       /* 10 ms */
    add x1, x1, x2
.Ldwc2_rst_poll:
    ldr w9, [x12, #0x10]
    tbz w9, #0, .Ldwc2_rst_done
    mrs x2, cntpct_el0
    cmp x2, x1
    b.lo .Ldwc2_rst_poll
.Ldwc2_rst_done:
    movz x0, #12000
    bl .Ldelay_ticks

    ldr w9, [x12, #0x48]
    ubfx w9, w9, #6, #2
    ldr w10, [x12, #0x0c]
    movz w16, #0x2400
    cmp w9, #3
    b.eq .Lusb_phy16
    cmp w9, #1
    b.ne .Lusb_set_cfg
    tbz w10, #3, .Lusb_set_cfg
.Lusb_phy16:
    movz w16, #0x1408
.Lusb_set_cfg:
    ldr w9, [x12, #0x804]
    orr w9, w9, #2
    str w9, [x12, #0x804]
    str w16, [x12, #0x0c]
    mov w9, #4
    str w9, [x12, #0x800]
    str wzr, [x12, #0x18]
    str wzr, [x12, #0x810]
    str wzr, [x12, #0x814]
    str wzr, [x12, #0x81c]
    dsb sy

.Lusb_init_ret:
    ret x7

.Lusb_dwc2_pulse_and_reset:
    mov x7, x30
    movz x6, #0x2, lsl #32
    movk x6, #0x0c00, lsl #16
    add x11, x6, #0x20              /* ausbphy0 */
    add x12, x6, #0x100, lsl #12    /* dwc2 */

    /* Assert D+ pull-up: DCTL.SftDisCon = 0, VBUSDET_FORCE_EN = 1. */
    ldr w9, [x12, #0x804]
    bic w9, w9, #2
    str w9, [x12, #0x804]
    ldr w9, [x11, #0x04]
    orr w9, w9, #2
    str w9, [x11, #0x04]
    dsb sy

    /* Hold connect for 600 ms (0x00dbba00 ticks @ 24 MHz). */
    movz x0, #0xba00
    movk x0, #0x00db, lsl #16
    bl .Ldelay_ticks

    /* Clean disconnect + DWC2 CSFTRST so m1n1 enters a pristine USB core. */
    ldr w9, [x12, #0x804]
    orr w9, w9, #2
    str w9, [x12, #0x804]
    ldr w9, [x11, #0x04]
    bic w9, w9, #2
    str w9, [x11, #0x04]
    ldr w9, [x12, #0x10]
    orr w9, w9, #1
    str w9, [x12, #0x10]
    dsb sy
    mrs x1, cntpct_el0
    movz x2, #0xa980
    movk x2, #0x0003, lsl #16       /* 10 ms bounded poll */
    add x1, x1, x2
.Ldwc2_clean_poll:
    ldr w9, [x12, #0x10]
    tbz w9, #0, .Ldwc2_clean_done
    mrs x2, cntpct_el0
    cmp x2, x1
    b.lo .Ldwc2_clean_poll
.Ldwc2_clean_done:

    /* Quiet gap 2500 ms (0x03938700 ticks @ 24 MHz) for clean host teardown. */
    movz x0, #0x8700
    movk x0, #0x0393, lsl #16
    bl .Ldelay_ticks
    ret x7
#endif

    .global j72_v13_direct_m1n1_code_end
j72_v13_direct_m1n1_code_end:
    .space 1728 - (. - j72_v13_direct_m1n1_start), 0
    .balign 64
    .global j72_v13_direct_m1n1_config
j72_v13_direct_m1n1_config:
.Lv13_config:
    .space 192, 0
    .balign 64
    .global j72_v13_direct_m1n1_scratch
j72_v13_direct_m1n1_scratch:
.Lscratch:
    .space 128, 0
    .global j72_v13_direct_m1n1_blob_end
j72_v13_direct_m1n1_blob_end:
    .balign 64

.Lv55_probe:
    /* V71 signed XNU CPACR path; F watchdog covers any EL3 refusal. */
    msr daifset, #0xf
    ldr x14, [x8, #0x00]
    add x14, x14, #0x10, lsl #12
    mov sp, x14
    arm_watchdog 0xfc00, 0x80be
    ldr x11, [x8, #0x48]
    ldr x12, [x8, #0x50]
    ldr x13, [x8, #0x58]
    ldr x15, [x8, #0x68]
    ldr x16, [x8, #0x70]
    msr mair_el1, x11
    arm_watchdog 0xee00, 0x7997
    msr tcr_el1, x12
    arm_watchdog 0x5000, 0xaba9
    msr ttbr0_el1, x16
    msr ttbr1_el1, x13
    ldr x16, [x8, #0x88]        /* owned VBAR at target_pa+0x1800 */
    msr vbar_el1, x16
    dsb ish
    isb
    tlbi vmalle1
    dsb ish
    isb
    msr sctlr_el1, x15
    isb
    movz x0, #0x30, lsl #16
    mov x3, xzr                 /* signed fallthrough faults at VA 0x450 */
    ldr x16, [x8, #0x78]        /* signed XNU VA from same-boot handoff */
    br x16
    .global v71_exception_return
v71_exception_return:
    ldr x3, [x8, #0x20]        /* restore image_pa for Phase A */
    bic x15, x15, #1
    bic x15, x15, #4
    bic x15, x15, #0x1000
    msr sctlr_el1, x15
    isb
    msr vbar_el1, xzr
    msr ttbr1_el1, xzr
    msr ttbr0_el1, xzr
    arm_watchdog 0xa800, 0x55d4    /* G: 60 s after signed return */
    ret
    .space 4096 - (. - j72_v13_direct_m1n1_start), 0
    .section .note.GNU-stack, "", %progbits
