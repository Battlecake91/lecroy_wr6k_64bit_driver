# Development TODO

This file tracks unfinished work and deferred features. The current, verified capabilities are summarized in the [README](../README.md); detailed historical evidence belongs in the technical docs and [engineering handoff](next-chat-handoff.md). Entries here are not claims of implemented functionality.

## Open blockers after the 8 GiB regression

Evidence for all items: [RAM/DMA compatibility](oem100-ram-dma-compatibility.md).

- [x] **DMA memory model.** Approved, implemented and tested on 2026-12-30 with a
  driver-owned 16 MiB pool (`7cdfff8`, branch
  `feature/common-buffer-pool-20261230`). The 3,334,144-byte request
  completes with 8 GiB.
- [ ] **Qualify the pool package further.** Voltage against a
  second instrument (within 3 % of the calibration output), power-off start, Driver
  Verifier, MTT and the 2 GiB comparison. All 13 offline tests are in a CI workflow
  (`31c4d59`), which passed on GitHub for that commit (run 52935474964, 2026-12-31). The endurance run of 2026-12-31 passed 113 of 116 cycles with 16.9
  million recorded requests and none failed. In the other three the live view paused
  beside a background download that used the processor.
- [x] **Roll-mode control commands.** CFDC2110 family 0 opcode `0x91` and family 1
  opcode `0xA0` are implemented and work on the scope (`2ae5773`, same
  branch).
- [x] **Roll-mode sample readout.** `0xCFDD219F` is implemented for the observed
  one-channel form and works on the scope from 0.25 s/div to 1000 s/div (`54dbae0`,
  same branch).
- [x] **Separate capacity check from synchronous allocation failure.** Measured on
  2026-12-30: 512 map registers are available, the failing request needs 814 or
  815. The capacity check rejects it.
- [ ] **Qualify the remaining rejected CFDC2110 requests.** The current
  `Last Error : 1` failures are the two roll-mode requests above. Still open are the
  130-byte and 128-byte family-2 opcode-`0x03` forms, which candidates 1 and 2 do
  not admit. Do not relax the gate generically.
- [x] **Resolve process exit after quarantine.** The pool version keeps no user pages
  locked. Covered by source and offline tests, not by a DMA fault on the scope.
- [ ] **Work through the [review findings](driver-review-2026-12-30.md).** Suggested
  order: the remaining lifetime items. Fixed: device access (R3, R7) in `354a847`,
  completion bit before GO and bounded waits (R4, R9) in `012e0a9`,
  interrupt mask on stop and transfer ownership (R8, R10, R11) in `b183332`,
  completion together with a board error (R5) in `7e5271e`,
  installation script, stack checks and the mask on shutdown (R13, R14) in `0ad3ffc`,
  `448903a` and `c151d4b`. sleep (R17) in `aacc607`, `59d2532`,
  `9e89027` and `09af194`.
- [x] **Fix the power policy of the ScreenCoder touch driver.** Version 1.0.0.2 (`2cf63e7`).
- [x] **Repeat the sleep test.** 0.2026.1231.4 (`09af194`) passed twice with XStream measuring.
- [ ] **Install `7f76b4d` (0.2026.1231.5) and test sleep with and without XStream.** Without
  XStream, 0.2026.1231.4 waits 30 s before it sleeps. Also check that the timer wakes on time.
- [ ] **Merge the native XStream suite** (T2, T4). `test-xstream-native.vbs` detects
  failed and stale acquisitions. Then retire or port `test-xstream-e2e.ps1` and
  connect the new suite to `test-driver.ps1`.

## Active compatibility work

