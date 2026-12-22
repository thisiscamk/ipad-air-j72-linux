/* SPDX-License-Identifier: GPL-2.0 */
#ifndef J72_V116_CONTEXT_H
#define J72_V116_CONTEXT_H

#include <linux/types.h>
#include <linux/build_bug.h>
#include <linux/stddef.h>

struct v116_context {
	u64 linux_mair;       /* 0x00 */
	u64 linux_tcr;        /* 0x08 */
	u64 identity_ttbr0;   /* 0x10: observed after high entry installs root */
	u64 linux_ttbr1;      /* 0x18 */
	u64 linux_vbar;       /* 0x20 */
	u64 linux_sctlr;      /* 0x28 */
	u64 masked_daif;      /* 0x30 */
	u64 linux_high_sp;    /* 0x38 */
	u64 xnu_mair;         /* 0x40 */
	u64 xnu_tcr;          /* 0x48 */
	u64 xnu_ttbr1;        /* 0x50 */
	u64 signed_va;        /* 0x58 */
	u64 expected_opcode;  /* 0x60 */
	u64 high_return_va;   /* 0x68 */
	u64 observed_opcode;  /* 0x70 */
	u64 phase;            /* 0x78 */
	u64 owned_vbar;       /* 0x80 */
	u64 original_daif;    /* 0x88 */
	u64 original_ttbr0;   /* 0x90 */
	u64 isr_pre;          /* 0x98 */
	u64 isr_post;         /* 0xa0 */
	u64 unexpected_vec;   /* 0xa8 */
	u64 unexpected_esr;   /* 0xb0 */
	u64 unexpected_far;   /* 0xb8 */
	u64 unexpected_elr;   /* 0xc0 */
	u64 unexpected_spsr;  /* 0xc8 */
	u64 xnu_sctlr;        /* 0xd0 */
	u64 linux_tpidr;      /* 0xd8 */
	u64 fake_page_pa;      /* 0xe0 */
	u64 active_vbar;       /* 0xe8 */
	u64 unexpected_x0;     /* 0xf0 */
	u64 unexpected_x1;     /* 0xf8 */
	u64 unexpected_x2;     /* 0x100 */
	u64 unexpected_x3;     /* 0x108 */
	u64 unexpected_tpidr;  /* 0x110 */
	u64 unexpected_sctlr;  /* 0x118 */
	u64 unexpected_tcr;    /* 0x120 */
	u64 unexpected_ttbr0;  /* 0x128 */
	u64 unexpected_ttbr1;  /* 0x130 */
	u64 unexpected_vbar;   /* 0x138 */
	u64 unexpected_mair;   /* 0x140 */
	u64 linux_mdscr;       /* 0x148 */
	u64 linux_hid3;        /* 0x150 */
	u64 linux_cntkctl;     /* 0x158 */
	u64 unexpected_mdscr;  /* 0x160 */
	u64 unexpected_hid3;   /* 0x168 */
	u64 unexpected_cntkctl;/* 0x170 */
	u64 extra_flags;       /* 0x178 */
	u64 loop_target;       /* 0x180 */
	u64 loop_done;         /* 0x188 */
	u64 op_mode;           /* 0x190 */
	u64 aic_ipi_pa;        /* 0x198 */
	u64 spin_ticks;        /* 0x1a0 */
	u64 tock_count;        /* 0x1a8 */
	u64 tock_isr_mid;      /* 0x1b0 */
	u64 tock_isr_after;    /* 0x1b8 */
	u64 tock_set_miss;     /* 0x1c0 */
	u64 tock_clr_miss;     /* 0x1c8 */
	u64 tock_method;       /* 0x1d0 */
	u64 aic_hw_pa;         /* 0x1d8 */
	u64 sw_reg_off;        /* 0x1e0 */
	u64 sw_bit;            /* 0x1e8 */
	u64 tock_last_evt;     /* 0x1f0 */
};

