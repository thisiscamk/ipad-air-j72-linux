# Computer-free iOS-to-Omarchy warm boot on A7

Updated **1 January 2027**. This is a source and evidence record for the
owner's iPad Air 1 Cellular (iPad4,2 / J72AP / A7 S5L8960X), with retained
iOS 12.5.7 and an installed Omarchy-A root. It is an experimental,
device-specific warm boot. Public source is under
[code/computer-free-boot](code/computer-free-boot/README.md).

## Merged warm `m1n1` + `CONFIG_ARM64_CSTAR` path (V194–V196, Issue #994 — 31 Dec 2026 – 1 Jan 2027)

For full replication instructions and text-only patches, see
[CSTAR-WARM-BOOT-REPLICATION.md](CSTAR-WARM-BOOT-REPLICATION.md) and
[code/computer-free-boot/cstar-warm-boot](code/computer-free-boot/cstar-warm-boot/README.md).

- **Replaces `v116` FP trapping with upstream C\* (`7.4.0-orchard-apple-4k`):**
  Warm `m1n1` (`WARM_ENTRY=1 WARM_PLATFORM=j72 WARM_XNU_BUILD=16h81`) preserves
  XNU's live `TTBR1`/`TCR`/`SCTLR`/`VBAR`, walks the XNU page tables to build
  the keep-bitmap (`P_KBOOT_CSTAR_PLAN` / `P_KBOOT_CSTAR_K2`), initializes
  S5L8960X DVFS (`cpufreq_init`) and the J72 eDP/ADBE pipe, and boots
  unmodified upstream `7.4.0-orchard-apple-4k` + unmodified `s5l8960x-j72.dtb`
  with zero `initcall_blacklist` (`CSTAR verify: 0 errors`, `Checked W+X
  mappings: passed`, native EL0 FP/SIMD).
- **V195 (`0.5.242`) — 2-Core C\* Warm SMP — LIVE VERIFIED:**
  Pins `_j72_warm_cpu1_entry` at `m1n1` `+0x8fc` (matching the existing wake
  bridge `[bridge_result + 120]`), adds MMU-off zero-FP `j72_warm_cpu1_pen()`
  (setting CPU1 `SYS_IMP_APL_ACC_CFG` + `SYS_IMP_APL_CYC_OVRD` without touching
  `CPACR_EL1`), and updates `smp_start_cpu()` to skip locked `RVBAR` and
  publish/consume `spin_table[1]` across MMU-on CPU0 and MMU-off CPU1. Live
  evidence:
  - `m1n1`: `Starting CPU 1 (0:0:1)... Started.`, `FDT: CPU 1 MPIDR=0x1`
  - Linux: `CSTAR cpu1 registers match the inherited values`, `CPU1: Booted
    secondary processor 0x0000000001 [0x611f0011]`, `SMP: Total of 2 processors
    activated.` (`cpus/online: 0-1`, both cores scaling `300–1392 MHz`)
  - Dual-core C\* FP/SIMD: pinned CPU1 benchmark passed (`99.8 ms`), parallel
    CPU0+CPU1 FP run passed (`265.6 ms`), and a 4h48m soak passed **`500,000+`
    C\* handshakes across both cores with `0` failures**.
- **Unmodified `apple-adbe-h4` direct scanout & PowerVR G6430 GPU:**
  - `adbe_h4.c` adopts `card1-eDP-1` (`1536x2048@60`, `XR24`) directly.
  - `powervr` auto-loads without blacklist (`CORE_REVISION 0x00014600`),
    driving `labwc` + `quickshell` via Zink (`WLR_RENDERER=gles2`,
    `/dev/dri/renderD128`).
  - Upgrading `mesa 1:27.0.0.15-1` → Dec 31 `orchard-edge/mesa-dev
    1:27.0.0.16.233818.gf53b4fc9ccf-2` (`mesa#262` A7 multi-texture hang fix,
    `mesa#227` per-job BO naming, `#245`, `#247`) plus
    `powervr.a8_pm_blocks=61` (`linux#752`) resolved the A7 3D watchdog (`arm 1`)
    and post-reset MMU faults seen during Ladybird YouTube playback (`0` PowerVR
    faults with `--platform-features=gpu_painting,ycbcr_import`).
