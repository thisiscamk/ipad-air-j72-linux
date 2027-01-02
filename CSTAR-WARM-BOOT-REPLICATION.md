# Replicating the J72 Warm `m1n1` + `CONFIG_ARM64_CSTAR` Boot (Issue #994)

Updated **2 January 2027**. This guide documents how to replicate the
live-verified **merged warm `m1n1` + C\* (`7.4.0-orchard-apple-4k`, 2-core
SMP, unmodified `apple-adbe-h4` direct scanout, PowerVR G6430 GPU)** boot on
an **iPad Air 1 Cellular (`iPad4,2` / `J72AP` / Apple A7 `S5L8960X`, iOS
12.5.7 / `16H81`)** without entering DFU.

> **Important scope & safety boundary:**
> - **Not a turnkey one-click release.** You must supply your own locally
>   extracted Apple firmware (clean ANS1 firmware, Wi-Fi BCM43241 rev 6,
>   SmartIO audio, VXD `vxd-fsa.bin`), your own panel calibration, and your
>   own measured XNU segment header for your exact iOS build (`16H81`).
> - **Keep retained iOS bootable** as your recovery and charging fallback.
>   Do not erase the iOS APFS partition.
> - **Current handoff mode (`V200 / 0.5.247`):** **100% on-device cable-free
>   native `XBOOTLDR` (`p2`) BLS autoboot** — the iOS `Boot Omarchy` app (with
>   automatic `0.5 s × 20` startup retry while `boot-omarchy-worker` initializes
>   after Amethyst) stages only **`1.86 MiB`** (warm `m1n1` + `392 KiB` clean
>   ANS1 firmware trailer — **zero Linux kernel and zero initramfs in iOS**,
>   `658 KiB` `.deb`, down 84.5% from V197). Warm `m1n1` (`WARM_AUTOBOOT=3`)
>   offers a 3-second optional USB debug proxy window (`1209:316d`), then
>   `j72_cstar_autoboot()` boots ANS1 cleanly (`0x0 -> 0x81 -> 0x1b`), picks the
>   `orchard-entry ios default` BLS entry from `/dev/asp0n1p2` (`XBOOTLDR`),
>   loads `linux` + `initrd` + `s5l8960x-j72.dtb` + `options` directly into
>   C\*-planned DRAM (`~7.3 s`), parks ANS1 via `rtkit_sleep_iop_only()` (keeping
>   `apple,always-on` `/arm-io/ans` powered on) and re-stages clean cold ANS1
>   firmware, wakes CPU1, initializes display + `cpufreq` + charger prep
>   (`j72_warm_charger_prep()`), restores XNU sleep-hook page `0x803bab014`, and
>   boots 2-core Omarchy-A completely on-device (`+7.7 s` to Linux `switch_root`,
>   probing straight to `1500 mA` `[CDP]` when plugged in). Packed-RAM assets
>   (V196/V197) remain supported automatically as a fallback if no `j72_ans1_fw`
>   trailer is present.

## Architecture