static inline void v116_check_context_layout(void)
{
	BUILD_BUG_ON(offsetof(struct v116_context, linux_mair) != 0x00);
	BUILD_BUG_ON(offsetof(struct v116_context, linux_tcr) != 0x08);
	BUILD_BUG_ON(offsetof(struct v116_context, identity_ttbr0) != 0x10);
	BUILD_BUG_ON(offsetof(struct v116_context, linux_ttbr1) != 0x18);
	BUILD_BUG_ON(offsetof(struct v116_context, linux_vbar) != 0x20);
	BUILD_BUG_ON(offsetof(struct v116_context, linux_sctlr) != 0x28);
	BUILD_BUG_ON(offsetof(struct v116_context, masked_daif) != 0x30);
	BUILD_BUG_ON(offsetof(struct v116_context, linux_high_sp) != 0x38);
	BUILD_BUG_ON(offsetof(struct v116_context, xnu_mair) != 0x40);
	BUILD_BUG_ON(offsetof(struct v116_context, xnu_tcr) != 0x48);
	BUILD_BUG_ON(offsetof(struct v116_context, xnu_ttbr1) != 0x50);
	BUILD_BUG_ON(offsetof(struct v116_context, signed_va) != 0x58);
	BUILD_BUG_ON(offsetof(struct v116_context, expected_opcode) != 0x60);
	BUILD_BUG_ON(offsetof(struct v116_context, high_return_va) != 0x68);
	BUILD_BUG_ON(offsetof(struct v116_context, observed_opcode) != 0x70);
	BUILD_BUG_ON(offsetof(struct v116_context, phase) != 0x78);
	BUILD_BUG_ON(offsetof(struct v116_context, owned_vbar) != 0x80);
	BUILD_BUG_ON(offsetof(struct v116_context, original_daif) != 0x88);
	BUILD_BUG_ON(offsetof(struct v116_context, original_ttbr0) != 0x90);
	BUILD_BUG_ON(offsetof(struct v116_context, isr_pre) != 0x98);
	BUILD_BUG_ON(offsetof(struct v116_context, isr_post) != 0xa0);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_vec) != 0xa8);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_esr) != 0xb0);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_far) != 0xb8);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_elr) != 0xc0);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_spsr) != 0xc8);
	BUILD_BUG_ON(offsetof(struct v116_context, xnu_sctlr) != 0xd0);
	BUILD_BUG_ON(offsetof(struct v116_context, linux_tpidr) != 0xd8);
	BUILD_BUG_ON(offsetof(struct v116_context, fake_page_pa) != 0xe0);
	BUILD_BUG_ON(offsetof(struct v116_context, active_vbar) != 0xe8);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_x0) != 0xf0);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_x1) != 0xf8);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_x2) != 0x100);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_x3) != 0x108);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_tpidr) != 0x110);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_sctlr) != 0x118);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_tcr) != 0x120);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_ttbr0) != 0x128);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_ttbr1) != 0x130);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_vbar) != 0x138);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_mair) != 0x140);
	BUILD_BUG_ON(offsetof(struct v116_context, linux_mdscr) != 0x148);
	BUILD_BUG_ON(offsetof(struct v116_context, linux_hid3) != 0x150);
	BUILD_BUG_ON(offsetof(struct v116_context, linux_cntkctl) != 0x158);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_mdscr) != 0x160);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_hid3) != 0x168);
	BUILD_BUG_ON(offsetof(struct v116_context, unexpected_cntkctl) != 0x170);
	BUILD_BUG_ON(offsetof(struct v116_context, extra_flags) != 0x178);
	BUILD_BUG_ON(offsetof(struct v116_context, loop_target) != 0x180);
	BUILD_BUG_ON(offsetof(struct v116_context, loop_done) != 0x188);
	BUILD_BUG_ON(offsetof(struct v116_context, op_mode) != 0x190);
	BUILD_BUG_ON(offsetof(struct v116_context, aic_ipi_pa) != 0x198);
	BUILD_BUG_ON(offsetof(struct v116_context, spin_ticks) != 0x1a0);
	BUILD_BUG_ON(offsetof(struct v116_context, tock_count) != 0x1a8);
	BUILD_BUG_ON(offsetof(struct v116_context, tock_isr_mid) != 0x1b0);
	BUILD_BUG_ON(offsetof(struct v116_context, tock_isr_after) != 0x1b8);
	BUILD_BUG_ON(offsetof(struct v116_context, tock_set_miss) != 0x1c0);
	BUILD_BUG_ON(offsetof(struct v116_context, tock_clr_miss) != 0x1c8);
	BUILD_BUG_ON(offsetof(struct v116_context, tock_method) != 0x1d0);
	BUILD_BUG_ON(offsetof(struct v116_context, aic_hw_pa) != 0x1d8);
	BUILD_BUG_ON(offsetof(struct v116_context, sw_reg_off) != 0x1e0);
	BUILD_BUG_ON(offsetof(struct v116_context, sw_bit) != 0x1e8);
	BUILD_BUG_ON(offsetof(struct v116_context, tock_last_evt) != 0x1f0);
	BUILD_BUG_ON(sizeof(struct v116_context) != 0x1f8);
}

#endif
