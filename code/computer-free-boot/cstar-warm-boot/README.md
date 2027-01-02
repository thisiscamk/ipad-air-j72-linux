# J72 Merged Warm `m1n1` + `CONFIG_ARM64_CSTAR` Source Snapshots

Updated 2 January 2027. These text-only source files and diffs implement the
Orchard Linux Issue #994 warm merged `m1n1` + C\* (`7.4.0-orchard-apple-4k`)
path on **iPad Air 1 Cellular (`iPad4,2` / `J72AP` / `S5L8960X`)**, replacing
the earlier `v116` out-of-tree EL0 FP-trapping runtime.

Read the [step-by-step replication guide](../../../CSTAR-WARM-BOOT-REPLICATION.md)
and [warm-boot technical record](../../../COMPUTER-FREE-BOOT.md).

| File | Role |
| --- | --- |
| [m1n1-j72-warm-smp.patch](m1n1-j72-warm-smp.patch) | `src/start.S` + `src/smp.c` diff against the Orchard Issue #994 warm `m1n1` tree: pins `_j72_warm_cpu1_entry` at `+0x8fc` (matching the existing wake bridge), adds MMU-off zero-FP `j72_warm_cpu1_pen()` with CPU1 `ACC_CFG`/`CYC_OVRD` idle controls, and updates `smp_start_cpu()` to skip locked `RVBAR` and publish/consume `spin_table[1]` across MMU-on CPU0 and MMU-off CPU1 |
| [j72_cstar_autoboot.c](j72_cstar_autoboot.c) / [j72_cstar_autoboot.h](j72_cstar_autoboot.h) | On-device J72 Stage 4 C\* autoboot module for warm `m1n1` (`V197 / 0.5.244`): locates the appended `apple,j72` DTB, gzip ARM64 kernel, and `m1n1_initramfs` trailer after `_payload_start`, runs `cstar_plan_only()` with zero-overlap checks, unpacks `Image.gz`, wakes CPU1 in WFE spin-table mode, runs `kboot_prepare_dt()` + `kboot_cstar_k2_finalize()`, initializes `cpufreq` and J72 eDP/ADBE display (Stages 1–5), restores XNU sleep-hook page `0x803bab014` (`0x14000001`) with SHA-256 verification, runs `j72_warm_charger_prep()` (clears iOS-inherited `D2089 0x0010` bit 2 `INPUT_SUSPEND` + `CBTL1610 0x01`/`0x03` `CBTL_MUX_ROUTE`), and calls `kboot_boot()` with no host proxy |
| [m1n1-j72-cstar-autoboot.patch](m1n1-j72-cstar-autoboot.patch) | `Makefile` + `src/main.c` hook adding `j72_cstar_autoboot.o` and `WARM_AUTOBOOT=<seconds>` (3 s optional USB debug proxy window, then automatic on-device C\* boot) |
| [asp-warm-cold-open.patch](asp-warm-cold-open.patch) | Minimal `drivers/block/asp.c` diff ([OrchardLinux/linux#852](https://github.com/OrchardLinux/linux/pull/852)): allows `ASP_CMD_OPEN` (`0x1b`) and `ASP_CMD_OP_POWER_DIES` (`0x81`), writes the 13-word die-power payload into the allocated tag's `asp_q_cmd_data()`, and runs the warm cold-open sequence before `ASP_CMD_WRITE_UNLOCK` (`0x19`), gated on `/chosen/linux,booted-from-ios` |
| [j72_ans1_prep.c](j72_ans1_prep.c) | Small static userspace helper run from the warm initramfs: `--pmic-prep` enables D2089 WLED backlight (`0x0604`/`0x0605` + DWI) and resets Wi-Fi PMU (`0x0403: 0x0b -> 0x09`); default mode restores the 8 Bridge 10 fabric registers (`0x208000000`) and reloads locally supplied clean ANS1 firmware into `0x83f800000` while preserving the live per-device 208-byte `STKG` TLV |
| [initramfs-init.sh](initramfs-init.sh) | Warm C\* BusyBox `/init` script that runs `j72-ans1-prep --pmic-prep`, `j72-ans1-prep /ans1_clean.bin`, loads `asp.ko`, locates `root=PARTUUID=...`, creates the Orchard `05ac:1014` NCM+ACM USB gadget, and `switch_root`s into installed Omarchy-A |

No Apple firmware, clean ANS1 binary, XNU segment offsets, device serials,
keys, or partition UUIDs are distributed in this directory.
