# Remaining work

Updated 23 December 2026. [Current support and evidence](J72-PROGRESS.md).

1. **`apple-vxd` H.264 decoder:** Provision `/lib/firmware/apple/vxd-fsa.bin`
   (and `vxd-deva.bin`) locally and unblacklist `apple_vxd` in warm-boot
   `/init` for hardware-accelerated video decoding.
2. **Cold-boot cable-less verification & long soak:** Run an unplugged cold
   warm-boot on V163c (`0.5.207`) to verify automatic startup of all persisted
   tunings (`slice_cooldown_us=0`, PowerVR Zink GPU cache, disabled
   `omarchy.agents`, and the `iio-sensor-proxy` M7 buffer-prime drop-in), and
   investigate occasional post-boot `dwc2` USB NCM timeouts and transient iOS
   `stage_payload` allocation refusals.
3. **Broader warm-boot charging checks:** Native `apple,d2089-tristar-charger`
   passed a 5-minute `[BrickID]` `1500 mA` soak (`+379..+915 mA`, `50% -> 56%`,
   `29.3-29.7 C`) and unplug/reconnect (`+664..+801 mA`, `56% -> 57%`). Verify
   100% charge termination and additional chargers before relaxing retained iOS
   as a charging fallback.
4. **Sleep/suspend & resume:** Keep sleep/suspend targets masked until a safe
   warm-boot resume path (preserving Watchtower, `v116` FP mediation, M7, and
   A7 power domains) is proven.
5. **Upstream Edge Mesa `libdisplay-info` alignment & `V163d` defaults:**
   Remove the temporary `/usr/local/lib/libdisplay-info.so.3` (0.3.0) shim once
   upstream Edge `orchard/mesa` is rebuilt against `libdisplay-info.so.4`
   (`0.4.0-1`), and bake `slice_cooldown_us=0` into `v116_runtime_main.c` in
   the next boot-asset build.
6. **Reproducible release:** Turn the device-specific source snapshots into a
   reviewed clean-checkout build and provisioning recipe with exact hashes,
   rollback, and retained-iOS verification.
7. **Other hardware & upstream review:** Qualify headphones, microphones,
   Bluetooth audio/HID, cameras (capture pipeline) and cellular separately;
   discuss exact J72-only diffs with the owner before any Orchard or Omarchy-A
   PR or branch action.
