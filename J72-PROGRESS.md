# Current J72 status

Updated **1 January 2027**. This page supersedes the dated reports; it separates
physical-device results from host preparation. [Start guide](QUICKSTART.md) ·
[C\* warm-boot replication guide](CSTAR-WARM-BOOT-REPLICATION.md).

## What changed after 20 November

- A clean Omarchy-A 0.3.6 image built by Orchard 0.3.8 completed the normal
  install flow into the released internal-storage space. It needed no earlier
  local J72 storage, queue or device-tree patch. The bounded Pongo readiness
  wait was the only host-side adjustment in that run.
- The install transferred its 726 MiB root at roughly 15–20 MiB/s, finished
  with no ASP timeout or kernel I/O error, and booted with systemd running and
  no failed units. Wi-Fi and both speaker channels passed afterward.
- Current Orchard launched the installed entry 12/12 times with the two tested
  USB-A-to-Lightning cables, direct and through a powered hub. Median launch
  time was 11 seconds. The Apple USB-C-to-Lightning cable entered DFU 3/3 but
  failed at the Pongo handoff 3/3.
- The A7/G3 kernel path and exact G3 Mesa stack first completed 1,043 compute,
  geometry and fragment jobs with zero faults in a fenced RAM qualification.
  The rollback-safe Mesa update was then installed. From the installed root,
  independent pre-desktop and Labwc/Quickshell passes completed probe, compute
  and checked-triangle rendering with zero faults and a fresh desktop frame.

## Computer-free boot: 9–23 December 2026

The December investigation moved from a verified but non-booting iOS sleep
handoff to a live Omarchy-A warm boot. The [technical account](COMPUTER-FREE-BOOT.md)
records the architecture, source and precise evidence boundaries.

