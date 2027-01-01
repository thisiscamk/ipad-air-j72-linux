/* SPDX-License-Identifier: MIT */
#ifndef J72_CSTAR_AUTOBOOT_H
#define J72_CSTAR_AUTOBOOT_H

#include "types.h"

/*
 * Generic post-SMP restore entry for warm sleep/wake handoffs where secondary
 * cores exit through a temporarily patched XNU instruction before entering the
 * spin table, after which the original XNU page must be restored so WatchTower
 * integrity checks pass during Linux runtime.
 */
struct warm_post_smp_restore_site {
    u64 page_pa;
    u32 word_offset;
    u32 guard_offset;
    u32 guard_w0;
    u32 guard_w1;
    u32 orig_word;
    u8 expected_page_sha256[32];
};

/*
 * On-device J72 warm C* autoboot (Issue #994 Stage 4):
 * Parses the appended bootargs (`root=...`), DTB, gzip ARM64 kernel, and
 * m1n1_initramfs staged after _payload_start, plans C* placement via
 * cstar_plan_only(), wakes CPU1 in WFE spin-table mode, finalizes C* K2 FDT,
 * brings up cpufreq and J72 eDP/ADBE display, applies any configured post-SMP
 * XNU restore sites with SHA-256 verification, and prepares next_stage via
 * kboot_boot().
 *
 * Returns 0 on success (next_stage.entry set), -1 on refusal (nothing of XNU
 * overwritten; caller falls back to proxy / WD0 auto-return to iOS).
 */
int j72_cstar_autoboot(void);

#endif