- **Storage, Wi-Fi, Charging & Watchdog:**
  - Minimal `drivers/block/asp.c` warm cold-open (`0x81` + `0x1b`, gated on
    `/chosen/apple,aop-handoff-version`) passed RO mount plus 64 KiB RW/sync/
    `drop_caches=3`/SHA-256 readback before booting `/dev/asp0n1p3` rw (`0`
    failed systemd units).
  - `j72_ans1_prep.c --pmic-prep` handles D2089 WLED enable and Wi-Fi PMU
    reset (`0x0403: 0x0b -> 0x09`); `orchard-a7-wifi.service` is unmasked and
    enabled.
  - Confirmed `1500 mA` `[CDP]` charging (`+104 mA` net positive while playing
    YouTube on 2 cores + PowerVR + Wi-Fi) and `RuntimeWatchdogSec=60s`
    (`apple-wdt` auto-rebooted cleanly back to retained iOS under heavy 1 GB
    RAM swap thrash during extended YouTube playback).
- **V196 (`0.5.243`) — Cable-Free On-Device 2-Core C\* Autoboot — LIVE VERIFIED:**
  Packs the full `12.01 MiB` asset (warm `m1n1` `WARM_AUTOBOOT=3` + unmodified
  C\* `s5l8960x-j72.dtb` + C\* `Image.gz` + warm Omarchy initramfs) inside the
  16 MiB staged handoff prefix. With **zero host proxy running**, warm `m1n1`
  offers a 3 s optional USB debug window, then executes `j72_cstar_autoboot()`
  completely on-device in **2.8 s** (C\* plan + zero-overlap checks, gzip
  unpack, CPU1 WFE spin-table wake, `kboot_prepare_dt` + `kboot_cstar_k2_finalize`,
  `cpufreq_init`, 5-stage J72 eDP/ADBE display init, XNU sleep-hook page
  `0x803bab014` restore + SHA-256 verification, and `kboot_boot` — `43.9 s`
  end-to-end into live 2-core Omarchy-A with `nproc=2`, `online=0-1`,
  `a8_pm_blocks=61`, `0` PowerVR faults, `wlan0` UP, `zstd` zram,
  `vm.min_free_kbytes=16384`, and exact unmodified `0x803bab000` SHA-256).
  `boot-omarchy-worker` auto-clears stale V196 export files before each launch
  so repeat taps work cleanly with no SSH cleanup.

## Earlier V161–V163c (`7.3.0-rc1` + `v116` runtime) proven result and evidence boundary

The **Boot Omarchy** iOS app and local privileged worker hand off from
retained iOS to the 4 KiB Orchard Linux `7.3.0-rc1-orchard-apple-4k` kernel
(Dec 22 upstream build with the 6-file Watchtower FP hook patch and
source-level warm-boot `drivers/block/asp.c` `0x81`+`0x1b` init).

- **V161 (`0.5.203`) & V162 (`0.5.204`) — live verified & repeatable:**
  Consecutive unattended launches without reinstalling booted directly into
  the installed Omarchy-A Wayland desktop (`greetd`, `labwc`, `quickshell`,
  `graphical.target=active`, `omarchy-powerd=active`, `NetworkManager=active`).
  V162 completed a 300-second passive window (`J72_BOOT_CHECK mount=rw
  calls=1965460 fail=0 light=1/500000 batt=100/Discharging powerd=active
  graph=active`) with `/` mounted `ext4 rw,relatime` on `/dev/asp0n1p3`,
  **auto-enabled PowerVR A7 GPU** (`exp_hw_support=1` -> `/dev/dri/card2` &
  `/dev/dri/renderD128`; Vulkan `vkCmdFillBuffer 1024/1024` verified in V161),
  **auto-enabled Speaker Audio** (`apple_sio`, `apple_sio_dma`,
  `snd_soc_apple_s8000_mca`, `snd_soc_cs42l81` -> `card 0: iPad Air Speakers`;
  48 kHz stereo ALSA DMA playback verified in V161), hardened dummy-L3 TTBR1
  pruning (`j72-ttbr1-dummy@83d1f0000`, `l3_outside=0`, `inv_desc=0`), A7 L3
  memory cache (`apple-mcc-s5l8960x`), touch, Wi-Fi, Bluetooth, and live USB
  SSH at `172.16.42.1`.