- [x] **Validate newly implemented read-only `0x00223044`:** owner-reported real-scope `lecdiag start-register` PASS on 2026-09-29. Legacy four-byte START/FVER returned `0x00000002`, and an independent generic register read of BAR0+0x000 also returned `0x00000002`. The earlier non-elevated signed-load attempt / `ERROR_INVALID_FUNCTION` result is superseded for this IOCTL. Detailed successful build/install logs were not supplied. The immediate post-change XStream/AP015 regression was subsequently owner-reported working (see next completed item).
- [x] **Immediate post-`0x00223044` XStream regression:** after successful physical register comparison, the owner replied `Ja klappt soweit alles` to the existing acquisition/control/AP015 checklist. No observed regression in the exercised baseline; not an instrumented full test matrix.
- [x] **Update original/x64 top-level coverage inventory:** 27 original dispatch values identified, **24 represented in native x64 source**, including `0xCFDD219F` (gated on this branch, implemented on `feature/common-buffer-pool-20261230` in `54dbae0`). Three absent cases remain: `0x0022303C`, `0x00223088`, `0xCFDC2130`. The newest `CFDC2400` case is only source-staged, NOT Windows-built or hardware-tested. `0xCFDC2194` was source-implemented, Windows-built, test-signed/installed and passed its idle 29-byte hardware diagnostic on 2026-09-30; the subsequent owner-reported XStream regression found no malfunction; nonzero ERRS ISR capture remains untested. See [IOCTL map](ioctl-map.md).
- [x] **Find the original `0xCFDC2194` status producer:** the owner's 2026-09-30 Ghidra run proved original ISR `FUN_000108D6` writes `OR DWORD [main+0x134A]` at 0x10958 and `OR BYTE [main+0x134D],0x80` at 0x10A67. Original `FUN_00012BAE` uses the equivalent `hardware-subobject+0x116A`. The source-level relationship is established; no invented zero-stub.
- [x] **Stage native `0xCFDC2194` handler in source:** added ISR ERRS latch/CLRERR/ERRS acknowledgment and one-microsecond reassertion check; original 29-byte read-and-clear, `lecdiag error-status`, and corrected `CFDC2190` input type/ERRM inversion semantics. Subsequently built/installed and its idle 29-byte diagnostic passed on real hardware; nonzero ISR status capture remains unverified.
- [x] **Build, sign/load and validate the idle positive ABI of new `CFDC2194`:** owner supplied actual 2026-09-30 00:23 local `build-sign-load-driver.ps1` transcript: x64 Debug build 0 warnings/0 errors; x64 lecdiag built; SYS/CAT signed; Inf2Cat 0 errors/0 warnings; installed `oem99.inf`; device restarted; driver build=1002 and PCI passive read passed. With XStream closed, `lecdiag error-status` returned `0x00000000` and `PASS: original 29-byte response layout verified.` This does not test nonzero ERRS ISR capture or status bit 31.
- [x] **Post-`CFDC2194`/corrected `CFDC2190` practical XStream regression:** after the successful 2026-09-30 signed install and idle `lecdiag error-status` PASS, the owner responded to the waveform/control/two-channel/AP015 regression checklist: *"Ich finde keine Fehlfunktionen."* No malfunction observed in the exercised current XStream workflow. This is an owner-confirmed practical baseline, not individually instrumented or exhaustive proof of every listed mode.
- [ ] **Non-destructive coverage for actual nonzero `CFDC2194` status:** source-proven original ISR accumulates BAR0 ERRS and marks persistent reassertion via bit 31, but the hardware's successful idle diagnostic returned `0x00000000`; a naturally occurring nonzero source and read-and-clear during ordinary usage remain unverified. Do not inject errors on the sole working scope, run consuming `lecdiag error-status` concurrently with XStream, or disturb its licensed DS2433.

