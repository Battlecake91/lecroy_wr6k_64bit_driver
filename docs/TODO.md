# Development TODO

This file tracks unfinished work and deferred features. The current, verified capabilities are summarized in the [README](../README.md); durable reverse-engineering evidence belongs in the [architecture](legacy-driver-architecture.md), [coverage audit](legacy-executable-code-coverage.md) and other canonical technical docs. Entries here are not claims of implemented functionality.

## Only active milestone: prototype recovery

The [mandatory development contract](prototype-development-contract.md)
and [recovery ledger](prototype-recovery-ledger.md) supersede the old
implementation order. The backlog below is deferred; none of it authorizes
a new implementation or live test.

- [ ] Identify and freeze the exact last functionally accepted September
  driver/include tree (preferred reference `27fcb8c50ed7fb6a8dedc82800ffe382da17f689`)
  and correlate archived build/install evidence.
- [ ] Compare that source with the November experimental tree by relevant
  behavior and ownership boundaries; document minimal necessary changes,
  safety dependencies, regressions and evidence.
- [ ] Present the selective integration plan and milestone acceptance
  matrix for owner review before changing driver source.
- [ ] On approval, implement on a separate baseline-derived branch;
  preserve the functional reference and experimental branch.
- [ ] After offline review and fresh owner authorization, qualify the
  combined milestone against a known signal and all applicable historical
  functions, including relay behavior. Stop on regression.

## Deferred compatibility backlog (historical plans, not current instructions)