- **V163c (`0.5.207`) — Dual-Core CPU1 SMP + cable-less power policy — LIVE
  VERIFIED:** Restores `m1n1`'s 4-byte `smp_start_secondaries()` call
  (`0x28da0`: `nop` -> `bl 0x2f91c`), routes CPU1 (`Aff0 == 1`) through the
  wake bridge to `image_pa + 0x8fc`, updates `boot_identity_v43.c` to the V163
  loader digest (`7ecca3c8...`), removes the `external_connected == 1`
  pre-boot gate in `power_policy_v163b.c` (keeping battery-installed, >=50%
  charge, and temperature safety checks), and upgrades `v116_runtime_main.c`
  to per-CPU contexts with per-CPU `AIC_TARGET_CPU` (`0x3000 + irq * 4`)
  steering. Switching from global `AIC_MASK_SET/CLR` snapshotting to per-CPU
  `AIC_TARGET_CPU` eliminated the SMP race with AIC auto-mask/EOI that caused
  `apple_asp_io_stuck` in V163b. Live verification over USB SSH (`172.16.42.1`)
  confirmed `SMP: Total of 2 processors activated` (`2x Cyclone`,
  `cpu/online: 0-1`), `apple_cyclone_pmu` (8 counters), RW ext4 root,
  PowerVR GPU (`/dev/dri/card2`, `renderD128`), Speaker Audio (`card 0`),
  `graphical.target=active`, `omarchy-powerd=active`, `NetworkManager=active`,
  and a simultaneous 2-core FP/NEON stress test (`taskset -c 0` + `taskset -c 1`)
  returning matching results on both cores with **`3,091,722 / 3,091,722`**
  signed calls (`c0_ok=1,451,048`, `c1_ok=1,640,674`, `fail=0`,
  `wt_latched=0`, `kpp_hits=0`, `aic_ref=0`).
