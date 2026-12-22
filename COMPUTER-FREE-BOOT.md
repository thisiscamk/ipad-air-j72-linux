# Computer-free iOS-to-Omarchy warm boot on A7

Updated 22 December 2026. This is a source and evidence record for the owner's
iPad Air 1 Cellular (iPad4,2 / J72AP / A7 S5L8960X), with retained iOS 12.5.7
and an installed Omarchy-A root. It is an experimental, device-specific warm
boot. Public source is under [code/computer-free-boot](code/computer-free-boot/README.md).

## Proven result and evidence boundary

The **Boot Omarchy** iOS app and local privileged worker have handed off from
retained iOS to the existing 4 KiB Orchard Linux
`7.3.0-rc1-orchard-apple-4k` kernel with no kernel or DTB rebuild. V157 ran
for a 300-second post-handoff observation window, displayed the Omarchy-A
Quickshell lock screen and reported `2,974,408 / 2,974,408` successful
signed calls, `fail=0`, `kpp_hits=0`, and `wt_latched=0`. The owner
subsequently unlocked and used the live desktop. The preserved automated
camera frames end at the lock screen; the unlock is a separate owner
observation.

V159 (`0.5.201`) launched once with **zero host serial commands**. Its
automatic status reported `restore_rc=0`, `mountrw_rc=0`, and
`rw_probe_rc=0`: the installed `/dev/asp0n1p3` ext4 root was mounted
read-write and passed a write, `fsync`, and readback probe. The observer
captured installed-root systemd login, persistent Linux USB, and reachable
`usb0` SSH at `172.16.42.1:22`. The owner later observed a bright live
Omarchy-A desktop. The automated +290-second frame itself shows the splash,
and its serial capture has no intact final graphical, battery, charging, or
signed-call status line. Those V159 states cannot be inferred from that capture
alone.

V159 is a **standalone, repeat-capable build**, but hardware has not yet
completed a second consecutive launch without reinstalling. Sustained
wall-charger charging in warm-boot Omarchy-A remains unqualified. Retained
iOS remains the required charging and recovery fallback.

## Handoff architecture

```text
retained iOS 12.5.7 + Amethyst tfp0
  -> Boot Omarchy UIKit app
  -> local root worker: exact device/build and artifact checks, attempt lock
  -> handoff plug-in: owned staging, readback, signed-XNU entry and sleep hook
  -> retained iOS warm state -> 4 KiB Orchard Linux kernel and initramfs
  -> no-FP /init: display, XNU-page restore, runtime module, ASP, RW root
  -> switch_root -> installed Omarchy-A systemd, Labwc, Quickshell
```

The app is a local client. The worker verifies the selected handoff component
and dispatches the non-returning path. Amethyst supplies `tfp0` on the iOS
side; neither Wi-Fi, SSH, a Pi, nor a USB data host is needed after the tap.
Handoff code stages its own regions, checks retained/readback state, then
enters the sleep/wake path with bounded watchdog recovery to retained iOS.
The public files are source snapshots, not an installed app, an Apple image,
or a complete deployable package. Device-specific boot inputs and entitlement
provisioning must be supplied and verified separately.

The V159 worker is built without `-DBO_QUALIFICATION_ONCE`, so its earlier
qualification lockout does not block a later launch. Its attempt journal uses
`O_TRUNC` in place of the old `O_EXCL` behavior, allowing the next attempt
to start a fresh durable record. The exclusive runtime handoff lock still
guards simultaneous attempts. These changes and C tests establish the repeat
path in software; they do not substitute for a second live reboot test.
Earlier one-shot attempts remain historical, consumed experiments.

## Watchtower integrity fault and repair

The first sustained graphical runs repeatedly ended after roughly 95–155 s
with Watchtower syndrome `0xbf575401`, `WT_REASON_INTEGRITY_FAIL`. A V154
forwarder built without FP/NEON instructions copied `/dev/kmsg` fault records
to `ttyGS0` even when normal userspace logging had stopped. It exposed
`far = 0xfffffff0075ab000 + slide`, mapping to physical page
`0x803bab000`. That page contained **our own retained sleep-hook patch** at
`0x803bab014`: the handoff had not restored it before Linux proceeded.

