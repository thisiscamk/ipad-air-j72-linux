# How we reached the installed J72 desktop

Current summary: 8 December 2026. For commands and prerequisites use
[the replication guide](QUICKSTART.md); for claims use [current status](J72-PROGRESS.md).
This summary replaces the original RAM-only narrative; its full text remains
in [history](history/pre-cleanup-2026-11-07/PROCESS.md).

1. **Identify and boot a control.** Confirm J72/A7, 4 KiB pages and exact DFU
   identity. Establish one serialised, bounded checkra1n/Pongo RAM console boot
   with native ARM64 host tools. Verify Linux itself, not just loader output.
2. **Fix SPI before interpreting controller codes.** Touch replies initially
   looked like controller rejection. The A7 explicit PIO transfer ordering was
   wrong. Correct transport sequencing let the unchanged firmware upload.
3. **Supply the right N1 startup and unit calibration.** Firmware upload ACK is
   not a working touchscreen. Validate device info, checksums, coordinates,
   contact/release states and real finger captures before claiming input.
4. **Use standard desktop pieces.** Move from diagnostic framebuffer/RAM
   experiments to the native Orchard kernel, Omarchy-A desktop, Foot and on-screen
   keyboard. Check portrait coordinates, Home and repeated keyboard reopening.
5. **Identify the actual Wi-Fi ROM.** J72 uses a USB/HSIC BCM43241 rev-6 radio.
   Retain measured reset/clock/PHY ownership and use matching private firmware.
   Let unchanged NetworkManager handle the resulting interface.
6. **Separate power presence from charging.** The inherited input limit was too
   small. Bounded 425/850/1,050 mA experiments showed progressively improved pack
   current, followed by positive net-charge endurance on one qualified powered
   hub. A host-supervisor read failure led to the on-device autonomous controller,
   which passed restoration, reconnect and a ten-minute positive-current run.
7. **Qualify storage before resizing/installing.** Prove recovery access, disk
   inventory, reads and native writes/flushes. Investigate the snapshot/shrink
   limit on the actual device. The owner approved snapshot retirement and shrink;
   approximately 50 GB was freed while iOS remained bootable.
8. **Use the normal installed-system flow.** A clean Orchard 0.3.8/Omarchy-A 0.3.6
   build completed the normal installation with no earlier local J72 storage patch.
   Current Orchard then launched the installed entry 12/12 times with tested
   USB-A cables, direct and through the powered hub. iOS remained bootable.
9. **Bring up audio by layers.** Confirm CS42L81 identity, A7 SmartIO protocol,
   DMA and MCA-v1 clocks/frames, then muted PCM, quiet channel tones and normal
   PipeWire discovery/playback. Fresh-boot application audio and 360p YouTube
   playback through `yt-dlp` and `mpv` passed.
10. **Qualify the G3 without guessing board data.** Read the live J72 boot data,
   retain framework-owned clock/power sequencing, then test the existing A7/G3
   Mesa path. It retired 1,043 jobs with zero faults in RAM. After a rollback-safe
   package update, the installed root independently passed probe, compute,
   checked-triangle rendering and a normal Labwc/Quickshell desktop frame.
11. **Keep startup independence separate.** The guarded Boot Omarchy client and
   local worker now stage and verify the exact payload without a computer,
   enforce one-shot use, and recover automatically to retained iOS. Clean
   disconnected attempts have narrowed the remaining failure, but Linux has
   not yet appeared. The minimal link-register-only successor was consumed
   once: durable state reached payload entry, the clean observer found no
   Linux, and retained iOS recovered automatically. That attempt is retired;
   bounded offline diagnosis selected the first payload allocation as the next
   checkpoint. Its one attended successor proved that allocation and all staged
   regions completed before sleep; Linux remained absent and retained iOS
   recovered. The attempt is retired, and the next bounded investigation is
   post-sleep transfer/return evidence. No production launcher is armed.

## Lessons that save the most time

- A same-model name or register layout from another SoC is not proof of compatibility.
- Batch read-only diagnosis and reversible driver tests into one RAM session;
  request a new DFU only for a concrete new boot artifact or necessary recovery.
- Use standard producers and components. Keep justified J72 hardware differences
  separate from generic desktop experiments and from the private firmware inputs.
- Record fresh boot, exact source/build and actual read/write/cleanup results.
  Host tests do not establish physical-device behaviour.
- Keep iOS bootable for charging. A cached battery percentage or “connected” icon
  is insufficient to leave a long test unattended.

[Detailed historical notes](history/README.md) retain failed approaches and
measurements. They explain why choices were made; they are not today's runbook.