| Date | Milestone |
| --- | --- |
| 9–18 December | Bounded, single-use handoff experiments isolated staging, owned entry, watchdog recovery and the early Linux transition. Failed exact builds were retired after evidence collection. |
| 18–19 December | The retained-iOS handoff reached the 4 KiB Orchard Linux kernel. Watchtower mediation of EL1 `CPACR_EL1` explained why naive FP/NEON enablement failed. |
| 19–20 December | Signed-XNU `CPACR` check-ins reached Linux; controlled FP probes showed that ordinary interrupts and scheduling required transparent re-arming rather than a single permission window. |
| 20–21 December | The signed runtime gained transparent FP/NEON handling for unmodified userspace, dynamic live-slide discovery, and AIC tock method 3. No kernel or DTB rebuild was needed for the later graphical qualification. |
| 22 December, V154–V155 | A no-FP `/dev/kmsg` forwarder exposed Watchtower `0xbf575401` with `far = 0xfffffff0075ab000 + slide`. The cause was our un-restored sleep-hook word at physical `0x803bab014`. Restoring three original words and verifying the page digest became a gate before the runtime module loads. |
| 22 December, V157 | Raised iBEC scatter quarantine cap 32 to 128. The repaired handoff reached installed Omarchy-A; the 300-second run reported `2,974,408 / 2,974,408` signed calls, `fail=0`, `kpp_hits=0`, `wt_latched=0`, graphical target active and a photographed Quickshell lock screen. The owner later unlocked and used the live desktop. |
| 22 December, V158–V159 | The repeat-capable standalone build removed the worker's one-shot build lockout, changed the attempt journal to `O_TRUNC`, corrected V158's ext4 mount argument, used nonblocking optional `ttyGS0`, and ran automatic bring-up through installed-root systemd. V159 reported `restore_rc=0`, `mountrw_rc=0` and `rw_probe_rc=0` with write/`fsync`/readback on `/dev/asp0n1p3`; Linux USB networking and SSH remained active. |
| 22–23 December, V160–V161 | Rebuilt on Dec 22 `7.3.0-rc1-orchard-apple-4k` with the 6-file Watchtower FP hook patch and source-level `drivers/block/asp.c` warm-boot `ASP_CMD_POWER_DIES (0x81)` + `ASP_CMD_OPEN (0x1b)`. Verified live Vulkan compute (`vkCmdFillBuffer 1024/1024` on PowerVR A7 GPU with `exp_hw_support=1`) and live 48 kHz stereo speaker ALSA DMA playback on the warm-boot path. |
| 23 December, V162 (`0.5.204`) | **Live verified & repeatable:** auto-enabled PowerVR A7 GPU (`/dev/dri/card2`, `/dev/dri/renderD128`) and Speaker Audio (`card 0: iPad Air Speakers`), plus hardened `do_ttbr1_prune_dyn` using an 8 KiB `no-map` reserved dummy L3 page (`j72-ttbr1-dummy@83d1f0000`) to eliminate the intermittent `0xbf575406` Watchtower race. Completed 300 s passive window (`J72_BOOT_CHECK mount=rw calls=1965460 fail=0 light=1/500000 batt=100/Discharging powerd=active graph=active`) with live Wayland desktop and USB SSH `172.16.42.1`. |
| 23 December, V163–V163c (`0.5.205`–`0.5.207`) | **Live verified Dual-Core SMP + cable-less boot + GPU desktop + H.264 VXD + auto-rotation + wall charging:** restored `m1n1`'s 4-byte `smp_start_secondaries()` call (`0x28da0`: `nop` -> `bl 0x2f91c`), added CPU1 wake-bridge routing and updated loader digest (`7ecca3c8...`), removed the pre-boot external-power cable gate (`power_policy_v163b.c`), and replaced global `AIC_MASK_SET/CLR` snapshotting with per-CPU `AIC_TARGET_CPU` steering in `v116_runtime_main.c` (fixing V163b's SMP `apple_asp_io_stuck`). Live verified `SMP: Total of 2 processors activated` (`2x Cyclone`, `cpu/online: 0-1`), `apple_cyclone_pmu`, simultaneous 2-core FP/NEON stress (`3,091,722 / 3,091,722` calls; later `11,958,596+` with `slice_cooldown_us=0`, 1.94x speedup, `fail=0`, `wt_latched=0`), live **PowerVR A7 Zink/Vulkan GPU desktop** (`labwc` `gles2` + `quickshell` `zink`/`vulkan` via `libdisplay-info.so.3`), live **`apple-vxd` H.264 hardware decoding** (`vxd-fsa.bin`, 720p30 bit-exact NV12 at ~106 FPS + live 720p60 `mpv` VA-API playback), live **M7 accelerometer auto-rotation** (`left-up -> 90` on ring buffer at `~0.3-0.7%` CPU), and **5-minute warm-boot wall-charger soak + unplug/reconnect** via native `apple,d2089-tristar-charger` (`[BrickID]`, `1500 mA`, `+379` to `+915 mA`, `50% -> 57%`, `29.3-29.7 C`). |
| 31 Dec 2026 – 1 Jan 2027, V194–V196 (`0.5.241`–`0.5.243`, Issue #994) | **Live verified cable-free on-device merged warm `m1n1` + `CONFIG_ARM64_CSTAR` (`7.4.0-orchard-apple-4k`) + 2-Core Warm SMP + unmodified `apple-adbe-h4` + PowerVR G6430 (`mesa-dev` Dec 31):** Replaced the out-of-tree `v116` FP-trapping runtime with upstream merged warm `m1n1` + 4K-page C\* (`CSTAR verify: 0 errors`, native EL0 FP/SIMD, zero `initcall_blacklist`), pinned `_j72_warm_cpu1_entry` at `+0x8fc` with MMU-off zero-FP `j72_warm_cpu1_pen()`, and moved the entire Stage 4 boot on-device in **V196 (`0.5.243`, `j72_cstar_autoboot.c`, `WARM_AUTOBOOT=3`)** — packing the `12.01 MiB` asset (warm `m1n1` + unmodified `s5l8960x-j72.dtb` + C\* `Image.gz` + warm Omarchy initramfs) and booting directly into 2-core Omarchy-A in **43.9 s with zero host proxy** (`2.8 s` on-device plan/unpack/SMP/display/hook-restore/kboot). Restoring XNU sleep-hook page `0x803bab014 = 0x14000001` after `smp_start_secondaries()` eliminated the ~450k–500k handshake EL3 halt (`3,118,000+` C\* handshakes across both cores, `0` failures). Unmodified `apple-adbe-h4` direct scanout, PowerVR G6430 (`mesa-dev` Dec 31 + `powervr.a8_pm_blocks=61`, `0` GPU faults across 30+ min YouTube soaks), `zstd` zram + `vm.min_free_kbytes=16384` (`0` OOMs and `0` `brcmf_usb_rx_refill` Wi-Fi drops even at `1.1 GiB` swap peak), `orchard-a7-wifi.service` auto-start, `1500 mA` `[CDP]` charging, and `RuntimeWatchdogSec=60s` all verified live. See [CSTAR-WARM-BOOT-REPLICATION.md](CSTAR-WARM-BOOT-REPLICATION.md). |

Retained iOS remains kept as a recovery/safety fallback while broader charger
and 100% termination checks are completed; sleep/suspend targets remain masked.

## Device and working system

- iPad Air 1 Cellular: iPad4,2, J72AP, A7/S5L8960X, CPID `0x8960`, BDID `0x12`.
- Retained iOS 12.5.7 / 16H81 remains the recovery and charging fallback.
- Installed Omarchy-A 0.3.6 with `7.3.0-rc1-orchard-apple-4k`, 4 KiB pages.
- Internal ext4 root and FAT boot, with the original iOS APFS partition retained.
  Approximately 50 GB was released for Linux; the earlier 9 GiB stage is history.
- Orchard-assisted USB launch from a Pi and from an x86-64 host. Direct and
  powered-hub USB-A cable paths are qualified. The desktop has also worked
  unplugged after startup.

## Support matrix

| Feature | Physical evidence | Remaining limitation |
| --- | --- | --- |
| Display/brightness | Portrait desktop, menu, terminal and brightness changes confirmed; Labwc uses the installed PowerVR stack | Demanding pages remain constrained by 1 GB RAM |
| Touch/Home | Native touch, menu/Home and terminal interaction confirmed | Earlier long-session stops needed recovery; preserve diagnostics |
| On-screen keyboard | Manual icon and terminal-tap reopening confirmed | Test against the exact desktop/client combination |
| Storage/install | Native read/write/flush and a normal clean-source Orchard install; ext4 root and FAT boot work while retained APFS stays unmounted | Another device still needs its own measured layout and explicit approval |
| Computer-assisted start | 12/12 installed-system launches with tested USB-A cables, direct and through the powered hub | Connected host still required; Apple USB-C-to-Lightning failed at Pongo |
| Wi-Fi | BCM43241 rev 6, association, HTTPS and SSH demonstrated | Private matching firmware and J72 HSIC startup required |
| USB device | Serial console, NCM networking and SSH demonstrated | Host/device-node policy can affect ACM access; NCM is the reliable fallback |
| Battery UI | Percentage, current, voltage, temperature and physically qualified external-source reporting | Pack calibration is not established |
| Guarded charging | On-device autonomous controller sustained +279 to +423 mA, restored on unplug and resumed after reconnect | Service is installed and enabled; verify automatic startup on the next natural Omarchy boot |
| Charging reconnect | Physical unplug restored 0x02; transitional source/PMIC states stayed stopped; reconnect resumed automatically | Arbitrary sources and other devices are not qualified |
| Speakers | Both channel tones heard; ALSA, PipeWire/WirePlumber and audible `mpv` playback pass after a fresh boot | Hot-overlay teardown reference warning remains |
| YouTube/video | Hardware H.264 decoding (`apple-vxd` + `vxd-fsa.bin`) verified bit-exact at 720p30 (~106 FPS via GStreamer `v4l2slh264dec`) and live on-screen 720p60 playback in `mpv` (`hwdec=vaapi-copy`, `vo=gpu`) + PipeWire audio on V163c warm boot | Heavy web video SPAs (YouTube in `omaweb`/Firefox) remain constrained by 1 GB RAM and experimental PowerVR G3 3D watchdog resets; `dmabuf-wayland` NV12 EGLImage import has a chroma swizzle tint (`vo=gpu` + `hwdec=vaapi-copy` renders accurate colors) |
| A7/G3 GPU | Installed Mesa and current kernel passed probe, 32/32 compute, checked-triangle rendering and Labwc/Quickshell desktop verification; fault/live-job state returned cleanly to suspend | Experimental, non-conformant Vulkan path; 1 GB RAM remains a practical limit |
| Accelerometer/rotation | Live automatic rotation (`left-up -> 90`) verified on V163c warm boot via `apple-oscar-accel` + `iio-sensor-proxy` + `arch-ipad-rotate-output` | When booted flat/still, `iio-sensor-proxy`'s 0.5 s initial buffer read falls back to `iio-poll-accel` (`~14%` CPU) because patched M7 firmware only reports on motion |
| Sleep/resume | No end-to-end qualification claimed | Keep sleep/suspend targets masked until safe resume is proven |
| Headphones/microphone/Bluetooth/cameras/cellular | No qualification claimed | Future work |
| Computer-free startup | V163c (`0.5.207`) live-verified **unplugged cold boot** (`lightning_online=0`, `0` failed units) with dual-core SMP (`cpus_online=0-1`, `apple_cyclone_pmu`), per-CPU `AIC_TARGET_CPU` steering, RW root, PowerVR A7 Zink/Vulkan GPU desktop (`labwc`+`quickshell` on `renderD128`), `apple-vxd` H.264 hardware decode (`vxd-fsa.bin`, 720p30 bit-exact + live 720p60 `mpv` VA-API), Speaker Audio, M7 auto-rotation, native `apple,d2089-tristar-charger` wall-charger soak + unplug/reconnect (`[BrickID]`, `1500 mA`, `48%->98%`), and `slice_cooldown_us=0` FP tuning (`4.01M+` cold-boot calls / `11.96M+` soak calls, `fail=0`, `wt_latched=0`) | Upstream Edge Mesa `libdisplay-info 0.4.0` rebuild, `iio-sensor-proxy` still-boot polling overhead, broader charger/100% termination tests, and suspend remain |

## Charging: autonomous on-device qualification

The tested policy uses a nominal **1,050 mA USB input limit** on the marked
powered JCH377 data/charging port, whose paired iOS checks reported 5 V /
1,500 mA. That is not battery charging current or authorization for every
hub, charger, battery or iPad.

- The earlier host-lease supervisor passed long charging runs but later stopped
  on a slow status read under browser load. It is now disabled.
- The replacement controller runs on the iPad and does not depend on Pi uptime,
  USB enumeration or a host lease. It retains the one-hour window, independent
  250 ms restoration deadline, PMIC ceiling checks and pack safety limits.
- A ten-minute live run stayed at **+279 to +423 mA**, raised the gauge from
  60% to 63%, and held 35.8–36.1 C with zero controller/restoration faults.
- Physical cable removal restored PMIC `0x04c0` to `0x02`. Transitional reporter
  `ENODATA` and reconnect PMIC-settle `EPERM` both keep charging stopped. Exact
  online, valid PMIC invariants, fresh safe battery data and cooldown are all
  required before automatic resume.
- Explicit stop/restoration passed. The exact qualified module and service are
  installed; the service is enabled and active. The next natural Omarchy boot
  still needs to confirm automatic startup, so iOS remains retained as fallback.

Source and sanitized results are under
[`code/current/charging/autonomous`](code/current/charging/autonomous/).

## Audio: exactly what passed

The CS42L81 codec is reused; A7 needs MCA-v1 and SmartIO adaptations. Both
48 kHz stereo S16 channel tones were audible. The owner thought they came from
different sides, but separation was difficult to judge. PipeWire discovered
stereo output and a normal `pw-play` transfer completed. PCM closed and MCA
suspended when idle. No microphone or headphone result is claimed.

Audio was installed and enabled on the development iPad. A fresh Omarchy boot
then produced audible YouTube playback through `yt-dlp` and `mpv`, confirming
startup and normal application audio. Firefox remains impractical on this 1 GB
system. Source and build-only instructions: [audio](code/current/audio/README.md).

## GPU: hardware and runtime qualification

The live J72 boot data identifies the G3 as BVNC 1.70.4.3 and matches the A7
operating-point table already used for J71. The ordinary kernel driver brought
up the framework-owned clock/power path, read the core identity, created
`renderD128` and returned to runtime suspend cleanly.

The released Mesa package did not recognize this BVNC. The unchanged A7/G3
Mesa topic was therefore qualified from RAM first. Its full ladder completed
133 compute, 455 geometry and 455 fragment jobs, retired 1,043 jobs with zero
faults and no live jobs, and produced four stable non-black KMS captures across
two genuine Omarchy desktop cycles. No J72-specific Mesa change was needed.

The same reviewed Mesa package was then installed with rollback captured. A
later computer-assisted start of that installed root passed two independent
gates: before the desktop and again with normal Labwc/Quickshell running, the
PowerVR A7 device enumerated, 32/32 compute values matched, all checked triangle
pixels matched, fault/live-job counts returned to zero and runtime PM suspended.
Labwc mapped the installed PowerVR ICD and a fresh 2048x1536 frame was non-black
and non-uniform. This qualifies the installed GPU desktop on the
computer-assisted path; it does not qualify Rogue GPU on the warm-boot path
or make the experimental Vulkan implementation conformant.

## Reproducibility scope

[Current source](code/current/README.md) now includes pinned Orchard/kernel
patch snapshots and reusable Wi-Fi/charging/audio pieces. The older 7.0.12 lab
code is retained for research, not mixed into the current build.

A clean Orchard/Omarchy-A build and normal install have now been qualified on
this exact device. That is not a generic one-command deployment: per-device
private inputs, layout measurement, recovery planning, charging qualification
and the experimental GPU/runtime constraints remain explicit gates in the
[replication guide](QUICKSTART.md). No single DFU count or promised installation
duration is justified. Upstream PR status is not a support claim.
