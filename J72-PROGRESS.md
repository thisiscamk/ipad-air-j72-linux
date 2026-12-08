# Current J72 status

Updated 8 December 2026. This page supersedes the dated reports; it separates
physical-device results from host preparation. [Start guide](QUICKSTART.md).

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

## Computer-free boot investigation, through 8 December

Computer-assisted launch from local storage is repeatable. A launch initiated
entirely on the iPad is not complete.

The fail-closed launcher now includes the **Boot Omarchy** UIKit client, a local
privileged worker, exact artifact verification, one-attempt latches, durable
evidence and bounded recovery. It prepares all payload regions on the iPad;
after the user starts an attempt, the disconnected path has no network or host
dependency. Repeated single-use tests have verified allocation, publication,
readback, the sleep hook and automatic recovery into retained iOS. They have
also retired several concrete hypotheses without repeating unchanged payloads.

One clean attempt remained free of observer traffic for three minutes, never
exposed Linux, and returned automatically to iOS. Durable timing placed that
reset before the first staged-bootloader checkpoint. A comparison with the
known USB boot path showed that its attempted successor changed both the entry
form and stack selection, so it was not an isolated test.

The following successor changed only the link-register entry form while
preserving the known stack, register, cache, watchdog and payload state. It
passed focused reproduction, packaging, installation and disconnected
preflight gates, then was consumed exactly once. The post-attempt evidence
records revalidation, lifecycle handoff and entry into the payload, with no
later durable record. A 180.000-second network-silent observation was followed
by one Linux probe, which was unreachable; the owner observed retained iOS
return promptly after the attended Home-button step. This exact successor is
retired and must not be retried unchanged. Its last durable record bounded the
offline diagnosis used to select another successor.

That diagnosis selected a checkpoint around the first payload allocation. The
new successor preserves the retired link-register boot path and adds only
durable before/after evidence at that boundary, continuing the full boot when
the allocation succeeds. Focused forwarding and fail-closed tests passed, as
did independent reproduction. It was installed without launch; a transient
service-start verification race was resolved by read-only verification of the
exact installed state, without reinstalling. Disconnected preflight confirms
the worker is healthy, USB is absent, no host boot process is running, the
one-shot was unused and no post-tap network dependency existed. The attended
attempt then ran once. A 180.000-second network-silent window contained no
local-subnet operation; its one later Linux probe was unreachable, and retained
iOS recovered automatically.

Read-only evidence shows both sides of the first-allocation checkpoint, then
the transition into staging. All 12 staged bootloader regions were owned,
published, retained and verified; bridge, hook and sleep entry also completed.
There is no worker-return record after sleep. This proves the first allocation
succeeded and shows that the shorter prior journal was state-dependent, but it
does not prove Linux execution. This exact successor is retired. The next
bounded investigation is post-sleep transfer/return evidence, not allocation.

No public package, install instruction or automatic retry is being offered for
this path. Success still requires one disconnected iOS-to-Omarchy launch,
Omarchy boot and charging evidence, a later retained-iOS boot and charging
check, and repeatability evidence before a production launcher can be armed.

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
| YouTube/video | 360p H.264/AAC YouTube playback with speaker audio works through `yt-dlp` and `mpv` | Firefox remains too slow; the tested player still uses conservative low-memory settings |
| A7/G3 GPU | Installed Mesa and current kernel passed probe, 32/32 compute, checked-triangle rendering and Labwc/Quickshell desktop verification; fault/live-job state returned cleanly to suspend | Experimental, non-conformant Vulkan path; 1 GB RAM remains a practical limit |
| Accelerometer/rotation | Stock motion firmware setup, calibration and sampling producer were exercised | No delivered Linux samples or automatic rotation yet |
| Sleep/resume | No end-to-end qualification claimed | Keep Stay Awake enabled during current tests |
| Headphones/microphone/Bluetooth/cameras/cellular | No qualification claimed | Future work |
| Computer-free startup | Qualification-only Boot Omarchy app has completed fully disconnected one-shot staging/handoff attempts with exact verification and automatic retained-iOS recovery; first allocation and all 12 staged regions now pass | No attempt has reached Linux; latest successor is retired and post-sleep transfer/return remains under investigation; no production launcher |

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
and non-uniform. This qualifies the installed GPU desktop; it does not qualify
computer-free startup or make the experimental Vulkan implementation conformant.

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
