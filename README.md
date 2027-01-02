# Omarchy-A on iPad Air 1 Cellular (J72)

Experimental Orchard/Omarchy-A support for **iPad4,2 / J72AP / Apple A7**.
Current as of **2 January 2027**. The installed desktop runs from internal
storage; retained iOS 12.5.7 remains bootable as a charging fallback.

## Latest milestone: Native `XBOOTLDR` (`p2`) BLS cable-free warm `m1n1` + `CONFIG_ARM64_CSTAR` boot (`V200`, Issue #994, 2 Jan 2027)

The warm-boot path runs on **upstream merged warm `m1n1` + `CONFIG_ARM64_CSTAR`**
(`7.4.0-orchard-apple-4k`, **V200 / `0.5.247`**), booting **completely on-device
from retained iOS 12.5.7 with zero host proxy, no DFU, and zero Linux kernel or
initramfs packed inside the iOS app**:

- **Native `XBOOTLDR` (`p2`) BLS boot (`V200 / 0.5.247`):** Stages only
  **`1.86 MiB`** in `BootOmarchy.app` (`658 KiB` `.deb`, down **84.5%** from
  V197's `12.01 MiB` packed-RAM asset: warm `m1n1` + `392 KiB` clean ANS1
  firmware trailer, with zero kernel or initramfs inside iOS). After the 3 s
  optional USB debug proxy window (`WARM_AUTOBOOT=3`), `j72_cstar_autoboot()`
  reloads clean ANS1 firmware (preserving the live 208-byte `STKG` TLV), runs
  `IDENTIFY (0x0) -> POWER_DIES (0x81) -> OPEN (0x1b)` unconditionally before
  any UserArea read, reads `/boot/loader/entries/omarchy-a-j72-cstar-7.4.0.conf`
  (`orchard-entry ios default`) and loads `linux`, `initrd`, `s5l8960x-j72.dtb`,
  and `options` directly from `/dev/asp0n1p2` (`XBOOTLDR`) via `m1n1`'s native
  Rust GPT/FAT32 BLS loader (`~7.3 s`), sleeps ANS1 via `rtkit_sleep_iop_only()`
  (`OrchardLinux/m1n1#75`) while keeping the `apple,always-on` `/arm-io/ans`
  power domain active for Bridge 10, re-stages clean cold ANS1 firmware, wakes
  CPU1, brings up eDP/ADBE + charger prep, restores the XNU sleep-hook page,
  and calls `kboot_boot()` (`+7.7 s` to Linux `switch_root`). Future kernel and
  initramfs upgrades only update `/boot` — no iOS `.deb` rebuild required — and
  DFU's `7.3.0-rc1` BLS entry coexists untouched. `BootOmarchy.app` auto-retries
  `0.5 s × 20` on startup (`"Waiting for root worker…"`) right after Amethyst,
  and `boot-omarchy-worker` auto-clears stale export files for repeatable launches.
- **Native warm-boot charging (`j72_warm_charger_prep()` in V197):** Clears
  iOS-inherited `D2089` PMIC (`i2c0`, `0x3c`) reg `0x0010` bit 2 (`0x04`,
  `INPUT_SUSPEND`, leaving bit 0 standby untouched) and `CBTL1610` Tristar
  (`i2c2`, `0x1a`) `0x01`/`0x03` (`CBTL_MUX_ROUTE`) right before `kboot_boot()`.
  Linux `apple_tristar_charger` now probes straight to **`1500 mA` `[CDP]`**
  on plugged-in warm boots without physical replug (and avoids silent drain
  after unplugged warm boots).
- **Native 4K-page C\* + 2-Core Warm SMP + WatchTower stability:** Warm `m1n1`
  pins `_j72_warm_cpu1_entry` at `+0x8fc` (matching the existing wake bridge),
  parks CPU1 in an MMU-off zero-FP pen (`j72_warm_cpu1_pen()`) with `ACC_CFG`
  and `CYC_OVRD` idle controls matching CPU0, wakes CPU1 via S5L8960X PMGR
  `CPU_START`, and restores XNU sleep-hook word `0x803bab014 = 0x14000001`
  after CPU1 is awake (`CSTAR cpu1 registers match the inherited values`,
  `SMP: Total of 2 processors activated`, `CSTAR verify: 0 errors`, both
  Cyclone cores scaling `300–1392 MHz`, **`3,118,000+` C\* handshakes across
  both cores with `0` failures** after the `0x803bab014` fix).