```text
retained iOS 12.5.7 (16H81) + Amethyst tfp0
  -> Boot Omarchy UIKit app ("Let's goooooo!", auto-boot on open)
  -> local root worker (exact device/asset verification, attempt lock)
  -> handoff plug-in (stages 1.86 MiB asset: warm m1n1 + 392 KiB clean ANS1 fw trailer, installs wake bridge)
  -> iOS sleep/wake -> WatchTower/BootROM -> wake bridge
       CPU0 -> image_pa + 0x800 (warm m1n1, preserves XNU TTBR1/TCR/SCTLR/VBAR)
       CPU1 -> image_pa + 0x8fc (_j72_warm_cpu1_entry -> MMU-off j72_warm_cpu1_pen)
  -> warm m1n1 (WARM_AUTOBOOT=3: optional 3 s USB proxy window, then on-device j72_cstar_autoboot()):
       1. locate_staged_ans1_fw() + j72_ans1_prep_from_buf(): restores Bridge 10 + reloads clean ANS1 keeping STKG TLV
       2. main_storage_init(): ANS1 RTKit boot + IDENTIFY (0x0) -> POWER_DIES (0x81) -> OPEN (0x1b) before LBA0 read
       3. rust_boot_entry_pick/probe(): picks `orchard-entry ios default` BLS entry from XBOOTLDR (p2)
       4. cstar_plan_only(): walks live XNU TTBR1 + anchors -> keep bitmap + zero-overlap placement
       5. rust_boot_entry_load_into(): loads linux + initrd + s5l8960x-j72.dtb + options directly into planned DRAM
       6. main_storage_shutdown(): rtkit_sleep_iop_only() (~7 ms, zero NAND writes, keeps `ans` powered on) + re-stage clean ANS1 fw
       7. Unpacks Image.gz, sets /chosen + initrd, arms 60 s WD0
       8. smp_set_wfe_mode(true) + smp_start_secondaries() -> PMGR CPU_START wakes CPU1 into spin_table[1]
       9. kboot_prepare_dt() + kboot_cstar_k2_finalize() -> reserves m1n1, CPU1 stacks, keep bitmap, C* FDT props
      10. cpufreq_init() + on-device J72 eDP/ADBE bring-up (Stages 1-5) + j72_warm_charger_prep()
      11. Restores XNU sleep-hook page 0x803bab014 = 0x14000001 + dc_civac/ic_ivau + SHA-256 verify
      12. kboot_boot() -> unmodified 7.4.0-orchard-apple-4k + unmodified s5l8960x-j72.dtb
  -> C* Linux (4K pages, native EL0 FP/SIMD, zero v116 runtime, 2x Cyclone SMP):
       - Unmodified apple-adbe-h4 adopts eDP direct scanout (1536x2048@60 XR24)
       - Warm initramfs: j72-ans1-prep --pmic-prep (WLED + Wi-Fi PMU reset),
         j72-ans1-prep /ans1_clean.bin (Bridge 10 + clean ANS1 keeping live STKG TLV),
         patched asp.ko (warm cold-open 0x81 + 0x1b), mount /dev/asp0n1p3 rw, switch_root
  -> Installed Omarchy-A (systemd, labwc + quickshell on PowerVR G6430 Zink, Wi-Fi, 1500mA CDP charging)
```

## Prerequisites

1. **Exact target hardware & OS:**
   - iPad Air 1 **Cellular**: `iPad4,2`, `J72AP`, CPID `0x8960`, BDID `0x12`,
     running **iOS 12.5.7 (`16H81`)** with Amethyst (`tfp0`) and root SSH
     available on your LAN.
   - An existing Omarchy-A ext4 root partition installed on internal storage
     (e.g. `/dev/asp0n1p3`) alongside retained iOS APFS (`p1`/`p2`). See
     [QUICKSTART.md](QUICKSTART.md) for the DFU-assisted install prerequisites.
2. **Host machine & cable:**
   - Tested on Raspberry Pi 4 (Debian 13 `aarch64`, native ARM64 tools) with
     a proven USB-A-to-Lightning data cable (Apple USB-C-to-Lightning cables
     failed during earlier Pongo/USB handoffs).
   - Cross/native toolchain: `aarch64-linux-gnu-gcc` (or `clang-19` / `lld-19`),
     Python 3.11+, `cpio`, `gzip`, and `pyserial`.
3. **Locally extracted private inputs (never committed or shared):**
   - Clean cold-boot **ANS1 firmware** (`0x621c4` bytes, extracted from your
     own device/IPSW cold-boot state) for `/ans1_clean.bin` inside the warm
     initramfs.
   - Locally measured **XNU 16H81 segment anchors header** (`CSTAR_J72_SEGMENTS_HEADER`)
     for `cstar_loader.c` so `m1n1` can locate the live KASLR slide and build
     the XNU keep-bitmap.
   - Existing installed device firmware in `/lib/firmware/apple/` on your
     Omarchy-A rootfs (touch `j72-fwstart.z2fw`, Wi-Fi BCM43241 rev 6,
     PowerVR `gfx-s5l8960x*.bin`, SmartIO audio, VXD `vxd-fsa.bin`).

## Step 1: Build warm `m1n1` with J72 CPU1 warm SMP & cable-free autoboot

