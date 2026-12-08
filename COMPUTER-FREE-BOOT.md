# Computer-free iOS-to-Omarchy boot experiment

Updated 8 December 2026. This describes an **unfinished qualification
experiment**, not a released boot method. Computer-assisted startup from the
installed root works; no iOS-originated attempt has yet reached Linux.

## Goal and current boundary

The goal is to start the already installed Omarchy-A system from retained iOS
without a computer, USB data connection or network service after the user taps
**Boot Omarchy**. Retained iOS must remain bootable as the charging and recovery
fallback.

The qualification launcher has already demonstrated local payload staging,
exact readback, one-shot enforcement, bounded watchdog recovery and automatic
return to retained iOS. The last completed attempt reached the payload entry
record but did not expose Linux. Its exact build is retired.

The next diagnostic successor preserved that boot path and added only durable
evidence immediately before and after its first payload allocation. Its single
attended attempt recorded both checkpoints, then staging and verification of
all 12 bootloader regions, followed by bridge, hook and sleep entry. No worker
return was recorded after sleep. A 180.000-second network-silent window was
followed by one unreachable Linux probe, and retained iOS recovered
automatically. This proves allocation was not the blocker; it is **not**
computer-free boot success. The exact successor is retired, and investigation
has moved to post-sleep transfer/return evidence.

## Architecture

```text
Boot Omarchy app
    -> local privileged worker
       -> verify exact selected artifacts
       -> atomically consume one attempt
       -> append and flush lifecycle evidence
       -> stage the boot payload in owned memory
       -> enter the bounded handoff
          -> installed Omarchy-A, if successful
          -> watchdog reset to retained iOS, otherwise
```

The app is deliberately a small client. The worker owns policy, artifact
verification and the one-shot latch. After the tap, the handoff must not depend
on Wi-Fi, SSH, a Pi, a USB host or an observer probe.

## Safety invariants

- Preserve retained iOS and never write its APFS filesystem during a launch.
- Target only the separately installed Linux boot/root partitions.
- Verify every selected artifact before consuming the attempt.
- Use a fresh namespace for each changed payload; never retry an unchanged
  failed attempt.
- Create the used marker atomically, before destructive or non-returning work.
- Append, flush and sync evidence at each durable boundary.
- Fail closed on missing power, stale state, digest mismatch, allocation error,
  partial staging or an unexpected return.
- Keep bounded watchdog recovery active until Linux has proved ownership of the
  transition.
- Keep the observation path silent during the handoff. Network probes can wake
  the device and contaminate timing.
- Treat upload, staging, a dark screen or a recorded entry as intermediate
  evidence—not as a Linux boot.

The reusable one-shot/evidence core is published under
[`code/computer-free-boot`](code/computer-free-boot/README.md). It intentionally
contains no exploit, Apple image, private offset, firmware, credential or
device-specific identifier.

## Prerequisites for an independent experiment

1. A target supported by the boot chain you are legally able to use, with a
   tested recovery path and retained OS backup.
2. An installed Linux system already proven by a computer-assisted boot. For
   this project that means matching 4 KiB kernel/modules, FAT boot and ext4 root.
3. Your own legally obtained, exact boot artifacts and any private calibration
   or firmware required by your hardware. This repository does not supply them.
4. A platform-specific iOS execution environment capable of running the local
   worker. Its installation and entitlement path is outside this public recipe.
5. A second way to observe Linux only after a fixed silent interval, plus a way
   to confirm retained-iOS recovery without erasing or repartitioning it.
6. External power and an attended operator. Do not begin with an unattended or
   automatic launcher.

## Build and test outline

1. Reproduce the normal computer-assisted boot and record the exact installed
   kernel, boot files and root identity.
2. Build all redistributable components from source. Keep Apple-derived inputs
   outside the checkout and generated package.
3. Bind the local package to exact digests supplied at build time; do not embed
   paths, network addresses or credentials.
4. Run the public safety-core tests:

   ```sh
   python3 code/computer-free-boot/test_one_shot_state.py
   ```

5. Independently rebuild and compare the worker/package outputs. Inspect the
   package inventory to ensure it contains no firmware, raw logs or secrets.
6. Install without launching. Verify the installed files read-only, confirm the
   used marker is absent, and confirm retained iOS still boots.
7. Disconnect USB data and stop every host boot process. Confirm the worker is
   healthy and that no network action is required after the tap.
8. Use one attended attempt. Start a fixed network-silent window as soon as the
   screen goes dark. Do not infer success from the display.
9. After the silent window, probe Linux once. If it is absent, wait for visible
   retained-iOS recovery before acquiring iOS-side evidence.
10. Classify the last durable record, retire the exact attempt and change only
    the next evidence-bound hypothesis.

## Evidence interpretation

| Observation | What it proves | What it does not prove |
| --- | --- | --- |
| Package verifies and worker is healthy | The selected local files and service are ready | That a handoff occurred |
| One-shot marker exists | One attempt was consumed | That staging or Linux succeeded |
| Payload-entry record exists | Control reached the recorded boundary | That the next instruction or allocation completed |
| Screen is dark | Display ownership changed or reset began | Linux execution |
| Linux network/console responds | Linux reached that observable service | Desktop, charging or repeatability |
| Retained iOS returns | Recovery fallback worked for that attempt | Safety on every failure mode |

A successful qualification still requires a disconnected Linux boot, normal
installed desktop and charging evidence, a later retained-iOS boot/charging
check, and repeatability. Until then, use the supported computer-assisted path.

## Deliberately omitted material

The on-device payload, generated packages and local evidence are omitted
because they contain or bind non-redistributable Apple material, private build
inputs, device-specific values and raw operational records. Publishing those
files would neither be lawful nor make another device reproducible. The public
reference instead captures the portable safety behavior and exact experimental
method; replicators must provide and audit their own platform-specific layer.
