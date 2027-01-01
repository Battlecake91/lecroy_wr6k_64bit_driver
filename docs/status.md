# Current prototype development status

## Owner-accepted functional reference

The owner reports that after physically restoring 2 GiB RAM, oem100.inf
works as before. This is a practical functional PASS, not a feature-by-feature
test matrix or DMA safety qualification. Preserve this configuration and
the exact archived package. Version 0.2026.930.54, historical SYS SHA-256:
4EB0BA4165F38D7FB9C539A2A0ACA060647D47BBBF3293DA99A7CFB5F583B687.
Local candidate preparation PASS confirms the installed SYS and published
INF hashes, healthy PnP binding, Driver Store and archived package hashes.
This verifies on-disk identity, not a memory image of the loaded driver. A controlled same-oem100 2-vs-8 GiB
comparison is not documented. The historical CPU-PFN rejection above 4 GiB
is a strong source-backed explanation, not a demonstrated latest allocation.

## Active workstream

The owner accepted source pin 2f21a53d92ca283c42e322f2fc661c67a986e855
on 2026-12-01 despite residual source-to-binary uncertainty. Active branch:
feature/oem100-ram-dma32. Original September reference 27fcb8c5 and the
restore/experimental branches remain intact. Only the bounded >4 GiB
DMA correction and offline validation are authorized; installation and
hardware tests require separate owner approval; the owner has authorized the bounded M4 test described below.

| Milestone | Current status |
| --- | --- |
| M0 source basis | PASS: branch created at accepted pin, mandatory docs copied before code |
| M1 architecture | Explicit v3 map/flush selected; normal retirement compatibility premise explicitly accepted for candidate 1 |
| M2 implementation | Mapped MAM/MTT runtime integrated with physical completion and rundown; normal retirement gate defaults off |
| M3 offline validation | 94 mapping, 17 layout, 39 completion, 2 interleavings and 5000 race iterations PASS; WDK compile/link PASS at fff6801, both policy modes, 0 warnings / 0 errors |
| M4 practical 2 GiB | Owner functional PASS (8/8); installation transcript confirms candidate package and on-disk SYS, immediate CIM binding still reported oem100 |
| M5 practical 8 GiB | FAIL: initial signal acquisition works, timebase change followed by repeated 3,334,144-byte MAM transfer failures and communication/arm errors |

CI run: https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46717396790
All five host/source jobs successful. WDK compile review at fff6801:
https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46717396846
Both policy modes compiled and linked at fff6801, 0 warnings and 0 errors.
Candidate 1 unsigned pre-release published (test-only). Local signing and
rollback preparation PASS. Owner reports 8/8 normal functional checks PASS
at 2 GiB. Subsequent installation transcript confirms pnputil success, healthy PnP and
candidate SYS on disk at 2 GiB, but immediate CIM query still showed oem100.
Current readback with 8 GiB confirms oem115.inf / 0.2026.1201.1 and exact
candidate SYS. The loaded image at the earlier 2 GiB test is not independently
established.

Current technical decisions, test identities and blockers:
[RAM/DMA compatibility](oem100-ram-dma-compatibility.md).
Candidate 1 preparation PASS on the owner system with 2 GiB installed.
Frozen source fff6801, CI run 46752263459, version 0.2026.1201.1.
Signed SYS SHA-256:
048B76AD012E0E9F4F4410B7FB76BA0ABE5FC618015767210FEA09078D5DA1A6. Owner authorized the ordinary 2 GiB test and reports PASS. The owner has already changed RAM to 8 GiB; passive current identity
readback PASS. Owner reports M5 FAIL. Stop active testing, preserve candidate and available
private traces. First investigate the failing transfer's mapping/launch/retirement
stage; no speculative register or DMA limit changes. See canonical DMA
compatibility document for the precise premise and risks.

Public test-only pre-release: https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/releases/tag/test-oem100-ram-dma32-0.2026.1201.1

Diagnostic-only increment after M5 FAIL: 0fe524c adds DMA-DIAG messages
without changing transfer logic. Owner's trace-captures listing contains
only September files; current kernel evidence unavailable there. Offline
review PASS: 46766254700 (WDK, both modes, zero warnings/errors),
46766254708 (all five host/source jobs). Diagnostic-only candidate 2 unsigned pre-release published; local signing,
installation and separately approved first-error capture pending.

Candidate 2 diagnostic-only: 0.2026.1202.2, source 0fe524c, build
46771713975, release verification 46771978790. Exact ZIP SHA-256
5BA9907CF3565809F3FF06BEFC47CFDB0C2721EB20A7E1FD611F716F24CB883A.
https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/releases/tag/test-oem100-ram-dma32-0.2026.1202.2
