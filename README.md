# Omarchy-A on iPad Air 1 Cellular (J72)

Experimental Orchard/Omarchy-A support for **iPad4,2 / J72AP / Apple A7**.
Current as of **23 December 2026**. The installed desktop runs from internal
storage; retained iOS 12.5.7 remains bootable as a charging fallback.

## December computer-free warm boot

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
