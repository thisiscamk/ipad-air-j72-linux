# Remaining work

Updated 23 December 2026. [Current support and evidence](J72-PROGRESS.md).

1. **Edge Mesa `libdisplay-info` alignment:** Rebuild or update Mesa on the
   installed Edge root so `libvulkan_powervr_mesa.so` matches the installed
   `libdisplay-info.so.4` (`0.4.0-1`) without manual library workarounds.
2. **`apple-vxd` H.264 decoder:** Provision `/lib/firmware/apple/vxd-fsa.bin`
   (and `vxd-deva.bin`) locally and unblacklist `apple_vxd` in warm-boot
   `/init` for hardware-accelerated video decoding.
3. **Warm-boot wall-charger charging:** Measure sustained wall-charger input,
   battery current and temperature, disconnect/restoration, and reconnect
   while Omarchy-A is running from the iOS warm-boot path. Keep retained iOS
   bootable as the required charging fallback until this passes.
4. **Long-soak dual-core & cable-less testing:** Run extended unplugged
   dual-core desktop sessions on V163c (`0.5.207`) and investigate occasional
   post-boot `dwc2` USB NCM timeouts.
5. **Sleep/suspend & rotation:** Complete motion-report delivery and automatic
   rotation; keep sleep/suspend targets masked until a safe resume path is
   proven.
6. **Reproducible release:** Turn the device-specific source snapshots into a
   reviewed clean-checkout build and provisioning recipe with exact hashes,
   rollback, and retained-iOS verification.
7. **Other hardware & upstream review:** Qualify headphones, microphones,
   cameras (capture pipeline) and cellular separately; discuss exact J72-only
   diffs with the owner before any Orchard or Omarchy-A PR or branch action.
