# Omarchy-A on iPad Air 1 Cellular (J72)

Experimental Orchard/Omarchy-A support for **iPad4,2 / J72AP / Apple A7**.
Current as of **8 December 2026**. The desktop runs from internal storage;
iOS is retained as a bootable charging fallback.

## What works now

| Feature | Status |
| --- | --- |
| Install and storage | Normal Orchard install to the released ~50 GB; internal ext4 root and FAT boot; retained iOS APFS remains unmounted and bootable |
| Computer-assisted start | The installed entry launches through Orchard; tested USB-A cables passed 12/12 direct and powered-hub boots with an 11 s median |
| Installed desktop | PIN login, Labwc/Omarchy desktop, menu and Foot terminal |
| Display and input | Portrait display, brightness, touchscreen, Home button and on-screen keyboard |
| Wi-Fi | Internal BCM43241 connected; HTTPS, SSH and unplugged desktop use demonstrated |
| Battery reporting | Percentage, voltage, current, temperature and external-power indication |
| Speaker audio | Both channels heard; PipeWire output and YouTube playback through `mpv` work |
| Guarded charging | Autonomous on-device charging, restoration and cable reconnect qualified on the powered hub |
| A7/G3 GPU | Installed Mesa and the current kernel passed probe, compute, checked-triangle rendering, clean runtime suspend and a normal Labwc/Quickshell desktop frame |

**Important limits:** startup still needs a connected computer and a supported
USB-A-to-Lightning cable. A qualification-only **Boot Omarchy** iOS launcher
has now driven multiple one-shot, fully disconnected handoff experiments from
the installed root. The launcher preparation, local payload staging, bounded
watchdogs and automatic return to retained iOS work, but none of those attempts
has reached Linux. The isolated link-register-only successor was used once in
a clean disconnected test: its payload entry was recorded, Linux did not
appear, and retained iOS recovered automatically. That exact attempt is retired
and will not be repeated unchanged. A bounded successor adds only before/after
evidence around the first payload allocation while preserving the same boot
path. Its one attended attempt proved that allocation completed and that every
staged bootloader region was retained and verified before the sleep handoff.
Linux still did not appear, and retained iOS recovered automatically. That
successor is retired; the next investigation is bounded to post-sleep
transfer/return evidence. There is no production launcher or public installation
package yet. The GPU package is installed and verified through
the supported computer-assisted start path; this does not make computer-free
startup complete. Rotation,
sleep/resume, Bluetooth, cameras, microphones,
headphones and cellular are not claimed. Firefox remains impractical on the
1 GB system, but 360p YouTube video with speaker audio works through `yt-dlp`
and `mpv`. iOS remains retained as the charging and recovery fallback.

[Detailed current support and measurements](J72-PROGRESS.md).

[Computer-free boot experiment and safe replication outline](COMPUTER-FREE-BOOT.md).

[USB cable and powered-hub boot qualification (4 December 2026)](CABLE-BOOT-TEST-20261204.md).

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
