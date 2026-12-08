# One-shot handoff safety core

This directory contains the redistributable, platform-neutral part of the
computer-free boot experiment. `one_shot_state.py` provides:

- SHA-256 verification of selected artifacts;
- atomic one-attempt consumption using exclusive file creation; and
- append-only JSON evidence with `fsync` on the record and containing directory.

It does not perform an exploit, allocate payload memory, modify iOS, load Apple
images or boot Linux. Platform-specific code must call it before entering its
own reviewed handoff and must preserve the invariants in
[`COMPUTER-FREE-BOOT.md`](../../COMPUTER-FREE-BOOT.md).

Run the offline tests with:

```sh
python3 code/computer-free-boot/test_one_shot_state.py
```

The code is GPL-2.0-only; the license text is in
[`code/LICENSES/GPL-2.0.txt`](../LICENSES/GPL-2.0.txt).
