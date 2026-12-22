# Remaining work

Updated 22 December 2026. [Current support and evidence](J72-PROGRESS.md).

1. **Consecutive computer-free launches:** The V159 worker and journal allow
   another attempt, and C-unit tests pass. Qualify a second consecutive
   hardware launch without reinstalling, with exact artifact checks,
   retained-iOS recovery and installed-root desktop verification.
2. **Warm-boot charging:** Measure sustained wall-charger input, battery
   current and temperature, disconnect/restoration, and reconnect while
   Omarchy-A is running from the iOS warm-boot path. Keep retained iOS
   bootable as the required charging fallback until this passes.
3. **Warm-boot peripheral qualification:** Audio MCA, Rogue GPU, VXD and
   SIO remain blacklisted in the warm-boot configuration. Qualify each
   independently before enabling it. Keep sleep/suspend masked until a
   complete safe resume path is shown.
4. **Rotation and applications:** Complete motion-report delivery and
   automatic rotation. Improve browsing and video within the 1 GB memory
   limit; the existing low-memory video path remains available.
5. **Reproducible release:** Turn the device-specific source snapshots
   into a reviewed clean-checkout build and provisioning recipe. Verify
   artifact ownership, exact hashes, installation rollback and a later
   retained-iOS boot. A working installation on this iPad is not a
   generic partition-resize recipe.
6. **Other hardware:** Headphones, microphones, Bluetooth, cameras and
   cellular need separate qualification on the relevant boot path.
7. **Upstream review:** Discuss exact J72-only diffs with the owner before
   any Orchard or Omarchy-A PR or upstream branch action.

The existing computer-assisted install, desktop, GPU, audio, Wi-Fi and guarded
powered-hub charging evidence still applies to that boot path. It does not
automatically qualify those devices in warm-boot Linux.
