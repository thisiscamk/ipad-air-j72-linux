# Omarchy A cable test report

Date: 2026-12-04  
Host: Omarchy 4.5, x86_64, Orchard 0.3.16  
Device: iPad Air 1 Cellular (`iPad4,2`, J72, A7/CPID 8960, BDID 12)  
Installed system: Omarchy A on internal storage

## Test devices

| Component | Specification |
|---|---|
| Host computer | Apple iMac19,1 (27-inch, 2019) |
| Host CPU | Intel Core i9-9900K, 8 cores / 16 threads, 3.60 GHz |
| Host memory | 64 GB RAM |
| Host GPU | AMD Radeon RX 580-class (`1002:67df`) |
| Host storage | 2 TB Samsung 870 QVO SATA SSD + 128 GB Apple NVMe SSD |
| Host OS | Omarchy 4.5.0, Linux 7.2.15, x86-64 |
| Host boot tool | Orchard 0.3.16 (`2cc109fa3ad7`) |
| Target tablet | iPad Air 1 Cellular, `iPad4,2` / J72AP |
| Target SoC | Apple A7, CPID `0x8960`, BDID `0x12` |
| Target Apple OS | iOS 12.5.7 / 16H81 retained as a fallback |
| Target Linux | Omarchy A on internal storage; tested entry `omarchy-a-d5cfa994`, kernel 7.3.0-rc1 |

## Result

| Cable | Topology | DFU | Omarchy A boot | Median launch | Classification |
|---|---:|---:|---:|---:|---|
| Apple USB-A to Lightning | Direct | 3/3 | 3/3 | 11 s | Pass |
| Non-Apple USB-A to Lightning | Direct | 3/3 | 3/3 | 11 s | Pass |
| Apple USB-C to Lightning | Direct | 3/3 | 0/3 | — | Fail at Pongo handoff |
| Non-Apple USB-C to Lightning | Direct | — | — | — | Not tested; unavailable |
| Apple USB-A to Lightning | Powered hub | 3/3 | 3/3 | 11 s | Pass |
| Non-Apple USB-A to Lightning | Powered hub | 3/3 | 3/3 | 11 s | Pass |
| USB-C cables | Powered hub | — | — | — | Not applicable; hub has USB-A downstream only |

Across all measured attempts, DFU enumeration succeeded 15/15 and end-to-end Omarchy A boot succeeded 12/15. For the two supported/available USB-A cables, boot succeeded 12/12.

## Powered-hub setup

- j5create JCH377 with its 5 V/4 A supply
- Normal USB-A port 3, not the 2.4 A charging-marked port
- USB 2 device path `1-14.4.3`, 480 Mbps
- Two Genesys Logic hub stages (`05e3:0610`) between host and iPad

The hub introduced no boot failures and no meaningful change in total launch time. Successful direct and hub configurations all had an 11-second median launch.

## Apple USB-C failure signature

All three attempts passed normal USB data, DFU detection, checkm8, “Checkmate,” and download-mode reconnection. In every attempt, the device failed after `Booting PongoOS`: it restarted normally instead of starting Pongo, briefly entered iOS, and then entered Recovery Mode for Orchard's retry workflow. No restore or storage operation was performed.

This is a transport-specific boot-chain failure, not an inability to enter DFU and not evidence of damage to the installed system. It matches the upstream warning that Apple's USB-C-to-Lightning cable is unsupported.

## Recommendation

Use either tested USB-A-to-Lightning cable. Both were fully reliable direct and through the powered JCH377. Prefer direct connection for the simplest topology; use the powered hub when additional power stability or port placement is useful. Do not use the Apple USB-C-to-Lightning cable for this J72 Omarchy A boot path.

The complete per-trial CSV and Orchard/USB logs are retained in the test workspace; this report omits device identifiers and raw logs.
