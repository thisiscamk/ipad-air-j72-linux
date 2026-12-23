# Remaining work

Updated 23 December 2026. [Current support and evidence](J72-PROGRESS.md).

1. **Long-duration unplugged soak & minor boot polish:** Unplugged cold boot on
   V163c (`0.5.207`) passed with all persisted subsystems active (`0` failed
   units); run longer multi-hour unplugged sessions, reduce `iio-sensor-proxy`
   still-boot polling fallback (`~14%` CPU when booted flat/still), and
   investigate occasional post-boot `dwc2` USB NCM timeouts and transient iOS
   `stage_payload` allocation refusals.
2. **Broader warm-boot charging checks:** Native `apple,d2089-tristar-charger`
   passed a 5-minute `[BrickID]` `1500 mA` soak (`+379..+915 mA`, `50% -> 56%`,
   `29.3-29.7 C`), unplug/reconnect (`+664..+801 mA`), and charged cleanly up
   to `98%` (`4.297 V`, `30.2 C`). Verify full 100% charge termination and
   additional chargers before relaxing retained iOS as a charging fallback.
3. **Sleep/suspend & resume:** Keep sleep/suspend targets masked until a safe
   warm-boot resume path (preserving Watchtower, `v116` FP mediation, M7, and
   A7 power domains) is proven.
4. **Upstream Edge Mesa `libdisplay-info` alignment & `V163d` defaults:**
   Remove the temporary `/usr/local/lib/libdisplay-info.so.3` (0.3.0) shim once
   upstream Edge `orchard/mesa` is rebuilt against `libdisplay-info.so.4`
   (`0.4.0-1`); bake `slice_cooldown_us=0` into `v116_runtime_main.c` and drop
   the `apple_vxd` blacklist from `/init` in the next boot-asset build.
5. **Reproducible release:** Turn the device-specific source snapshots into a
   reviewed clean-checkout build and provisioning recipe with exact hashes,
   rollback, and retained-iOS verification.
6. **Other hardware & upstream review:** Qualify headphones, microphones,
   Bluetooth audio/HID, cameras (capture pipeline) and cellular separately;
   discuss exact J72-only diffs with the owner before any Orchard or Omarchy-A
   PR or branch action.