Start from the Orchard Issue #994 warm `m1n1` branch (`WARM_ENTRY=1` with
`cstar_loader.c`, `cstar_plan.c`, and J72 `warm_quiesce.c` / `bootargs_j72.c`),
apply [m1n1-j72-warm-smp.patch](code/computer-free-boot/cstar-warm-boot/m1n1-j72-warm-smp.patch),
[m1n1-j72-cstar-autoboot.patch](code/computer-free-boot/cstar-warm-boot/m1n1-j72-cstar-autoboot.patch),
and [m1n1-j72-ans1-bls.patch](code/computer-free-boot/cstar-warm-boot/m1n1-j72-ans1-bls.patch)
(which combines `OrchardLinux/m1n1#75` with A7 warm ANS1 cache maintenance,
unconditional `0x0 -> 0x81 -> 0x1b` cold-open before UserArea reads, and
keeping the `apple,always-on` `/arm-io/ans` power domain active across
`rtkit_sleep_iop_only()`), and copy [j72_cstar_autoboot.c](code/computer-free-boot/cstar-warm-boot/j72_cstar_autoboot.c)
and [j72_cstar_autoboot.h](code/computer-free-boot/cstar-warm-boot/j72_cstar_autoboot.h)
into `src/`. Neither file contains any hardcoded partition UUID or iOS-build
physical address: `options` are read dynamically from the BLS entry on
`XBOOTLDR` (`p2`) (or `root=...` from staged `chosen.bootargs=` in fallback
mode), and post-SMP sleep-hook restore sites are supplied via a local private
`CSTAR_J72_HOOK_RESTORE_HEADER` (fail-closed if
`J72_ENTRY_FLAG_HOOK_RESTORE_NEEDED` is set without sites):

```sh
git apply code/computer-free-boot/cstar-warm-boot/m1n1-j72-warm-smp.patch
git apply code/computer-free-boot/cstar-warm-boot/m1n1-j72-cstar-autoboot.patch
git apply code/computer-free-boot/cstar-warm-boot/m1n1-j72-ans1-bls.patch
cp code/computer-free-boot/cstar-warm-boot/j72_cstar_autoboot.[ch] src/

make \
  BUILDSTD=1 WARM_ENTRY=1 WARM_PLATFORM=j72 WARM_XNU_BUILD=16h81 \
  WARM_J72_PROBE=1 CHAINLOADING=1 WARM_AUTOBOOT=3 \
  CSTAR_J72_SEGMENTS_HEADER=/path/to/your/j72-xnu-16h81-segments.h \
  CSTAR_J72_HOOK_RESTORE_HEADER=/path/to/your/j72-16h81-hook-restore.h \
  -j4 build/m1n1.bin
```

Verify the compiled ELF before packaging:
- `_start` is at offset `0x800`.
- `_j72_warm_cpu1_entry` is at exact offset **`0x8fc`** (matching the wake
  bridge secondary jump target `[bridge_result + 120]`).
- `_end == _payload_start == size(build/m1n1.bin)` (`0x154000` / `1,392,640` B),
  so appended components land immediately at `_payload_start` beyond `.bss` and
  the stack.
- `j72_warm_cpu1_pen` contains **zero FP/SIMD instructions**, **zero
  `cpacr_el1` writes**, and programs CPU1's `SYS_IMP_APL_ACC_CFG` and
  `SYS_IMP_APL_CYC_OVRD` to match CPU0 so Linux `WFI` never deep-sleeps CPU1.

For **native `XBOOTLDR` (`p2`) BLS boot (`V200`)**, pack only `build/m1n1.bin`,
the 64 B logo placeholder, bootargs/DTB identity components, and the 16-byte
`j72_ans1_fw\0` + `<le32 len>` header followed by your locally extracted clean
ANS1 firmware (`~1.86 MiB` total, `~658 KiB` `.deb`), and stage your kernel,
initramfs, DTB, and `/boot/loader/entries/omarchy-a-j72-cstar-7.4.0.conf`
(carrying `orchard-entry ios default`) on `/boot` (`XBOOTLDR`, `/dev/asp0n1p2`).
Keep a known-good rollback `.deb` pinned on iOS.

## Step 2: Prepare `7.4.0-orchard-apple-4k` modules and warm `asp.ko`

