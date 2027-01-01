# A7 computer-free warm-boot source map

Updated **1 January 2027**. These are **text-only source snapshots** from the
owner's iPad4,2 / J72AP work. Read the
[C\* warm-boot replication guide](../../CSTAR-WARM-BOOT-REPLICATION.md) and
[technical account](../../COMPUTER-FREE-BOOT.md) for live evidence and
qualification limits. The original
[one-shot state helper](one_shot_state.py) and
[test](test_one_shot_state.py) remain intact; that Python helper models the
earlier safety core and is not the current standalone iOS worker or attempt
journal.

| Directory | Contents | Role |
| --- | --- | --- |
| [cstar-warm-boot](cstar-warm-boot/) | **Latest (1 Jan 2027, Issue #994 / V196 `0.5.243`):** `m1n1-j72-warm-smp.patch`, `j72_cstar_autoboot.c`/`.h`, `m1n1-j72-cstar-autoboot.patch`, `asp-warm-cold-open.patch`, `j72_ans1_prep.c`, and `initramfs-init.sh` | **Cable-free on-device** merged warm `m1n1` + `CONFIG_ARM64_CSTAR` (`7.4.0-orchard-apple-4k`) 2-core SMP autoboot (zero host proxy) with WatchTower `0x803bab014` restore, unmodified `apple-adbe-h4` direct scanout, and PowerVR G6430 GPU |
| [kernel-patches](kernel-patches/) | Earlier `7.3.0-rc1` Watchtower FP hook patch (6 files), warm-boot `drivers/block/asp.c` `0x81`+`0x1b` patch, and `j72-ttbr1-dummy@83d1f0000` DTS reserved-memory patch | Earlier `v116` baseline patches for Dec 22 `7.3.0-rc1-orchard-apple-4k` and J72 DTB |
| [kernel-fp-runtime](kernel-fp-runtime/) | Six C/header/assembly/Makefile source files from the V163c SMP signed runtime | Discover live XNU slide, enter signed XNU EL1 for CPACR, transparently rearm EL0 FP/NEON per CPU using `AIC_TARGET_CPU` steering |
| [warmboot-init](warmboot-init/) | V162/V163c `/init`, explicit FP test assembly, original MMIO C display code, no-FP audit script | Hardened dummy-L3 TTBR1 prune, sleep-hook page restore, runtime setup, display/ASP bring-up, auto GPU & Speaker Audio, RW root mount, and unattended `switch_root` |
| [ios-launcher](ios-launcher/) | UIKit app, privileged worker, shared protocol/hash/lock code, V163c handoff C/assembly, CPU1 wake bridge (`bridge-owned-entry-v163-smp.S`), cable-less power policy (`power_policy_v163b.c`), and C tests | Verify selected artifacts, serialize attempts, allow cable-less battery boots (>=50%), stage/read back owned regions, and route CPU0/CPU1 into `m1n1` |

The display include was renamed from `v157_display.inc` to
`j72_warmboot_display.h`; its include line in `/init` changed. The diagnostic
Wi-Fi scan filter in `/init` also omits network names and hardware addresses.
Inspection
found ordinary C MMIO and bounded poll routines, register addresses and small
numeric tables, with no embedded firmware, panel calibration blob or binary
asset. The no-FP audit takes the path to **your own** built asset as a command
argument; it does not carry a local workspace path.

The standalone worker is built without `-DBO_QUALIFICATION_ONCE`, and
`route_a_attempt_evidence_v43.c` opens the journal with `O_TRUNC` while the
exclusive handoff lock serializes active attempts. Consecutive repeatable
launches have been verified live in V161/V162. `power_policy_v163b.c` removes
the `external_connected == 1` pre-boot gate while retaining battery-installed,
>=50% charge, and temperature safety checks. The Python `one_shot_state.py`
remains a separate, intentionally one-shot reference.

## Build boundaries

These selected snapshots are **not a turnkey build**. The iOS handoff C files
reference companion headers and adapters from the broader local research
tree, and the app needs its platform build/signing environment. Supply and
review those dependencies independently; this repository does not package
an Apple boot image, an exploit install flow, or generated binaries. The
physical addresses and page digest in `/init` are tied to this J72 image and
must be remeasured before another build or device.

`kernel-fp-runtime/v116_embedded.S` uses `.incbin` for two **generated**
templates. Generate these locally from `v116_low_transition.S` and the
`ios-launcher/vector-v71.S` assembly with an AArch64 assembler and object-copy
tool; keep the generated products outside the checkout. The six-file snapshot
alone is intentionally source only. Build the module against the exact
matching 4 KiB Orchard kernel headers.

`warmboot-init/init_v43.c` includes `v43_el1_snapshot.h` from
`ios-launcher/`; include that source directory when compiling. Compile the
freestanding `/init` with `-mgeneral-regs-only` and matching linker settings.
The no-FP audit needs a locally generated asset and adjacent component JSON
manifest, plus `llvm-nm-19` and `llvm-objdump-19`:

    python3 code/computer-free-boot/warmboot-init/audit_v159_nofp.py /path/to/your-built-asset

The included source does not install or launch anything merely by being
checked out. Keep retained iOS bootable and verify recovery before a live
handoff. Repeatable launches, dual-core SMP, cable-less unplugged cold boot,
PowerVR A7 Zink/Vulkan GPU desktop, `apple-vxd` H.264 decoding, M7
auto-rotation, and a 5-minute wall-charger soak + reconnect have been verified
live on the owner's J72; broader charger/100% termination, remaining
peripherals, upstream Mesa alignment, and suspend remain on the
[roadmap](../../ROADMAP.md).

Run the repository's offline Python safety-core test with:

    python3 code/computer-free-boot/test_one_shot_state.py

Code is GPL-2.0-only; see [license text](../LICENSES/GPL-2.0.txt).
