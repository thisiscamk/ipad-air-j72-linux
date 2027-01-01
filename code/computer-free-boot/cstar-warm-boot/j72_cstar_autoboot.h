/* SPDX-License-Identifier: MIT */
#ifndef J72_CSTAR_AUTOBOOT_H
#define J72_CSTAR_AUTOBOOT_H

#include "types.h"

/*
 * On-device J72 warm C* autoboot (Issue #994 Stage 4):
 * Parses the appended DTB + gzip ARM64 kernel + m1n1_initramfs staged after
 * _payload_start, plans C* placement via cstar_plan_only(), wakes CPU1 in
 * WFE spin-table mode, finalizes C* K2 FDT, brings up cpufreq and J72 eDP/ADBE
 * display, restores the XNU sleep-hook page at 0x803bab014 with SHA-256
 * verification, and prepares next_stage via kboot_boot().
 *
 * Returns 0 on success (next_stage.entry set), -1 on refusal (nothing of XNU
 * overwritten; caller falls back to proxy / WD0 auto-return to iOS).
 */
int j72_cstar_autoboot(void);

#endif