V157 `/init` restores three original 32-bit instruction words:

| Physical address | Original word |
| --- | --- |
| `0x803bab00c` | `0xf0000d3e` |
| `0x803bab010` | `0x910493de` |
| `0x803bab014` | `0x14000001` |

It reads the full 4 KiB page, writes the words, issues barriers, rereads it,
and checks SHA-256 against the unmodified page digest
`6c459901d43b73f8d292b2d0f54d31805e788d76baaecf29a39fff97f243a15c`
before loading the FP runtime module. A mismatch fails the clean-restore gate.
This is a precise repair for the observed J72 page and image; another build
needs its own measured original page. V157's 300-second zero-fault run followed
this repair. It is not a guarantee against every future Watchtower fault.

## Transparent signed-XNU FP/NEON runtime

On this A7 warm boot, ordinary EL1 `CPACR_EL1` access is mediated by
Watchtower/KPP. Earlier experiments showed that a one-time permission change
does not keep EL0 FP/NEON usable across normal interrupts and scheduling.
The out-of-tree `v116_runtime_signed` module discovers the live XNU KASLR
slide, verifies the preserved XNU mapping and signed instruction, and uses a
controlled transition into Apple-signed XNU EL1 text for the `CPACR` write.
The exception return is checked and Linux translation/state is restored.

Transparent trap/return hooks rearm FP/NEON as needed for **unmodified**
userspace instructions. The chosen AIC tock method is `3`; V157/V159 sets
`slice_budget_us=0`, `slice_cooldown_us=250`, and `transparent=1`.
The Linux runtime does not patch `labwc`, `quickshell-qt61`,
`NetworkManager`, `bluetoothd`, or their FP instruction streams. V157's
full observation window reported the signed-call counts above with no captured
Watchtower latch. The module source has generated binary-template build
dependencies; those are built locally from published assembly and are never
committed here.

## No-FP unattended /init and installed root

V159's freestanding `/init` is built with `-mgeneral-regs-only` and
audited for no accidental FP/NEON opcodes before its explicit test
instruction. It does not wait for a host serial command. After USB gadget
and watchdog handoff, it brings up the display, discovers the live slide,
audits/prunes retained XNU mapping, restores and hashes the sleep-hook page,
loads/configures the signed runtime, sets up ANS/ASP storage, and mounts
`/dev/asp0n1p3` directly read-write. The RW probe verifies write, `fsync`,
and readback before `switch_root`. Optional `ttyGS0` is opened nonblocking;
its absence cannot hold the boot path hostage. Failure falls back to the
diagnostic shell.

V159 corrected V158's ext4 `EINVAL` by passing no mount data argument. The
standalone image unmasked `omarchy-powerd.service` and includes the in-kernel
`apple,d2089-tristar-charger` and `apple,j72-bq27545` drivers. This is a
charging-capable configuration, **not** sustained wall-charger qualification.
The warm-boot blacklist still excludes Audio MCA, Rogue GPU, VXD, and SIO;
sleep/suspend targets remain masked. These devices' computer-assisted results
do not qualify them in warm-boot Linux.

## Reuse and verification

1. Start from a computer-assisted boot of your exact target and a measured,
   recoverable installed root. Keep the retained OS bootable.
2. Review the [source map](code/computer-free-boot/README.md). Generate assembly
   templates locally; supply your own boot artifacts and measured page/hash
   values. The physical addresses above are J72 evidence, not portable A8/A9
   constants.
3. Compile `/init` with general registers only and run the no-FP audit on
   your generated asset. Verify the original XNU page before loading any
   runtime that relies on its integrity.
4. Keep independent watchdog and recovery checks. Staging, a dark display,
   or Linux USB enumeration alone does not establish a usable desktop.
5. Verify signed-call counters, graphical login, root write/readback, charging
   current over time, and a later clean retained-iOS boot separately.

The existing Python one-shot safety-core test remains available:

```sh
python3 code/computer-free-boot/test_one_shot_state.py
```

The public tree contains source and documentation only. It does not distribute
Apple firmware, boot images, generated kernel modules, calibration data,
credentials, or raw device logs.