- [x] **Recover original `0xCFDC2400` input and callback semantics:** requires exactly a non-null four-byte input; original callback at `LAB_00012EC2` atomically/synchronously ORs caller mask into software IRQ pending bitmap `DAT_0001CE10`, without direct BAR access. This is proved by already-exported `raw_12ec2.asm.txt`.
- [x] **Resolve original CFDC2400 derived-subobject vtable and complete behavior:** owner PC Ghidra export commit `b7b31c8b...` confirms active vtable `0x1C62C` slot `+0x24` at `0x1C650` contains `0x114F2`, NOT base no-op `0x104A0`. The `0x114F2` thunk adjusts receiver by `-0x1E0`, calls original DPC dispatcher `FUN_00011390` directly, and returns `RET 0x8`, explaining the earlier two-argument ABI. Original full operation: synchronized pending-mask OR and **immediate/synchronous DPC processing**. See [focused source evidence](cfdc2400-software-pending-investigation.md).
- [x] **Stage native `CFDC2400` implementation in source:** add constant, exact non-null four-byte request, software pending-mask atomic OR, synchronous reuse of existing x64 DPC core at `DISPATCH_LEVEL` with IRQL restoration, success with Information=0. This is **source-only**. No extra MMIO, speculative DPC enqueue or artificial interrupt source.
- [ ] **Build, sign/load and validate new `CFDC2400` on the real x64 scope:** FIRST run build-only `build-driver.ps1 -BuildLecdiag` with XStream closed. After successful build and known-good recovery, use elevated `build-sign-load-driver.ps1`. Before starting XStream, run **only zero-mask** `lecdiag raw-ioctl 0xCFDC2400 00000000 0` (expects 4 input bytes and 0 output), then perform the standard live waveform/control/two-channel/AP015 regression. Do not synthesize nonzero interrupt sources on the only working device. Hardware outcome pending.
- [ ] Analyze other remaining original hardware-writing handlers before porting: `0x0022303C` (`FUN_00012CAC` -> `FUN_0001259A` register write) and `0xCFDC2130` (`FUN_00011CFF` serial-trigger FPGA programming). Establish input bounds, call frequency, hardware effect and appropriate test isolation first.
- [ ] Differentiate complete original driver semantics from partial x64 coverage for nested `0xCFDC2110` subcommands and unobserved `0xCFDC2138` transfer shapes; compare redacted original x86 and native x64 runtime behavior where meaningful.
- [ ] Continue **broader** regression testing of untested XStream configurations and acquisition variants. The immediate post-`0x00223044` baseline check has already been confirmed working. Preserve the proven PCI, IRQ, DMA and AP015 paths.
- [ ] Complete and validate the remaining legacy IOCTL and acquisition variants. `0xCFDD219F` works in its observed one-channel form. Keep unobserved transfer forms, including multi-channel requests, gated until their memory and DMA semantics are proven.
- [ ] Investigate any remaining differences in AP015 calibration/control replies where physical behavior has not yet been independently verified. Normal probe identification, hotplug and the open-jaw warning are already working.
- [ ] Port the native DS2433 `WRITE_DALLAS_MEMORY` (`0x00223088`) using the recovered x86 handler `FUN_00011f54` and helpers `FUN_00016d90` / `FUN_00016f2c`. Validate the real scratchpad/write/copy/readback sequence first on a disposable DS2433, including error handling and post-power-cycle verification. Do not return fabricated success or experiment with the sole licensed chip.
- [ ] Add a private backup container that binds the complete eight-byte Dallas ROM ID (including CRC8) to the 512-byte memory image and an integrity checksum; retain raw 512-byte `.bin` import/export for compatibility.

## Planned maintenance tooling

- [ ] Extend the existing read-only `lecdiag dallas-backup` workflow with offline image verification and a guarded, independently tested restore path once physical writing is proven.
- [ ] Develop a standalone Windows Dallas maintenance manager for status, private backup, compare and eventual verified recovery. An optional native x64 Device Manager `Dallas EEPROM` property page may launch it; evaluate INF/catalog/signing changes before packaging.
- [ ] Ensure exported diagnostics do not expose real license contents or unique hardware identifiers unnecessarily; old raw startup traces must remain private.

## Deferred: virtual Dallas recovery

> **Deliberately postponed as of 2026-09-29.** Do not treat this as the next implementation task or disconnect the working chip to start testing it.

- [ ] Evaluate a clearly identified virtual Dallas mode for an original-chip failure or replacement: a private, authenticated copy of the factory eight-byte ROM identity and the matching 512-byte memory image, with a separate coherent virtual write/shadow policy.
- [ ] Establish whether the PCI FPGA or any pre-IOCTL initialization depends directly on a physically responding DS2433. Software substitution at the host IOCTL boundary might not be sufficient.
- [ ] If implemented later, first validate virtual ID/read behavior with the original physical chip still attached. Only consider a reversible, powered-off and electrically verified `ID_DATA` isolation experiment afterward.
- [ ] Verify whether and how XStream binds its license records to the Dallas factory ROM identity. A new DS2433 has a different immutable ROM serial even if the writable memory is copied; universal license invalidation on replacement has **not** yet been proven.

Technical background: [Dallas recovery/UI design](dallas-device-manager-recovery-design.md), [Dallas test plan](dallas-license-memory-test-plan.md), [hardware map](pci-card-acquisition-board-topology.md).