1. Obtain the prebuilt Orchard 4 KiB C\* kernel bundle
   (`7.4.0-orchard-apple-4k`: `Image.gz`, `dtbs/s5l8960x-j72.dtb`, and its
   module tree) — **no custom kernel patch is needed** for C\*, SMP, or
   `apple-adbe-h4`.
2. Build **only** the `drivers/block/asp.ko` out-of-tree/in-tree module with
   [asp-warm-cold-open.patch](code/computer-free-boot/cstar-warm-boot/asp-warm-cold-open.patch)
   against the exact `7.4.0-orchard-apple-4k` headers so `vermagic` matches:

   ```sh
   git apply --check code/computer-free-boot/cstar-warm-boot/asp-warm-cold-open.patch
   git apply code/computer-free-boot/cstar-warm-boot/asp-warm-cold-open.patch
   make ARCH=arm64 M=drivers/block asp.ko
   ```

   This patch (upstreamed in [OrchardLinux/linux#852](https://github.com/OrchardLinux/linux/pull/852))
   is gated on `/chosen/linux,booted-from-ios` (published by warm `m1n1`,
   matching `OrchardLinux/linux#839`), so cold DFU boots are completely
   unaffected. On warm boots it sends `ASP_CMD_OP_POWER_DIES (0x81)` (with its
   13-word die-power payload written into the allocated tag's `asp_q_cmd_data()`)
   followed by `ASP_CMD_OPEN (0x1b)` before `ASP_CMD_WRITE_UNLOCK (0x19)`,
   preventing the ANS1 `L2V_Search.c:78` assert.
3. Install the `7.4.0-orchard-apple-4k` module tree into
   `/lib/modules/7.4.0-orchard-apple-4k` on your Omarchy-A rootfs (alongside
   any existing `7.3.0` modules) and run `depmod -a 7.4.0-orchard-apple-4k`.

## Step 3: Build the warm C\* root-boot initramfs

1. Cross-compile [j72_ans1_prep.c](code/computer-free-boot/cstar-warm-boot/j72_ans1_prep.c)
   statically for AArch64:

   ```sh
   aarch64-linux-gnu-gcc -O2 -static -Wall -Wextra \
     code/computer-free-boot/cstar-warm-boot/j72_ans1_prep.c \
     -o j72-ans1-prep
   ```

2. Assemble a minimal BusyBox initramfs containing:
   - `/init` from [initramfs-init.sh](code/computer-free-boot/cstar-warm-boot/initramfs-init.sh) (`chmod 0755`)
   - `/bin/busybox` (static `aarch64`) and `/bin/j72-ans1-prep`
   - `/ans1_clean.bin` (your locally extracted clean ANS1 firmware)
   - `/lib/modules/i2c-dev.ko` (from `7.4.0-orchard-apple-4k`) and your
     warm-patched `/lib/modules/asp.ko`
   - Empty mountpoints `/proc`, `/sys`, `/dev`, `/newroot`
3. Pack with `find . | cpio -H newc -o | gzip -9 > j72-omarchy-cstar-initramfs.cpio.gz`.

## Step 4: Qualify ASP storage, then boot 2-core C\* SMP

**Always qualify ASP read-only and write/flush on a RAM shell first** before
mounting your ext4 rootfs read-write:
1. Launch `Boot Omarchy` in iOS (after Amethyst `tfp0`) so warm `m1n1`
   enumerates on USB (`1209:316d`, `/dev/ttyACM0`).
2. From the host proxy:
   - Verify `warm_cstar_entry` (`captured == 1`, `phys_base == 0x800400000`,
     `mem_size == 0x3CE00000`) and run `P_KBOOT_CSTAR_PLAN (0x706)`.
   - Confirm **zero overlaps** between planned `kernel`/`initrd`/`fdt`/`bitmap`
     regions and the live keep-bitmap + ADT `/chosen/memory-map`.
   - Arm a **60-second hardware watchdog (WD0 at `0x20e027000`)** before waking
     CPU1 or touching display/DVFS registers so any hang auto-recovers to iOS.
   - Call `smp_set_wfe_mode(True)` and `smp_start_secondaries()`, verifying
     `smp_is_alive(1) == True` (`Starting CPU 1 (0:0:1)... Started.`).
   - **Restore the XNU sleep-hook page after CPU1 wakes:** Once CPU1 is parked
     in `spin_table[1]`, restore the original 32-bit instruction word at
     `0x803bab014` (`0x14000001`), flush D-cache/I-cache, and verify the page
     SHA-256 matches the unmodified `16H81` page digest
     (`6c459901d43b73f8d292b2d0f54d31805e788d76baaecf29a39fff97f243a15c`).
     Leaving the handoff sleep-hook branch patched causes Watchtower/KPP's
     randomized `__TEXT_EXEC` integrity check inside `cstar_cpacr_gate()` to
     silently halt in EL3 (`0xbf575401`, `WT_REASON_INTEGRITY_FAIL`) after
     roughly 450k–500k C\* handshakes.
   - Run `kboot_prepare_dt()` (confirming `FDT: CPU 1 MPIDR=0x1 release-addr=...`)
     and `P_KBOOT_CSTAR_K2 (0x705)`.
   - Run `cpufreq_init()` and J72 eDP/ADBE bring-up (so `apple-adbe-h4` can
     adopt direct scanout), then `kboot_boot()`.
3. Required kernel command line (replace `<YOUR-EXT4-PARTUUID>` with your
   measured `/dev/asp0n1p3` GPT partition UUID; **do not** pass `earlycon=s5l,0x20a0c0000`,
   which hangs before PMGR un-gates UART0):

   ```text
   console=tty0 loglevel=7 rdinit=/init apple_wdt.cold_restart=0 \
     apple_pmgr.kexec_keep_on=1 apple_boot.deferred_async=1 \
     linux_a9.entry=ios-warm nokaslr \
     root=PARTUUID=<YOUR-EXT4-PARTUUID> rootfstype=ext4 rw
   ```

4. First boot without `root=PARTUUID=...` (or into a RAM shell) to verify
   `warm cold-open (0x81 + 0x1b) succeeded`, read-only mount of your ext4
   partition, and a bounded 64 KiB write + `sync` + `drop_caches=3` + SHA-256
   readback test. Once that passes, boot with `root=PARTUUID=...` to enter
   installed Omarchy-A (`05ac:1014`, USB NCM `172.16.42.1`).

## Step 5: Recommended Omarchy-A runtime configuration (A7 / 1 GB RAM)

Once booted into installed Omarchy-A on `7.4.0-orchard-apple-4k`:

1. **PowerVR G6430 GPU (`orchard-edge/mesa-dev` Dec 31+ & PM pool = 61):**
   - Do **not** blacklist `powervr` (remove any old `/etc/modprobe.d/*pixman*`).
   - Upgrade `mesa` to Dec 31+ **`orchard-edge/mesa-dev`** (e.g.
     `1:27.0.0.16.233818.gf53b4fc9ccf-2` or newer) to pick up
     `OrchardLinux/mesa#262` (fixes A7 3D watchdog hangs on multi-texture
     shaders), `OrchardLinux/mesa#227` (per-job BO naming for shrinker
     eviction), `#245` (A7 untouched-tile skip), and `#247` (disk shader cache).
   - Set A7 PM pool to 61 blocks (`OrchardLinux/linux#752`):

     ```sh
     printf 'options powervr a8_pm_blocks=61\n' | sudo tee /etc/modprobe.d/99-j72-powervr.conf
     ```

2. **Wi-Fi auto-start & memory/watchdog safeguards:**
   - Ensure `orchard-a7-wifi.service` is unmasked and enabled (it matches
     `/proc/device-tree/wifi@20c0000*` -> `/proc/device-tree/wifi@20c000050`):

     ```sh
     sudo systemctl unmask orchard-a7-wifi.service
     sudo ln -sf /usr/lib/systemd/system/orchard-a7-wifi.service \
       /etc/systemd/system/multi-user.target.wants/orchard-a7-wifi.service
     ```

   - Switch `/dev/zram0` from `lz4` to **`zstd`** (`3.1×`–`4.0×` compression,
     cutting swap physical RAM from `~303 MB` to `~205 MB` under YouTube) and
     keep **`vm.min_free_kbytes = 16384`** so `brcmf_usb_rx_refill`
     (`GFP_ATOMIC`) never drops its USB RX URBs under heavy memory pressure:

     ```sh
     sudo mkdir -p /etc/systemd/zram-generator.conf.d
     printf '[zram0]\ncompression-algorithm = zstd\n' | sudo tee /etc/systemd/zram-generator.conf.d/99-j72-zstd.conf
     printf 'vm.min_free_kbytes = 16384\n' | sudo tee /etc/sysctl.d/99-j72-wifi-mem.conf
     ```

   - Enable `systemd`'s hardware watchdog on `/dev/watchdog0` (`apple-wdt`) so
     any kernel lockup automatically reboots cleanly to retained iOS:

     ```sh
     sudo mkdir -p /etc/systemd/system.conf.d
     printf '[Manager]\nRuntimeWatchdogSec=60s\nWatchdogDevice=/dev/watchdog0\n' \
       | sudo tee /etc/systemd/system.conf.d/99-j72-watchdog.conf
     ```

3. **Ladybird browser on 4K C\* (38-bit / 256 GiB user VA):**
   - `orchard/ladybird` currently requests a `4 TiB + 32 GiB` `PROT_NONE` cage
     in `LibGC::PrimitiveStorage::Allocator::ensure_cage()` and multiple
     `16 GiB` reservations in `AK/Rust/src/region.rs`, which fail with `ENOMEM`
     inside 4K-page C\*'s 38-bit user VA (tracked in
     [OrchardLinux/orchard#994](https://github.com/OrchardLinux/orchard/issues/994#issuecomment-8254391741)).
   - Additionally, `ladybird-hub` strips `PVR_I_WANT_A_BROKEN_VULKAN_DRIVER=1`
     when spawning `ladybird-probe` and `ladybird-gpu`, and its default
     per-tab memory limit (`physical_memory_bytes() / 2` = `450 MiB` on a 1 GB
     iPad) ignores zram swap. Wrapping `ladybird-hub` with
     `--web-content-memory-limit 1536`, wrapping `ladybird-probe`/`ladybird-gpu`
     to export `PVR_I_WANT_A_BROKEN_VULKAN_DRIVER=1`, and clamping `mmap`/`mmap64`
     `PROT_NONE` reservations on `ladybird-render` enable GPU-painted browsing
     (`--platform-features=gpu_painting,ycbcr_import`) including YouTube.
   - Install `imagemagick` (`pacman -S imagemagick`) so Omarchy's
     `Background.qml` (`magick identify`) probes wallpaper native dimensions
     and avoids double-cropping 4:3 wallpapers into a 1:1 tablet square.

## Step 6: Verification checklist

Confirm all of the following on the live system:

```sh
uname -a                                     # 7.4.0-orchard-apple-4k SMP
nproc && cat /sys/devices/system/cpu/online  # 2 and 0-1
sudo dmesg | grep -E 'CSTAR|CPU1|SMP:|adbe-h4|powervr|warm cold-open'
# Expect:
#   CSTAR cpu1 registers match the inherited values
#   SMP: Total of 2 processors activated.
#   CSTAR verify: 0 errors
#   Initialized adbe-h4 1.0.0 for 206200000.display-pipe
#   warm cold-open (0x81 + 0x1b) succeeded
#   A7 GPU: CORE_REVISION 0x00014600 CORE_ID 0x011b0403

# Verify native EL0 FP/SIMD on CPU1 and zero C* handshake failures:
taskset -c 1 python3 -c "import math; print(sum(math.sin(i)*math.cos(i) for i in range(100000)))"
sudo cat /sys/kernel/debug/cstar_sync_stats  # cpu 0 & cpu 1 calls > 0, failures 0

# Verify compositor GPU acceleration:
tr '\0' '\n' < /proc/$(pidof labwc)/environ | grep -E 'WLR_RENDERER|MESA_LOADER|WLR_RENDER_DRM'
# Expect: WLR_RENDERER=gles2, MESA_LOADER_DRIVER_OVERRIDE=zink, WLR_RENDER_DRM_DEVICE=/dev/dri/renderD128

# Verify charging (on a 1500 mA CDP/BrickID source):
grep -H . /sys/class/power_supply/lightning/usb_type /sys/class/power_supply/lightning/current_max \
          /sys/class/power_supply/battery/status /sys/class/power_supply/battery/current_now

# Verify clean return to retained iOS:
sudo systemctl reboot
```

## Benchmarks: 3×3 `startbench` (DFU vs. V197 C\*) & `#461` GPU Qualification

### 1. Paired 3×3 alternating `startbench` (`results/startbench-2027-01-02/`)
Three fresh boots per side (DFU 1 → C\* 1 → DFU 2 → C\* 2 → DFU 3 → C\* 3),
same installed Omarchy-A rootfs, PowerVR GPU mode, lock screen, `performance`
governor (`1392 MHz`), `uptime >= 120 s`, `< 35 °C`. Full `compare.py` output
and all 6 raw JSON files are in
[results/startbench-2027-01-02/compare-3x3.txt](results/startbench-2027-01-02/compare-3x3.txt):

- **FP compute overhead (`fp_price`):** `0.0024%` (C\*) vs `0.0129%` (DFU) — inside DFU spread (`0.030pt`).
- **Task-switch FP overhead:** `0.000 µs` (C\*) vs `-0.014 µs` (DFU).
- **`fp_state_lost`:** `0` across all 6 runs (`1.63M+` rounds checked).
- **`int_loop` / `copy` / `fp_all_cpus_speedup`:** `4.433 ns` vs `4.434 ns` · `2.493` vs `2.496 GB/s` · `1.989×` vs `1.980×`.
- **Measured costs of A7 C\* warm boot:** `-31.1 MiB` RAM (`900.3` vs `931.4 MiB`, retained for XNU/C\* monitor), `128 GiB` (`38-bit` VA) vs `128 TiB` (`48-bit` VA), `+0.8%` `page_walk`, `+0.4%` `timer_late_p50`, `+4.4%` `fsync_p50` (`fsync_p99` unchanged at `15.28` vs `15.23 ms`).

### 2. PowerVR G6430 GPU qualification (`OrchardLinux/orchard#461`)
With `omarchy-a-dev 0.6.4.1531` (`QSG_RHI_BACKEND=vulkan`, `GSK_RENDERER=vulkan`,
Labwc Zink) + `mesa-dev 1:27.0.0.16.233818` + `1.8 G` `zstd` zram:
- `gpu-probe` PASS, 300-frame Wayland FIFO `vkcube` at `58.0 fps`, all 7
  `glmark2-es2-wayland` scenes passed with `0` hangs.
- Controlled 7-page `#461` A/B comparison tied software on Page 7 OOM endurance
  (`18m 27s` vs `18m 38s`), saved `60 MB` idle `quickshell`+`labwc` PSS
  (`146.2` vs `206.2 MB`), cut browser CPU time by `35%` (`5m 32s` vs `8m 31s`),
  retired `122,886` GPU jobs with **`0` faults**, **`0` restore/pin failures**,
  and returned cleanly to `runtime_pm_status=suspended`.
- Upstream PRs: [OrchardLinux/linux#834](https://github.com/OrchardLinux/linux/pull/834)
  (enable A7 `PVR_GPU_SUPPORTED` by default) and
  [OrchardLinux/orchard#1138](https://github.com/OrchardLinux/orchard/pull/1138).

## Known limitations & remaining work

- **1 GB RAM pressure under heavy web video:** Ladybird (`2026.12.13`) grows
  memory at ~100–120 MB/min during YouTube playback (MSE/media buffers). With
  `zstd` zram + `vm.min_free_kbytes = 16384`, the kernel, PowerVR GPU, and
  Wi-Fi all stayed fault-free even at `346 MiB` zram physical peak (~`1.1 GiB`
  swapped), though long YouTube playback still depends on raising Ladybird's
  per-tab limit (`--web-content-memory-limit`) or upstream Ladybird fixes.
- **Suspend/resume:** Keep suspend targets masked until safe warm-boot resume
  is proven.
- **Watchtower sleep-hook integrity restore:** Restoring `0x803bab014 =
  0x14000001` after `smp_start_secondaries()` and verifying the unmodified
  `16H81` page SHA-256 is now built directly into `j72_cstar_autoboot.c` and
  eliminated the ~450k–500k handshake EL3 halt (`3,118,000+` C\* handshakes
  with `0` failures). Keep `RuntimeWatchdogSec=60s` enabled as an extra safety
  net.
