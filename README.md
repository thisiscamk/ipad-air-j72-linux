# Omarchy-A on iPad Air 1 Cellular (J72)

Experimental Orchard/Omarchy-A support for **iPad4,2 / J72AP / Apple A7**.
Current as of **22 December 2026**. The installed desktop runs from internal
storage; retained iOS 12.5.7 remains bootable as a charging fallback.

## December computer-free warm boot

The on-device **Boot Omarchy** app, Amethyst `tfp0` and local worker now hand
off directly from retained iOS to the existing 4 KiB Orchard Linux
`7.3.0-rc1-orchard-apple-4k` kernel, without a computer or kernel/DTB rebuild.
A transparent signed-XNU `CPACR` module lets unmodified userspace FP/NEON
instructions run. The recurring Watchtower integrity fault was traced to our
unrestored sleep-hook patch at `0x803bab014`; restoring the three original
words and verifying the full 4 KiB page SHA-256 removed it in the V157 run.

V157 completed a 300-second observation with `2,974,408 / 2,974,408` signed
calls, `fail=0`, `kpp_hits=0` and `wt_latched=0`. The captured frame shows
the Quickshell lock screen; the owner subsequently unlocked and used the live
desktop. V159 (`0.5.201`) launched unattended with zero host serial commands,
mounted the installed ext4 root read-write and passed an `fsync`/readback
probe (`mountrw_rc=0`, `rw_probe_rc=0`). It reached installed-root systemd and
live USB networking/SSH; the owner later observed a bright Omarchy-A desktop.

The V159 source removes the one-shot worker build flag, resets the attempt
journal with `O_TRUNC`, and raises the iBEC scatter quarantine cap from 32 to
128. Those changes are C-unit-tested, but a second consecutive live launch
without reinstalling has **not** yet been exercised. Sustained wall-charger
charging in warm-boot Omarchy-A is also **not** qualified. Retained iOS remains
the charging fallback. Audio MCA, Rogue GPU, VXD and SIO are blacklisted in
warm boot; sleep/suspend targets stay masked. This does not alter their
separate computer-assisted qualification.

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

Rotation, cameras, microphones, headphones and cellular remain unqualified.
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