- **Warm-boot PowerVR A7 GPU desktop, M7 auto-rotation, FP tuning & wall
  charging — LIVE VERIFIED on V163c:**
  - **PowerVR A7 Zink/Vulkan GPU desktop:** installing upstream
    `libdisplay-info 0.3.0` (`libdisplay-info.so.3`) in `/usr/local/lib`
    resolved the Edge Mesa SONAME mismatch without touching `pacman`-owned
    files. `omarchy-a/gpu-probe` passed (`GPU-PROBE PASS renderer=zink Vulkan
    1.2(PowerVR Apple A7 (IMAGINATION_OPEN_SOURCE_MESA)) egl=device
    size=1536x2048 render=/dev/dri/renderD128 display=/dev/dri/card1`) and both
    `labwc` (`WLR_RENDERER=gles2`) and `quickshell`
    (`MESA_LOADER_DRIVER_OVERRIDE=zink`, `GSK_RENDERER=vulkan`,
    `QSG_NO_DEPTH_BUFFER=1`, `QSG_NO_STENCIL_BUFFER=1`) ran hardware-accelerated
    on `/dev/dri/renderD128` with zero GPU faults.
  - **Warm-boot wall-charger charging:** native `apple,d2089-tristar-charger`
    automatically negotiated `[BrickID]` at `1500 mA` (vs `500 mA` on a host
    USB `SDP` port), sustained `+379` to `+915 mA` net battery charge (median
    `~+789 mA` with screen on) across a 5-minute soak (`50% -> 56%`,
    `530 -> 594 mAh`, `4.133 -> 4.194 V`, `29.3 -> 29.7 C`), and recovered
    cleanly across physical unplug and reconnect (`+664 -> +801 mA`, `56% ->
    57%`, `4.183 V`, `29.4 C`) with zero kernel/PMIC faults.
  - **M7 accelerometer & automatic screen rotation:** `apple-oscar-accel` +
    `iio-sensor-proxy` + `arch-ipad-rotate-output` delivered live screen
    rotation (`left-up -> 90`). When booted still/flat, `iio-sensor-proxy`'s
    0.5 s initial buffer probe times out (since patched M7 firmware only sends
    packets on motion) and falls back to `iio-poll-accel` (`~14%` CPU).
  - **FP cooldown & background tuning:** lowering `v116_runtime_signed`
    `slice_cooldown_us` from `250` to `0` improved a 2-core FP+syscall+`fsync`
    benchmark by **1.94x** (`4,071 ms -> 2,103 ms`) with `11,958,596+` total
    calls (`fail=0`, `wt_latched=0`, `kpp_hits=0`), persisted via
    `/etc/tmpfiles.d/j72-v116-tuning.conf`, alongside disabling unused
    `omarchy.agents` background collectors in `shell.json`.
  - **`apple-vxd` hardware H.264 decoding:** extracting `apple/vxd-fsa.bin`
    (`28,416` bytes, `REL_1667.0_4__FSA`, SHA-256 matching Orchard's J72
    firmware recipe) locally from the iOS 12.5.7 kernelcache (`AppleVXD393`)
    and loading `apple_vxd` bound `207f00000.video-codec` (`S264 -> NV12`).
    Live verification passed 90/90 frames of 720p30 High@L4.0 H.264 decode in
    `846 ms` (~106 FPS) via GStreamer `v4l2slh264dec` with **bit-exact NV12
    match** (`124,416,000` bytes) against software `ffmpeg`, passed
    `libva-v4l2-request` VA-API decode, and played live 1280x720@60fps H.264 +
    PipeWire 48 kHz audio on screen in `mpv` (`hwdec=vaapi-copy`, `vo=gpu`,
    `gpu-context=wayland`) with accurate colors, zero VXD/GPU faults, and
    clean return to `runtime_status=suspended`. Persisted across V163c warm
    boots via `j72-vxd-enable.service` (`Before=greetd.service`) so
    `arch-ipad-login-session` automatically exports `GST_PLUGIN_FEATURE_RANK`
    and `LIBVA_DRIVER_NAME=v4l2_request`.
  - **Unplugged cable-less cold-boot verification:** a completely unplugged
    reboot (`lightning_online=0`) from iOS -> Amethyst -> **Boot Omarchy** ->
    PIN unlock booted cleanly into the installed desktop with `0` failed
    systemd units, `cpus_online=0-1`, `slice_cooldown_us=0` auto-applied
    (`4,012,736` calls, `fail=0`), PowerVR A7 GPU desktop (`labwc` `gles2` +
    `quickshell` `zink`/`vulkan` on `/dev/dri/renderD128`), `apple-vxd` bound
    before `greetd`, `iPad Air Speakers`, M7 auto-rotation (`left-up -> 90`),
    and `omarchy.agents` disabled.

Retained iOS remains kept as a recovery and fallback partition while broader
charger/100% termination checks and sleep/suspend resume work continue.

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

## No-FP unattended /init, hardened TTBR1 pruning, and installed root

The freestanding `/init` is built with `-mgeneral-regs-only` and audited for
no accidental FP/NEON opcodes before its explicit test instruction. It does
not wait for a host serial command. After USB gadget and watchdog handoff, it
brings up the display, discovers the live slide, audits and prunes retained
XNU TTBR1 L2 entries onto an 8 KiB `no-map` reserved dummy L3 page
(`j72-ttbr1-dummy@83d1f0000`, preventing intermittent `0xbf575406`
`WT_REASON_PT_INVALID` faults), restores and hashes the sleep-hook page,
loads/configures the signed FP runtime, reloads ANS1 firmware, loads the
patched `asp.ko` (`0x81` power-dies + `0x1b` open before `0x19` write-unlock),
and mounts `/dev/asp0n1p3` directly read-write. The RW probe verifies write,
`fsync`, and readback before `switch_root`. Optional `ttyGS0` is opened
nonblocking; failure falls back to the diagnostic shell.

V162 unblacklists PowerVR (`options powervr exp_hw_support=1` in
`/etc/modprobe.d/j72-powervr.conf`) and Speaker Audio (`apple_sio`,
`apple_sio_dma`, `snd_soc_apple_s8000_mca`, `snd_soc_cs42l81`) automatically
at boot, unmasks `omarchy-powerd.service`, and uses the in-kernel
`apple,d2089-tristar-charger` and `apple,j72-bq27545` drivers. `apple-vxd`
remains blacklisted pending firmware extraction, and sleep/suspend targets
remain masked. Sustained wall-charger charging on warm boot remains to be
qualified separately.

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