- **Unmodified upstream `apple-adbe-h4` direct scanout:** Warm `m1n1` brings
  up the J72 eDP/ADBE display pipe (`v157` stages 1–5) on-device so unmodified
  upstream `adbe_h4.c` adopts `card1-eDP-1` (`1536x2048@60`, `XR24`) directly.
- **PowerVR G6430 GPU qualified & upstreamed (`orchard#461`):** With
  `omarchy-a-dev 0.6.4.1531` (`omarchy-a#624` `QSG_RHI_BACKEND=vulkan`,
  `GSK_RENDERER=vulkan`, Labwc Zink) + `mesa-dev 1:27.0.0.16.233818` + `1.8 G`
  `zstd` zram, J72 passed `gpu-probe`, 300-frame Wayland FIFO `vkcube` (`58.0
  fps`), all 7 `glmark2-es2-wayland` scenes, and a controlled 7-page `#461`
  A/B comparison tying software on Page 7 endurance (`122,886` GPU jobs, `0`
  faults, `0` restore/pin failures, clean runtime suspend, `60 MB` lower idle
  shell PSS, `35%` less browser CPU). Upstream PRs opened & ready for review:
  [OrchardLinux/linux#834](https://github.com/OrchardLinux/linux/pull/834)
  (enable Apple A7 `PVR_GPU_SUPPORTED` by default) and
  [OrchardLinux/orchard#1138](https://github.com/OrchardLinux/orchard/pull/1138)
  (update A7 compatibility matrix).
- **ASP warm cold-open & 3×3 `startbench` DFU vs. C\* proof:** Minimal
  `drivers/block/asp.c` warm cold-open (`0x81` + `0x1b`, gated on
  `/chosen/linux,booted-from-ios`) is upstreamed in
  [OrchardLinux/linux#852](https://github.com/OrchardLinux/linux/pull/852)
  (verified on both J72 `16H81` and J85 `16H88`). A full 3×3 alternating
  `startbench` comparison ([results/startbench-2027-01-02/](results/startbench-2027-01-02/compare-3x3.txt))
  measured **0.0024% FP overhead**, **0.000 µs task-switch FP overhead**,
  **0 FP state lost** (`1.63M+` rounds), and `1.989×` dual-core speedup vs DFU
  (`-31.1 MiB` RAM for the retained XNU/C\* monitor, `128 GiB` 38-bit VA).
- **How to replicate:** Follow the
  [C\* warm-boot replication guide](CSTAR-WARM-BOOT-REPLICATION.md) and
  [C\* source snapshots](code/computer-free-boot/cstar-warm-boot/README.md).

## Earlier December computer-free warm boot (`V162`–`V163c`, `v116` baseline)

The on-device **Boot Omarchy** app, Amethyst `tfp0` and local worker hand
off directly from retained iOS to the 4 KiB Orchard Linux
`7.3.0-rc1-orchard-apple-4k` kernel (with the 6-file Watchtower FP hook patch
and source-level warm-boot `drivers/block/asp.c` `0x81`+`0x1b` init). A
transparent signed-XNU `CPACR` module lets unmodified userspace FP/NEON
instructions run. Restoring our sleep-hook patch at `0x803bab014` eliminated
the `0xbf575401` Watchtower integrity fault, and V162's 8 KiB `no-map` reserved
dummy L3 page (`j72-ttbr1-dummy@83d1f0000`) hardened `do_ttbr1_prune_dyn`
against the intermittent `0xbf575406` (`WT_REASON_PT_INVALID`) race.

**V162 (`0.5.204`) is live-verified and repeatable:** tapping **Boot Omarchy**
after Amethyst boots unattended straight into the installed Omarchy-A Wayland
desktop (`greetd` + `labwc` + `quickshell`) with `/` mounted `rw,relatime` on
`/dev/asp0n1p3` (`mountrw_rc=0`, `rw_probe_rc=0`), **auto-enabled PowerVR A7
GPU** (`exp_hw_support=1` -> `/dev/dri/card2` & `/dev/dri/renderD128`; Vulkan
`vkCmdFillBuffer 1024/1024` verified in V161), **auto-enabled Speaker Audio**
(`apple_sio` + `snd_soc_apple_s8000_mca` + `snd_soc_cs42l81` -> `card 0: iPad
Air Speakers`; 48 kHz stereo ALSA playback verified in V161), A7 L3 memory
cache (`apple-mcc-s5l8960x`), touch, Wi-Fi, Bluetooth, USB NCM (`172.16.42.1`),
and `1,965,460` signed FP/NEON calls with `fail=0` and `wt_latched=0`.

**V163c (`0.5.207`, Dual-Core CPU1 SMP + cable-less power policy) is LIVE
VERIFIED:** restores `m1n1`'s 4-byte `smp_start_secondaries()` call (`0x28da0`:
`nop` -> `bl 0x2f91c`), routes CPU1 via the wake bridge, removes the pre-boot
external-power cable gate (retaining battery-installed, >=50% charge and
temperature checks), and replaces global `AIC_MASK_SET/CLR` snapshotting with
per-CPU `AIC_TARGET_CPU` steering in `v116_runtime_main.c` (eliminating the
SMP race that caused `apple_asp_io_stuck` in V163b). Live on the iPad:
`SMP: Total of 2 processors activated` (`2x Cyclone`, `cpu/online: 0-1`),
`apple_cyclone_pmu` enabled (8 counters), PowerVR A7 GPU (`/dev/dri/card2`,
`renderD128`), `iPad Air Speakers`, RW root, live USB SSH (`172.16.42.1`),
Wayland desktop (`graphical.target=active`), and a simultaneous 2-core FP/NEON
stress test (`taskset -c 0` + `taskset -c 1`) passing with **`3,091,722 /
3,091,722`** signed calls (`c0_ok=1,451,048`, `c1_ok=1,640,674`, `fail=0`,
`wt_latched=0`, `aic_ref=0`).

**Warm-boot desktop GPU, auto-rotation, performance tuning & wall charging (23 Dec):**
- **PowerVR A7 Zink/Vulkan GPU desktop:** supplying `libdisplay-info.so.3`
  (0.3.0 in `/usr/local/lib`, pending upstream Edge Mesa rebuild against
  `0.4.0`) passed `omarchy-a/gpu-probe` (`renderer=zink Vulkan 1.2(PowerVR
  Apple A7 (IMAGINATION_OPEN_SOURCE_MESA))`, `1536x2048`), switching both
  `labwc` (`WLR_RENDERER=gles2`) and `quickshell` (`MESA_LOADER_DRIVER_OVERRIDE=zink`,
  `GSK_RENDERER=vulkan`) from CPU `pixman`/`llvmpipe` onto `/dev/dri/renderD128`
  with zero GPU faults.
- **Warm-boot wall-charger charging:** native `apple,d2089-tristar-charger`
  negotiated `[BrickID]` at `1500 mA` (vs `500 mA` USB host `SDP`), sustained
  `+379` to `+915 mA` net charge over a 5-minute soak with screen on (`50% ->
  56%`, `+64 mAh`, `4.133 -> 4.194 V`, `29.3 -> 29.7 C`), and cleanly survived
  physical unplug and reconnect (`+664 -> +801 mA`, `56% -> 57%`). Retained iOS
  remains bootable as a safety fallback while broader charger/100% termination
  testing continues.
- **M7 accelerometer & automatic screen rotation:** `apple-oscar-accel` +
  `iio-sensor-proxy` + `arch-ipad-rotate-output` delivered live rotation
  (`left-up -> 90`); when booted still/flat, `iio-sensor-proxy`'s 0.5 s initial
  buffer read falls back to `iio-poll-accel` (`~14%` CPU) because the patched
  M7 firmware only emits packets on motion.
- **FP runtime & background CPU tuning:** benchmarking `v116_runtime_signed`
  `slice_cooldown_us` `250 -> 0` yielded a **1.94x** speedup (`4,071 ms ->
  2,103 ms` on 2-core FP+syscall+`fsync`, `11.96M+` calls, `fail=0`,
  `wt_latched=0`, persisted via `/etc/tmpfiles.d/j72-v116-tuning.conf`), and
  disabling unused `omarchy.agents` background collectors eliminated periodic
  ~240% CPU spikes.
- **`apple-vxd` hardware H.264 video decoding:** provisioning the 28,416-byte
  `REL_1667.0_4__FSA` firmware (`vxd-fsa.bin`, extracted locally from the
  device's iOS 12.5.7 kernelcache matching Orchard's J72 recipe SHA-256) and
  enabling `apple_vxd` (`/dev/video0`, `/dev/media0`) passed 90/90 frames of
  720p30 High@L4.0 H.264 decode in `846 ms` (**~106 FPS**) via GStreamer
  `v4l2slh264dec` with **100% bit-exact NV12 match** against software `ffmpeg`,
  passed `libva-v4l2-request` VA-API decode, and played live 1280x720@60fps
  H.264 + PipeWire audio on screen in `mpv` (`hwdec=vaapi-copy`, `vo=gpu`,
  `gpu-context=wayland`) with accurate colors, zero faults, and clean runtime
  PM suspend afterward.
- **Unplugged cable-less cold-boot verification:** a 100% unplugged reboot
  (`lightning_online=0`) from iOS -> Amethyst -> **Boot Omarchy** -> PIN
  unlock passed with `0` failed systemd units, `cpus_online=0-1`,
  `slice_cooldown_us=0` auto-applied (`4,012,736` calls, `fail=0`), PowerVR A7
  GPU desktop (`labwc` `gles2` + `quickshell` `zink`/`vulkan` on `renderD128`),
  `apple-vxd` active before `greetd`, `iPad Air Speakers`, M7 auto-rotation
  (`left-up -> 90`), and `omarchy.agents` disabled.

Sleep/suspend targets stay masked until a safe warm-boot resume path is proven.

Read the [architecture, Watchtower repair and evidence boundaries](COMPUTER-FREE-BOOT.md)
and [text-only source map](code/computer-free-boot/README.md). See the
[progress record](J72-PROGRESS.md) for the dated milestones.

## Other demonstrated support

| Feature | Status |
| --- | --- |
| Install and storage | Normal Orchard install to the released ~50 GB; internal ext4 root and FAT boot; retained iOS APFS remains bootable |
| Computer-assisted start | Tested USB-A cables passed 12/12 direct and powered-hub installed boots with an 11 s median |
| Installed desktop | PIN login, Labwc/Omarchy desktop, menu and Foot terminal |
| Display and input | Portrait display, brightness, touchscreen, Home button and on-screen keyboard |
| Wi-Fi | Internal BCM43241 connected; HTTPS, SSH and unplugged desktop use demonstrated |
| Battery reporting | Percentage, voltage, current, temperature and external-power indication |
| Speaker audio | Both channels heard; PipeWire output and YouTube playback through `mpv` work on the computer-assisted path |
| Guarded charging | Autonomous on-device charging, restoration and cable reconnect qualified on the powered hub via the computer-assisted path |
| A7/G3 GPU | Installed Mesa and the kernel passed probe, compute, triangle rendering, runtime suspend and normal desktop frame on the computer-assisted path |

Cameras, microphones, headphones and cellular remain unqualified.
Firefox remains impractical on the 1 GB system; 360p YouTube via `yt-dlp` and
`mpv` has worked on the computer-assisted boot path.

## How to replicate

1. **Use the exact target.** iPad Air 1 Cellular, iOS 12.5.7 / 16H81;
   DFU identity CPID `0x8960`, BDID `0x12`. J72b and other iPads are different
   devices. Native aarch64 Linux on a Pi 4 and x86-64 Omarchy on an iMac have
   both launched this device.
2. **Prepare the source.** Clone this repo and follow the
   [replication guide](QUICKSTART.md) and
   [pinned Orchard/kernel build instructions](code/current/README.md).
   Use the checkout's `bin/orchard`, matching 4 KiB kernel/modules and native
   ARM64 host tools. Keep upstream components unchanged except for the stated
   J72 hardware differences.
3. **Prove RAM boot first.** Use a known USB-A-to-Lightning data cable directly
   to the host. The Apple USB-C-to-Lightning cable failed after Pongo on this
   device even though DFU worked; do not treat DFU enumeration as a boot pass.
   Verify Linux, serial access and a normal return to iOS before adding the
   desktop, native touch and Wi-Fi. Supply your own verified private firmware
   and panel calibration.
4. **Add the current hardware pieces.** Source and instructions are included
   for [Wi-Fi startup](code/current/wifi/README.md),
   [guarded charging](code/current/charging/README.md) and
   [speaker audio](code/current/audio/README.md).
5. **Treat installation as a separate operation.** Measure your own APFS/GPT
   layout, retain iOS recovery/charging, and review the exact resize/install
   plan. Do not copy another device's partition identifiers or shrink limits.

This repo includes source snapshots, build instructions and qualification
checks. **It is not yet a turnkey installed release:** complete clean-checkout
release/deployment, private-input provisioning and the remaining reliability
checks are listed explicitly in the [replication guide](QUICKSTART.md#what-is-not-yet-a-one-command-recipe).
Apple firmware, unit calibration, credentials, raw logs and binary images are
not distributed.

Upstream projects: [Orchard](https://github.com/OrchardLinux/orchard),
[Omarchy-A](https://github.com/OrchardLinux/omarchy-a),
[Apple Linux kernel](https://github.com/OrchardLinux/linux).
