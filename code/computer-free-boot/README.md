# A7 computer-free warm-boot source map

Updated 22 December 2026. These are **text-only source snapshots** from the
owner's iPad4,2 / J72AP work. Read the [technical account](../../COMPUTER-FREE-BOOT.md)
for live evidence and qualification limits. The original
[one-shot state helper](one_shot_state.py) and
[test](test_one_shot_state.py) remain intact; that Python helper models the
earlier safety core and is not the V159 iOS worker or attempt journal.

| Directory | Contents | Role |
| --- | --- | --- |
| [kernel-fp-runtime](kernel-fp-runtime/) | Six C/header/assembly/Makefile source files from the V152 signed runtime | Discover live XNU slide, enter signed XNU EL1 for CPACR, and transparently rearm unmodified EL0 FP/NEON |
| [warmboot-init](warmboot-init/) | V159 /init, explicit FP test assembly, original MMIO C display code, no-FP audit script | Restore and hash the sleep-hook page, configure runtime, bring up display/ASP, mount root RW, and switch root unattended |
| [ios-launcher](ios-launcher/) | UIKit app, privileged worker, shared protocol/hash/lock code, selected V159 handoff C/assembly and C tests | Verify selected artifacts, serialize attempts, stage/read back owned regions and enter the warm-boot path |

The display include was renamed from `v157_display.inc` to
`j72_warmboot_display.h`; its include line in `/init` changed. The diagnostic
Wi-Fi scan filter in `/init` also omits network names and hardware addresses.
Inspection
found ordinary C MMIO and bounded poll routines, register addresses and small
numeric tables, with no embedded firmware, panel calibration blob or binary
asset. The no-FP audit takes the path to **your own** built asset as a command
argument; it does not carry a local workspace path.

The V159 worker is built without `-DBO_QUALIFICATION_ONCE`.
`route_a_attempt_evidence_v43.c` opens the journal with `O_TRUNC`; the
exclusive handoff lock still serializes active attempts. The C source and
tests implement repeat launch, but a second consecutive no-reinstall hardware
launch has not been qualified. The Python `one_shot_state.py` remains a
separate, intentionally one-shot reference.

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
handoff. Warm-boot charging, second consecutive launch, blacklisted
peripherals and suspend remain outstanding as described in the
[roadmap](../../ROADMAP.md).

Run the repository's offline Python safety-core test with:

    python3 code/computer-free-boot/test_one_shot_state.py

Code is GPL-2.0-only; see [license text](../LICENSES/GPL-2.0.txt).
