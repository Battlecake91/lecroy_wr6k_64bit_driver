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
| M5 practical 8 GiB | FAIL: initial signal acquisition works, timebase change followed by repeated 3,334,144-byte MAM transfer failures and communication/arm errors. The transfer failures are STATUS_INSUFFICIENT_RESOURCES before GO (HAL map registers); the communication errors are a separate failure in roll mode |
| M5 with driver-owned buffer pool (2026-12-30) | PASS for real-time sampling on 0.2026.1230.2 (`7cdfff8`, `feature/common-buffer-pool-20261230`): 3,334,144-byte and larger transfers complete. Roll mode PASS since 0.2026.1230.4 (`54dbae0`) |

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

## Recheck on the scope (2026-12-30)

Installed: oem115.inf / 0.2026.1201.1, SYS hash equal to candidate 1, device
started, 8 GiB, test-signing on, Driver Verifier off, XStream closed. The exact
oem100 SYS remains in the Driver Store. The SYS file was written on 2026-12-01 and
the system was booted on 2026-12-30, so the loaded driver is taken to be this file;
the loaded image itself was not read. This describes the state before the pool
packages were installed at 13:23 and 13:27.

**Safe hardware batch on candidate 1: 11/11 PASS** (12:05, owner approved,
`scripts/test-driver.ps1 -Mode Hardware` and `lecdiag` from `main` 8158c71, XStream
closed). The device was still started afterwards. The batch covers identity, BAR
mapping and IOCTL length checks. It does not start DMA, so it says nothing about
the 8 GiB failure. The consuming error-status check and all XStream tests were
not run.

Candidate 2: prepared and signed by the owner, not installed. Signatures and
catalog membership verified on 2026-12-30. INF equal to the published hash.
Signed SYS 544F6AB5A298DA36BE3F69D20F48A2A0F52C6D26047FBE142E8B36C36572981E,
CAT F6AA543DFD5108503A1AF8271B159A258F1884BBA10E110FA1BA904E4CA79351. The oem100
rollback copy next to it matches all three reference hashes.

A live restart of the device produces Kernel-PnP event 411 with problem 0x15
(being removed). All 36 device restarts in `setupapi.dev.log` were nevertheless
verified by Windows, so this event alone is not a start failure.

| Revision | Build (VS 2022, WDK 10.0.28000.0) | Offline tests |
| --- | --- | --- |
| feature 5b8280c | Release x64, retirement mode 1: PASS | layout 17/17, mapping 94/94, completion suite PASS, interleavings 2/2, races 5000/5000, integration source checks PASS |
| analysis 6bff97f | Debug x64: 0 warnings, 0 errors | source contracts 43/43, compiled suites 289/289, Python models 374 collected, 159 PASS, 215 SKIP |
| main 8158c71 | Debug x64: 2 linker warnings (LNK4075), 0 errors | source contracts 10/10 |

The 215 skips need private FPGA and C166 inputs that are not on this host.

Review findings with severity, location and status:
[driver and test review](driver-review-2026-12-30.md). Since 2026-09-30
`test-driver.ps1` has silently skipped its expected-value checks (T1).

**M5 cause confirmed:** the HAL grants 512 map registers, the failing request needs
814 or 815. Measured at 13:11 with one restart of the idle card under a kernel
capture, candidate 1, device healthy afterwards.

**Fix installed and tested:** oem117.inf / 0.2026.1230.2, source `7cdfff8` on the
branch `feature/common-buffer-pool-20261230`. DMA uses a driver-owned 16 MiB
pool. Hardware batch 11/11, sweep 24/24, native XStream suite 14 PASS, 0 FAIL,
3 SKIP. Candidate 1 (oem115.inf) and oem100 remain in the Driver Store.

**Installed now:** oem134.inf / 0.2027.101.2, source `148d202`. Since
2027-01-01 `main` (`b2501a8`) contains this driver, the pool driver included. The only driver
difference from 0.2026.1231.5 is `SetOneRegister` from `main`, which refuses the registers
that only the driver may program (R18). Hardware batch 11/11 before and after the native
suite, suite 21 PASS, 0 FAIL, 1 SKIP. `SetOneRegister` was not called on the scope. See
[merged driver](oem100-ram-dma-compatibility.md#merged-driver-2027-01-01).

**Driver Verifier passed on 2027-01-02** with the standard settings (`0x209BB`) for this package:
start of the PC, hardware batch 11/11 three times, three complete native suites, three reloads of
the card and normal use of XStream, no violation. A crash on 2027-01-01 came from switching the
verifier on without a restart, not from the driver. See
[Driver Verifier](oem100-ram-dma-compatibility.md#driver-verifier-2027-01-01-and-2027-01-02).

**Before that:** oem132.inf / 0.2026.1231.5, source `7f76b4d`. It adds sleep support
(R17). Hardware batch 11/11, native suite 21 PASS, 0 FAIL, 1 SKIP. **Sleep (S3) works**
with XStream measuring and with XStream closed: the card comes back by itself about 4 s after
the wake and XStream shows no error. XStream is then in trigger mode Stopped and measures again after
Auto is selected. Hibernation is switched off. The first sleep test crashed in the
ScreenCoder touch driver 1.0.0.1, which 1.0.0.2 (oem128.inf) replaces. See
[sleep test](oem100-ram-dma-compatibility.md#sleep-support-and-first-sleep-test-2026-12-31).

**Before that:** oem125.inf / 0.2026.1230.10, source `c151d4b`. It masks the board
interrupts on shutdown and is built with stack checks (R14). Hardware batch 11/11,
native suite 21 PASS, 0 FAIL, 1 SKIP, with the same results after a PC restart at 23:48.
Endurance run on 2026-12-31: 113 of 116 cycles good, 16.9 million recorded requests, none
failed. In the other three the live view paused beside a background download that used the
processor.

**Earlier:** oem124.inf / 0.2026.1230.9, source `7e5271e`. It delivers a transfer
that completes together with a board error, as the original does (R5), with the same
results. oem123.inf / 0.2026.1230.8, source `b183332`. It masks the board
interrupts on stop and binds registered transfers to their handle (R8, R10, R11), with
the same results. oem122.inf / 0.2026.1230.7, source `012e0a9`. It clears a stale
completion bit before GO and limits client wait times (R4, R9), with the same results.

**Earlier:** oem121.inf / 0.2026.1230.6, source `354a847`. It restricts who can
open the device and refuses raw register writes (R3, R7). Hardware batch 11/11, native
suite including roll mode and 12 M samples 17 PASS, 0 FAIL, 3 SKIP. A PC restart at
19:26 loaded the driver at boot, with the same results afterwards. With the scope's
calibration signal, 12 M sample and roll records show no missing or repeated data.
The voltage is within 3 % of the calibration output, once the probe had firm contact.

**Roll mode works:** 0.25 s/div to 1000 s/div, four channels, 4812 recorded readouts
without a failure. Fast acquisition works afterwards without restarting XStream.

`test-xstream-e2e.ps1` cannot pass on this XStream version because PowerShell does
not resolve its object model. The checks were run with the new
`tests/xstream/test-xstream-native.vbs` on the branch
`fix/test-driver-expected-params-20261230`.

Hashes, evidence, limits and rollback:
[RAM/DMA compatibility](oem100-ram-dma-compatibility.md).