- [ ] **Qualify suspend/resume separately.** Determine the WDM power-policy
  owner, trace system/device SET_POWER ordering, then qualify PCI decode,
  vendor context and IRQ/DMA admission after D0. See the
  [power-management workstream](power-pnp-dma-lifetime.md#separate-power-management-workstream).
- [ ] **Qualify the observed 128-byte family-2 opcode-`0x03` variant offline.**
  The current exact-shape gate accepts the 130-byte form and rejects the
  128-byte form before transport. Verify the shorter record against the
  original sender, add only the bounded second shape to the shared planner,
  and preserve the existing fetch timeout, output framing and DMA gates.
  See the [first measured transport incompatibility](handoffs/batch-33-xstream-com-timeout-causality.md#first-measured-transport-incompatibility).
- [ ] **Qualify the first deliberate acquisition.** The last GUI exited
  before Stop and C1 could be confirmed. Once the transport blocker is
  addressed and a new run is separately approved, establish the GUI baseline
  and correlate one Single action against the pending query, IRQ/DPC and
  DMA evidence. Keep the FDO launch count unmeasured.

- [ ] **Restore repeatable waveform acquisition.** Verify a displayed C1
  waveform against a known physical input. If startup reaches the one-launch
  limit, qualify successive matched completions and mapping retirements with
  a separately approved bounded candidate before selecting regular serialized
  admission. Preserve quarantine and investigate MTT once startup actually
  reaches that request. See [DMA architecture](dma-architecture.md#readiness-for-repeated-xstream-mam-transfers).

- [ ] **Establish recoverable Verifier readiness.** Create and boot-test
  official Windows 10 x64 UEFI recovery media; copy the hash-verified rollback,
  certificate and evidence set to positively identified off-C: storage; create
  and restore-test an EFI+Windows system image; separately authorize and verify
  the kernel-dump policy; and rehearse Safe Mode/offline `verifier /reset`
  recovery. The current single-disk C:-only state blocks Verifier. See
  [recovery and backup readiness](recovery-and-backup.md).

- [ ] **P0: complete live STOP/SURPRISE_REMOVE/REMOVE and failed-START proof.** The active path closes IOCTL admission, drains synchronous requests, disconnects IRQ, flushes DPCs, cancels the waited timer and releases normal transfers before BAR teardown. AddDevice publishes one independently allocated, PDO-referencing lifetime wrapper/parent without starting staged DMA; duplicate publication/retention is rejected, REMOVE unpublishes after remove-lock rundown, clean owners are freed and unknown-active legacy transfers commit to independent ownership before parent notification. Software fault injection covers allocation rollback, notification failure/REMOVE overlap, repeated transitions, IRP/remove-lock forwarding and generation-checked completion versus teardown. A queued MAM request now rechecks terminal DMA failure after serialization and before MMIO. Still required: join every future staged borrowed MDL/request to that rundown, exclude unknown-active notification before irreversible active-mapping release, and validate malformed real PnP, power transitions and remove races under Driver Verifier on a recoverable target. No software-quiescence flag may be treated as DMA bus-idle. Evidence and staged plan: [DMA lifetime and timeout](dma-lifetime-and-timeout.md).
- [ ] **P0: qualify normal and abnormal post-GO lifetime.** The normal matching
  IRQ/DPC/cleanup path now retires the per-call mapping and permits repeats;
  timeout and every uncertain post-GO state remain irreversible quarantine.
  Run the bounded first experiment, then qualify cancellation, CLOSE, PnP and
  power separately before XStream. An external PCI analyzer is useful evidence
  but is not a prerequisite for the first isolated development transfer.
- [ ] **P1: restore lifecycle and ABI parity.** Add PnP/power state transitions and MAM/IRQ cache restoration; file/process CLEANUP ownership; coherent INTEN/ERRM/SPICTL register shadows and cached type-2 readback; CFDC2180 pending-event replay. Then address missing CFDC2110 opcodes and multi-channel acquisition. Dallas WRITE and serial FPGA programming remain required but hardware-gated until safe isolated validation. See [gap audit](legacy-x86-x64-gap-audit.md).

- [ ] **Compare original WDM lifetime/dispatch semantics against the native x64 implementation.** The static original-driver audit now establishes **527** internal functions and **28** exact `IRP_MJ` dispatch slots: `CREATE=0x10E3A`, `CLOSE=0x10EAF`, `CLEANUP=0x10F30`, `READ/WRITE=0x118E4`, `DEVICE_CONTROL=0x11018`, `POWER=0x1B096`, `SYSTEM_CONTROL=0x10CEA`, `PNP=0x1A6EA`; the remaining 19 majors use `0x10C18` (STATUS_NOT_IMPLEMENTED). Align actual IRP ownership, queued cancel/completion, PnP/power transitions and unknown-IOCTL hardening with the new reference [architecture](legacy-driver-architecture.md). Review the exact PnP/power minor policy flags and the three 32-byte hardware helper records when necessary. This is a documentation/ABI comparison task before any source changes or hardware regression.

- [x] **Prove real original user-mode `0x0022303C` ABI:** owner used original KernelPCIRegisters page and wrote the same displayed `TxCount` value. Trace `legacy_xstream_trace_setregister_3.jsonl` contains one successful 266-byte SetOneRegister request: DWORD +0x101 = index 2, DWORD +0x106 = value 2, all metadata/name/BAR/type fields zero. This conclusively resolves query physical-offset vs setter table-index semantics. Matching literal exists in private `lecaladdinhwaccesspcisvr.dll` file offset 0x2001C; local VA `push 0x0022303C` = 0x10020C1B, next call -> 0x1001D8B8. Do not commit vendor binary. See [runtime trace](runtime-trace.md) and [write ABI](original-register-list-and-write-abi.md).
- [x] **Reverse the original user-mode SetOneRegister producer and stage hardened native `0x0022303C`:** the private DLL analysis is documented in `kernel-pci-register-setter-usermode.md`. Native source now defines `LECS65_IOCTL_SET_ONE_REGISTER`, accepts exactly 266 input bytes with zero output, reads index at `+0x101` and value at `+0x106`, rejects index `>= 43`, resolves only through `g_LecLegacyRegisterList`, preserves Information=0 and keeps existing INTEN/ERRM/SPICTL shadows coherent. This is source-only as of 2026-10-01: no Windows build/sign/load or scope write yet. First eventual live test must read the current value and write exactly that same freshly read value back.


- [x] **Implement native `lecwatch` live IOCTL monitor in source:** `tools/lecwatch/lecwatch.c` consumes only the existing private `DEBUG_GET_TRACE` ring and adds recent-activity indicators, live log, semantic/CFDC2110 decoding, Hide known, idle-baseline suppression, QPC markers/action windows, sequence-gap detection and Dallas-redacted JSONL export. Build helper: `scripts/build-lecwatch.ps1`. No kernel change or hardware-control IOCTLs were added. **Runtime verification remains open:** first MSVC x64 build and real-scope live connection/interaction test have not yet been reported. See [live monitor design](live-ioctl-monitor-design.md).
- [ ] **Runtime-verify `lecwatch` on the x64 scope:** build with MSVC, launch alongside normal XStream, confirm the private trace connection, verify that LEDs/log react to one harmless XStream control change, exercise Hide known + 5-second idle baseline + marker/action window, save one redacted session, and check the dropped-record counter. No driver reload is required for this tool-only test.

- [x] **Validate newly implemented read-only `0x00223044`:** owner-reported real-scope `lecdiag start-register` PASS on 2026-09-29. Legacy four-byte START/FVER returned `0x00000002`, and an independent generic register read of BAR0+0x000 also returned `0x00000002`. The earlier non-elevated signed-load attempt / `ERROR_INVALID_FUNCTION` result is superseded for this IOCTL. Detailed successful build/install logs were not supplied. The immediate post-change XStream/AP015 regression was subsequently owner-reported working (see next completed item).
- [x] **Immediate post-`0x00223044` XStream regression:** after successful physical register comparison, the owner replied `Ja klappt soweit alles` to the existing acquisition/control/AP015 checklist. No observed regression in the exercised baseline; not an instrumented full test matrix.
- [x] **Update original/x64 top-level coverage inventory:** 27 original dispatch values identified, **25 now have native x64 cases**, including the deliberately gated `0xCFDD219F`. Two absent cases remain: `0x00223088` Dallas WRITE and `0xCFDC2130` serial FPGA/GPIO writer. `0x0022303C` SetOneRegister is staged in source but not yet Windows-built or hardware-verified. The newest `CFDC2400` case has passed its owner-reported on-scope zero-mask positive ABI diagnostic; its post-change XStream regression remains open. `0xCFDC2194` was source-implemented, Windows-built, test-signed/installed and passed its idle 29-byte hardware diagnostic on 2026-09-30; the subsequent owner-reported XStream regression found no malfunction; nonzero ERRS ISR capture remains untested. See [IOCTL map](ioctl-map.md).
- [x] **Find the original `0xCFDC2194` status producer:** the owner's 2026-09-30 Ghidra run proved original ISR `FUN_000108D6` writes `OR DWORD [main+0x134A]` at 0x10958 and `OR BYTE [main+0x134D],0x80` at 0x10A67. Original `FUN_00012BAE` uses the equivalent `hardware-subobject+0x116A`. The source-level relationship is established; no invented zero-stub.
- [x] **Stage native `0xCFDC2194` handler in source:** added ISR ERRS latch/CLRERR/ERRS acknowledgment and one-microsecond reassertion check; original 29-byte read-and-clear, `lecdiag error-status`, and corrected `CFDC2190` input type/ERRM inversion semantics. Subsequently built/installed and its idle 29-byte diagnostic passed on real hardware; nonzero ISR status capture remains unverified.
- [x] **Build, sign/load and validate the idle positive ABI of new `CFDC2194`:** owner supplied actual 2026-09-30 00:23 local `build-sign-load-driver.ps1` transcript: x64 Debug build 0 warnings/0 errors; x64 lecdiag built; SYS/CAT signed; Inf2Cat 0 errors/0 warnings; installed `oem99.inf`; device restarted; driver build=1002 and PCI passive read passed. With XStream closed, `lecdiag error-status` returned `0x00000000` and `PASS: original 29-byte response layout verified.` This does not test nonzero ERRS ISR capture or status bit 31.
- [x] **Post-`CFDC2194`/corrected `CFDC2190` practical XStream regression:** after the successful 2026-09-30 signed install and idle `lecdiag error-status` PASS, the owner responded to the waveform/control/two-channel/AP015 regression checklist: *"Ich finde keine Fehlfunktionen."* No malfunction observed in the exercised current XStream workflow. This is an owner-confirmed practical baseline, not individually instrumented or exhaustive proof of every listed mode.
- [ ] **Non-destructive coverage for actual nonzero `CFDC2194` status:** source-proven original ISR accumulates BAR0 ERRS and marks persistent reassertion via bit 31, but the hardware's successful idle diagnostic returned `0x00000000`; a naturally occurring nonzero source and read-and-clear during ordinary usage remain unverified. Do not inject errors on the sole working scope, run consuming `lecdiag error-status` concurrently with XStream, or disturb its licensed DS2433.

- [x] **Recover original `0xCFDC2400` input and callback semantics:** requires exactly a non-null four-byte input; original callback at `LAB_00012EC2` atomically/synchronously ORs caller mask into software IRQ pending bitmap `DAT_0001CE10`, without direct BAR access. This is proved by already-exported `raw_12ec2.asm.txt`.
- [x] **Resolve original CFDC2400 derived-subobject vtable and complete behavior:** owner PC Ghidra export commit `b7b31c8b...` confirms active vtable `0x1C62C` slot `+0x24` at `0x1C650` contains `0x114F2`, NOT base no-op `0x104A0`. The `0x114F2` thunk adjusts receiver by `-0x1E0`, calls original DPC dispatcher `FUN_00011390` directly, and returns `RET 0x8`, explaining the earlier two-argument ABI. Original full operation: synchronized pending-mask OR and **immediate/synchronous DPC processing**. See [focused source evidence](cfdc2400-software-pending-investigation.md).
- [x] **Stage native `CFDC2400` implementation in source:** add constant, exact non-null four-byte request, software pending-mask atomic OR, synchronous reuse of existing x64 DPC core at `DISPATCH_LEVEL` with IRQL restoration, success with Information=0. This is **source-only**. No extra MMIO, speculative DPC enqueue or artificial interrupt source.
- [x] **`CFDC2400` zero-mask positive ABI on actual x64 PCI scope (2026-09-30):** owner supplied `lecdiag raw-ioctl 0xCFDC2400 00000000 0` output with successfully opened PCI 1570:0005 device interface, `IOCTL 0xCFDC2400 succeeded: input=4 output-capacity=0 returned=0` and empty `Output:`. The new case is recognized in the installed driver. Full separate build/sign/install transcript was not supplied in this turn; do not invent build warnings, package ID or unrelated test results. A zero request still runs the existing DPC dispatcher, matching the original. See [focused evidence](cfdc2400-software-pending-investigation.md).
- [x] **Grouped scope-safe ABI batch owner-reported PASS (2026-09-30):** the owner ran `scripts/test-safe-ioctl-batch.ps1` on the real x64 scope and supplied final output `SAFE ABI BATCH: 9/9 passed; 0 failed.` / `All requested safe ABI checks passed.` Nine selected low-impact checks cover driver build, PCI, START/FVER, two CFDC2400 zero-mask output-capacity forms, CFDC2400 3/5-byte input rejection and CFDC2194 28/30-byte output-size rejection. During expected negative tests, Windows PowerShell 5.1 also displayed a misleading `NativeCommandError` at native `2>&1 | Out-String` capture; this did not alter the reported test verdict. The harness has since been fixed (separate temporary stdout/stderr redirection with `Start-Process`); **the fixed harness has not yet been rerun**. No driver changes. See [batch and harness note](safe-abi-batch-and-missing-ioctls-2026-09-30.md).
- [x] **Complete three static Ghidra batches for original remaining write IOCTLs (through `00eb49d`, 2026-09-30):** two-array `CKeRegisterList` architecture, `FUN_00012184` pointer-array allocation/copy/free, `FUN_000121FA` independent 266-byte record-array growth, and all intended **43 original register indices (6 transport + 15 common + 22 START-conditional)** are now reconstructed and independently match the existing native `g_LecLegacyRegisterList[43]`. **Critical input/output ABI mismatch:** list query serializes physical BAR offset at record+0x101, but original `0x0022303C` setter interprets incoming +0x101 as an UNCHECKED table index; +0x106 is write value. Do not echo a read record into the setter. Original `CFDC2130` serial programming writes BAR1 GPIODAT 0xE000 field once per input byte; `FUN_000120DC` clears bit 16 of the same DWORD before transfer paths `FUN_00012D6A`/`FUN_00012F30`. No arbitrary live write testing. Full findings and the 43-row map: [original list and write ABI](original-register-list-and-write-abi.md).
- [ ] **DEFERRED milestone-based post-`CFDC2400` XStream/AP015 practical regression:** per explicit owner preference (2026-09-30), first complete the grouped safe ABI batch and gather useful further development; then perform ONE full XStream regression for the combined milestone, not after each tiny source change. When ready, check live waveforms, amplitude/frequency, V/div/timebase, coupling/bandwidth, trigger, two channels/10 GS/s where practical, preattached AP015 recognition, physical unplug/replug and unlocked-jaw indication. Observe for anomalous startup/IRQ/event behavior after immediate DPC processing change. Do not inject nonzero synthetic pending bits or consume `lecdiag error-status` while XStream is running.
- [x] **Close the original `0x0022303C` caller/ABI decision gate:** owner captured the first real original-x86 call from `Service -> Development -> AladdinAcqBoard -> KernelPCIRegisters` after writing back the unchanged TxCount value. Exact request: 266 bytes, all zero except DWORD `+0x101 = 2` (register-list INDEX) and DWORD `+0x106 = 2` (desired value), STATUS_SUCCESS/Information=0. Immediately preceding `0x00223040` read proves index 2 = TxCount, BAR1+0x408, current value 2. Static analysis of the unique `0x0022303C` literal in private `lecaladdinhwaccesspcisvr.dll` independently proves the GUI zeroes 0x10A bytes, copies selected `RegisterList` CVar to +0x101, requested `PCIRegister` value to +0x106, then sends the IOCTL. The original offset/index ambiguity is now resolved. **Implementation status:** the hardened native handler is now staged in source with exact 266-byte input, zero output, index `< 43`, resolution only through `g_LecLegacyRegisterList`, Information=0, and explicit rejection of physical-offset misuse. Windows build/sign/load and same-value hardware validation remain pending. Runtime/static details: [original write ABI](original-register-list-and-write-abi.md) and [runtime trace](runtime-trace.md).
- [ ] Runtime-validate any future multi-channel `0xCFDC2138` implementation before enabling it. Static reconstruction is now complete for the variable request parser and MAM programming path: `BAR1+0x40 MAMDAT`, `+0x44 MAMPGO`, `+0x60 MAMSEQ`, `+0x64 MAMRGO`; five MAMDAT slots are emitted per channel, MAMSEQ uses bits 24:16 for the zero-based index, bit 6 for final-entry, and bits 5:0 for channel ID. Only the one-channel form has real-scope runtime evidence, so arbitrary multi-channel forms remain gated. Remaining `0xCFDC2110` work is domain-level naming rather than transport/mechanism discovery. See [reverse-engineering workflow](reverse-engineering-workflow.md).
- [ ] Continue **broader** regression testing of untested XStream configurations and acquisition variants. The immediate post-`0x00223044` baseline check has already been confirmed working. Preserve the proven PCI, IRQ, DMA and AP015 paths.
- [ ] Complete and validate the remaining legacy IOCTL and acquisition variants. In particular, keep `0xCFDD219F` (WOW64-sensitive `METHOD_NEITHER`) and unobserved transfer forms gated until their memory and DMA semantics are proven.
- [ ] Investigate any remaining differences in AP015 calibration/control replies where physical behavior has not yet been independently verified. Normal probe identification, hotplug and the open-jaw warning are already working.
- [ ] Port the native DS2433 `WRITE_DALLAS_MEMORY` (`0x00223088`) using the recovered x86 handler `FUN_00011f54` and helpers `FUN_00016d90` / `FUN_00016f2c`. Validate the real scratchpad/write/copy/readback sequence first on a disposable DS2433, including error handling and post-power-cycle verification. Do not return fabricated success or experiment with the sole licensed chip.
- [ ] Add a private backup container that binds the complete eight-byte Dallas ROM ID (including CRC8) to the 512-byte memory image and an integrity checksum; retain raw 512-byte `.bin` import/export for compatibility.

## Release certification goal

- [ ] **Reach HLK readiness before purchasing the EV certificate:** set up a local
  HLK/VHLK controller and use the real WaveRunner PCI system as the test client.
  Run the applicable device/driver tests, record the selected test matrix and fix or
  explicitly justify every failure that blocks a production submission.
- [ ] **Establish the Microsoft Hardware Developer Program identity:** once local HLK
  readiness is credible, obtain the required EV code-signing certificate and enroll
  the project owner in the Hardware Dev Center.
- [ ] **Produce a WHCP submission package:** generate a clean release build, complete
  the required HLK runs for the supported target configuration(s), create the signed
  HLK package and submit it through the Windows Hardware Compatibility Program.
- [ ] **Final release goal: WHQL/WHCP-certified driver:** publish a Microsoft-signed
  production package that installs on supported Windows systems without test-signing
  mode. Preserve the exact tested driver/package sources and certification evidence so
  releases remain reproducible.

This certification track is a first-class project objective. Attestation/test signing
may still be useful during development, but it is not considered the final release
state.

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
