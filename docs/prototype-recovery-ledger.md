# September prototype recovery and evidence transfer ledger

Status: 2026-11-29. This is a recovery plan and evidence index, not an
approved patch list or a claim that current experimental code is production
ready. Apply [the mandatory development contract](prototype-development-contract.md).
The detailed source and runtime evidence remains in the linked canonical docs.

## Current functional reference (supersedes earlier candidate selection)

Next proposed work: [scoped RAM/DMA compatibility analysis](oem100-ram-dma-compatibility.md). No blanket implementation approval.

The owner reports that after physically restoring 2 GiB RAM, oem100.inf
works as before. This is the owner functional acceptance of the recovered
historical reference, not a feature-by-feature test matrix or DMA safety
qualification. Historical package version 0.2026.930.54, SYS SHA-256
4EB0BA4165F38D7FB9C539A2A0ACA060647D47BBBF3293DA99A7CFB5F583B687.
The archived package hashes were checked previously; independent postboot
installed SYS hash and PnP verification have not yet been supplied.
Both package selection and RAM configuration changed since the last
confirmed failing oem108/8 GiB state; do not claim a controlled single-variable
oem100 2-vs-8 GiB experiment or an exact 2 GiB failure boundary. Historical
source rejects PFNs beyond the 32-bit physical address range; this remains
a strong explanation to investigate, not a proven failing allocation.
Preserve the 2 GiB configuration and exact binary as the functional reference.
The old source pin 27fcb8c50ed7fb6a8dedc82800ffe382da17f689 predates the
CFDC2400 source changes. The later pre-build commit
2f21a53d92ca283c42e322f2fc661c67a986e855 (2026-09-29 22:50:34 UTC)
is a candidate for oem100 (built 22:54 UTC); exact source-to-binary mapping
requires further evidence. Do not equate the old pin with oem100, change
source branches, or start a patch without scope-specific owner approval.
The prior owner functional gate is satisfied; all remaining safety and
individual patch/live-test authorization requirements remain in force.
No code, builds, installations, RAM/BCD changes or new tests performed here.

## 1. Historical functional evidence and scope

- `769e9cb19768be19097de27deb2794d5eba4ebf9` (September 28):
  README records the first real waveforms (3,134 successful CFDC2138
  calls) and subsequent practical amplitude/frequency, vertical scale,
  coupling, bandwidth, timebase, trigger and 2-channel/10-GS/s regression.
- `0f7a122b958ff1f247dc06b85fa22ead5592647d` records the September 30
  signed CFDC2194 idle test; `27fcb8c50ed7fb6a8dedc82800ffe382da17f689`
  records the later owner-confirmed XStream practical PASS. GitHub comparison
  confirms six intervening commits with no driver/include file changes.
  The latter is the preferred source reference candidate, subject to
  confirming the actual installed binary/source identity from archived
  evidence. See [CFDC2194 investigation](cfdc2194-status-latch-investigation.md).
  AP015 identification, reconnect and jaw indication had already worked.
- Later CFDC2400 zero-mask ABI tests passed but the combined subsequent
  functional milestone remained open. Do not select October code merely
  because it was newer or passed passive ABI checks.
- The experimental reference `355a79d4f95f9b03f28d98d141fbf8a28126cfa9`
  is 947 commits ahead of the September 28 reference. Preserve this
  branch/evidence but do not bulk-merge it into the recovered prototype.
- Batch 37: 22,627 reported successful DMA transactions, yet channel
  settings unavailable, suspect waveform and owner-reported relay clicks
  on every acquisition. No more live tests of that candidate. The cause
  of relay switching is unknown. [Current evidence](status.md).

## 2. What the intervening work actually established

Classification: REQUIRED = necessary correctness/safety property, not
automatic approval of the current implementation; CANDIDATE = inspect and
selectively reuse only if applicable; DEFER = not a recovery prerequisite;
EVIDENCE = knowledge or tooling, not a driver patch. Runtime observations
apply only to the measured build and configuration.

| Finding | Evidence and limitations | Prototype integration disposition |
| --- | --- | --- |
| CPU PFN addresses are not Windows DMA adapter logical addresses | Source-confirmed mapping defect; 32-bit PCI range and SG descriptor constraints. See [DMA architecture](https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/blob/f43988551967d6cca376ff9773c398f738f993ae/docs/dma-architecture.md). | REQUIRED: preserve proven acquisition ABI/programming sequence while using valid adapter mappings, validated descriptor layout and lifetimes. Review existing WDM components; no bulk rewrite or PFN fallback. |
| DMA timeout/IRQ does not prove physical bus idle | Original x86 and FPGA reviews found no proof; software generations do not tag hardware interrupts. [Lifetime audit](https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/blob/f43988551967d6cca376ff9773c398f738f993ae/docs/dma-lifetime-and-timeout.md). | REQUIRED: no freeing potentially active mappings/pages or restarting uncertain transfers. Retain safe quarantine; production abort/recovery remains open. |
| Remove/STOP/IRQ/DPC/timer lifetimes | Source-confirmed outstanding I/O, CurrentTransfer lifetime, timer cancellation and IRQ-connect failure gaps in [gap audit](legacy-x86-x64-gap-audit.md); later software models pass, real abnormal cases not fully qualified. | REQUIRED: select minimal coherent remove-lock/admission, object reference, quiescence and failed-START cleanup changes without changing normal acquisition semantics. |
| File/process ownership, CLEANUP/CLOSE | Original dispatch and native gap audit; software ownership and quarantine work. | REQUIRED where needed for mapped DMA/object lifetime; compare exact historical and current paths before deciding patch. |
| INTEN shared state and event synchronization | Recovered register coherence and event replay semantics; INTEN stress 11,000 in latest builds. | CANDIDATE: narrowly integrate verified synchronization/ownership fixes, preserving normal IRQ masks, ack ordering, event delivery and timer semantics. |
| MAM/MTT WDM-v3 normal mapping path | Batch 37: 19,787 MAM and 2,840 MTT completions/retirements reported, including 167,936-byte transfers; no reported failure; waveform/control FAIL. | CANDIDATE implementation for required mapping fix; compare descriptor address/count/flags, offset, byte count, direction, ordering and lifetime against functional reference. Success counts alone do not prove data equivalence. |
| Pre-GO failure status overwritten by cleanup success | Batch 30 reproduced and corrected in software; [DMA architecture](https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/blob/f43988551967d6cca376ff9773c398f738f993ae/docs/dma-architecture.md). | REQUIRED if the selected mapping code contains this path: preserve actual operation error, fail closed on uncertain cleanup. |
| Cumulative DMA budget is not acquisition semantics | Batch 34/35/36 failed when limits 2/16/2048 exhausted; Batch 37 at 22,627/100,000 did not exhaust but still malfunctioned. | EVIDENCE: finite test guard is separate from functional behavior; do not import escalating budgets as normal operation or remove safety admission without review. |
| CFDC2110 family 2 opcode 0x03 framing | Six rejected requests in Batch 25; bounded 130-byte form and later short-form work. | CANDIDATE: verify whether the September reference already handled the observed request correctly; retain only proven compatible framing/length/timeout fixes. |
| JTAG 0x42 modes >=2 | Batch 37: modes 0/1 each 3 success; modes 2–5 each 48 status 4, matching original static behavior. | EVIDENCE: no correction to mode admission; compare defined fetch response, not undefined legacy bytes. |
| Dallas all-ones polling | Later startup hang/retries addressed by terminating exhausted all-ones poll. | CANDIDATE: check baseline path and failure-only fix; no Dallas write, license or EEPROM changes. |
| PCI suspend/resume | Device reported D0 but PCI decode/BARs were lost after resume; healthy cold boot restored them. | DEFER separate power-management workstream; preserve fail-closed checks; do not confuse with current normal-boot regression. |
| Register query/set ABI | 43 entries; setter index vs query offset, value offset confirmed; SetOneRegister source hardening. | EVIDENCE / DEFER new write feature; do not expand hardware-write scope during restoration. |
| Error status and IRQ semantics | September CFDC2194/2190 correction hardware-tested idle, practical owner PASS; nonzero ERRS behavior unqualified. | Preserve verified baseline, not reimplement; future nonzero validation separately scoped. |
| XStream native tracing | Complete native request/response capture and private evidence, missing-footer distinction; classification timeout at high volume. | EVIDENCE: reuse offline tooling independently of driver; no assumption that missing footer means kernel crash. |
| Capture/process tooling | Offline 150k lines / 15.75 MB passed; Batch 37 ~100 MB native completion stages reached, PowerShell sidecar absent; classifier 30 s timeout. | DEFER large-output finalization fix unless necessary for next test. Existing raw traces remain usable; do not block source restoration on unrelated tooling. |
| Software regressions / packaging | 80 source contracts, 856 functional/model tests, 66,000 stress iterations and frozen signing; real functionality still regressed. | CANDIDATE: retain tests relevant to selected patch and provenance; rebase tests to prototype contracts, not force prototype to match experimental architecture. |
| COM/launcher and passive ABI work | Host checks, exact package identity, no-launch / one-shot controls and 9/9 + 2/2 passive tests. | EVIDENCE: reuse useful safety/provenance tooling independently; COM observer failure is not proof of a driver defect. |
| Missing legacy features / certification | Dallas write, FPGA/GPIO writer, unobserved METHOD_NEITHER forms, HLK/WHQL not yet qualified. | DEFER. Not necessary to regain September function; no new feature work without owner approval. |

## 3. Recovery implementation order

1. Confirm the preferred September reference against exact driver/include
   trees, build/install provenance and saved private logs. No installation
   is needed. Preserve reference commit and evidence; if exact installed
   identity cannot be proven, explicitly record that uncertainty.
2. Derive a separate branch from the selected source reference, with the
   mandatory contract and current documentation rules present before any
   code changes. Do not revert or overwrite the experimental branch.
3. Compare historical reference vs current driver by function and ownership
   boundary, not by commit count. Produce a ledger of every relevant
   behavior delta with source references: keep baseline, necessary repair,
   reusable implementation, or defer. Priority comparison: MAM/MTT
   data layout and transfer direction, IRQ/ack and timer/event handling,
   CFDC2110 packed response framing, SPI/JTAG/front-end configuration
   and acquisition rearm/configuration ordering. Investigate repeated
   relay switching as a symptom, not a guessed cause.
4. Design the minimum coherent set of required memory/ownership fixes on
   the baseline. Reuse already reviewed components where evidence supports
   their equivalence; do not rewrite functioning protocol/controls.
   Show the patch plan, safety dependencies and acceptance matrix to
   the owner before implementation. Keep uncertain cases explicit.
5. Implement separable reviewed patches and focused offline tests. Use
   build and package tools independent of the experimental driver's
   structure; no unnecessary rebuild loops. Retain a reviewed recovery
   path and never install the unsafe historical binary.
6. One owner-approved milestone regression against known input and
   matching settings: startup, single/auto, channel controls, trigger,
   waveform fidelity, multichannel, relay behavior and AP015. A failure
   stops further live attempts and triggers delta isolation. Only a
   functionally accepted safe candidate becomes the next baseline.
7. Resume optional compatibility and certification work only after the
   owner explicitly approves the next scope.

## 4. Direct source comparison and proposed first milestone

Compared September reference `27fcb8c50ed7fb6a8dedc82800ffe382da17f689`
with the actual Batch 37 driver source `5fe3c025044cf42d5b8a042510d45dc5a430b2bd`
(685 commits ahead). The latter is the package driver-source commit,
not the later documentation/launcher head. Git compare reports no
changed include files. Selected source blobs:

| File | September blob | November blob | Lines Sep / Nov |
| --- | --- | --- | --- |
| driver/Ioctl.c | e2efb7630439f6f2321c2d5c96c8ecc2d3360700 | a77d6387993084be088c8dfcbf80903c4aba7032 | 4621 / 5623 |
| driver/Acquisition.c | 9767bf8641f670b0b4c216822d0480c708999a76 | cc099f604335d1e5970bb856eda05ab338f8996b | 874 / 1412 |
| driver/Device.c | a811ee25157d0a1756364832eeb10893a15df098 | 7e21c67aeabe95c47aa9a5915e86ea1cc2b637a6 | 606 / 857 |
| driver/Driver.c | 0907cded45c5103a3e62bfc9ab43c6caf8e0b965 | e817f50094073f60f17b89b773ae6eb6493ec073 | 281 / 404 |
| driver/LecS65Drv.h | 6b6a1c5495264238cb263222a2b8c722e67f3101 | 1fade43512849f324cdd4c0cfed25ca2e86fc11d | 361 / 490 |

Function-body text comparison (not a behavioral execution test) shows
`LecJtagExecute`, `LecJtagWriteOnly`, `LecLegacySpiSelect`,
`LecLegacySpiWrite`, `LecApplyMamConfigRecord`, `LecTransportSend`,
`LecLegacyTimerArmOrExtend`, `LecDallasReadMemory`,
`LecResetLegacyInterruptState`, `LecBuildSourceMdlChain`,
`LecFindTransferOwned`, `LecConnectInterrupt`, `LecDisconnectInterrupt`,
`LecHandleStartDevice` and `LecRunLegacyStartupProbe` unchanged.
Their callers and shared state may nevertheless differ. Do not rewrite
these proven functions without specific evidence. No direct SPI/JTAG
helper rewrite explains the relay regression.

| Source boundary | Verified delta | Proposed treatment |
| --- | --- | --- |
| Ioctl.c: LecIoctlCfDc2110, Sep 2340+, Nov 2530+ | Additional family-2 0x03 handling, owner/file/cancel args, MTT dispatch, masked INTEN update, receive interrupt helper, timeout/framing failure branches, unknown-active stop. Other inspected opcode bodies including SPI/JTAG unchanged. | Keep September control behavior; integrate ownership and terminal-error guards only as required. Evaluate 0x03 separately, not a general control rewrite. |
| Ioctl.c: LecTransportReceive, Sep 788+, Nov 806+ | Timeout parameter and continuation timeout handling added. | Compare successful response lengths/timing against baseline traces; keep established default receive behavior unless a specific compatibility fix is demonstrated. |
| Ioctl.c: LecIoctlAcquireBufferedOneChannel, Sep 3385+, Nov 4139+; LecExecuteWdmMamTransfer, Nov 3781+ | Registered CPU-PFN descriptor replaced by per-request WDM mapping and executor. MAM configuration words, cached MAMDAT/MAMSEQ, block-size and launch-count formulas retained in inspected normal path. SGTA source, transfer selection/arm/GO and completion retirement differ. | Reuse correct adapter mapping/lifetime components only after comparing transfer bytes/layout, direction, completion and user-visible response; preserve baseline configuration and IOCTL semantics. |
| Ioctl.c: LecExecuteLegacyMttTransferLocked, Sep 1784+; LecExecuteWdmMttTransfer, Nov 3971+ | Mapping and completion changed; November executor restricted to a specific observed MTT request shape. | Audit historical supported MTT shapes and preserve observed behavior; safe mapping required for both DMA paths. |
| Acquisition.c: LecBuildDescriptorTable, Sep 116+; DmaLayout.c | September uses MDL PFNs for descriptor-table and data addresses. November encoder consumes device logical segments, splits at page boundaries, validates total bytes/range. | Required mapping correction. Review descriptor-format equivalence and mapping direction/cache synchronization offline. No fallback to CPU-PFN DMA. |
| Acquisition.c: LecInterruptService / LecInterruptDpc, Sep 503/674+, Nov 916/1096+ | New physical-completion generation tracking and DPC lifetime lock for selected transfer; legacy event/HWInt processing still present. | Keep legacy normal event/ack behavior; reuse necessary ownership synchronization and generation rules after review. |
| Device.c: LecS65Pnp / LecS65Power; Driver.c: AddDevice/Create/Close/PassThrough | Admission/rundown, removal, adapter ownership and power work; start probe/BAR routines unchanged. | Retain necessary lifetime fixes as a coherent dependency of safe mappings; defer unrelated power feature expansion. |
| Ioctl.c: LecOneWireIssue / LecDallasReadId | Later all-ones/failure handling changed. | Candidate failure-path-only fix after checking historical source; no new Dallas feature. |
| SetOneRegister and optional later features | Additional dispatch/register-control paths. | Defer until functional baseline recovered. |

### Proposed implementation boundaries, pending owner review

A. Start from the pinned September commit. Keep control/configuration,
SPI/JTAG, transport framing, timer, legacy events and normal acquisition
configuration unchanged except for a documented dependency. Use later
code as a reference, not a wholesale merge.

B. Integrate the minimum coherent mapping and lifetime repair: Windows
DMA adapter mappings and descriptor construction, per-transfer/file
ownership, correct normal completion and failure propagation, terminal
uncertainty retention, and admission/remove/IRQ/DPC/timer synchronization.
The later tested WDM components are candidates, not approved verbatim.
Before changing code, finish the precise dependency/behavior audit for
the selected components; do not create a third DMA architecture.

C. Review isolated failure-only or protocol fixes (Dallas all-ones,
family-2 0x03, INTEN ownership) against September behavior. Include only
those required for this milestone and supported by specific evidence.

D. Use existing private traces for offline comparison and focused tests
of descriptor equivalence, IOCTL response framing, normal event ordering
and lifetime. Keep capture/tool improvements separate. Do not use
repeated budget increments or a new live run to discover basic behavior.

E. One subsequent owner-approved functional milestone test, as defined in
the contract; no regression acceptance based only on transfer counts.

This is the first source-backed comparison, not a completed proof of
all DMA mapping dependencies or root cause of the relay regression.
The source reference is pinned by immutable commit and the five core
blob IDs above; the September installed binary/build manifest has not
been independently recovered here. No source, build, signing or hardware
change has been made by this analysis.

## 5. Mapping and lifetime dependency review (2026-11-30)

Source inspection of the two revisions pinned in section 4; no code or live
test. The following are proposed integration constraints, not patch approval.

- **Registration and buffer ABI:** September Acquisition.c:116–360 builds
  CPU-PFN descriptors at registration; November :691–803 retains the
  existing MDL-chain construction and the four-byte non-data portion of
  the registered size, and omits PFN table construction on the safe path.
  Preserve the registered buffer range, token ABI and process ownership.
  Do not conflate file lifetime with a new per-handle token namespace.
- **Actual Batch 37 mapping path:** Ioctl.c:4212 and :4117 call
  LecDmaPnpExecuteLegacyTransfer (DmaPnpStage.c:374–639), which maps
  through LecSgSyncMapNoLaunch (DmaSyncStage.c:321–453), copies logical
  segments, encodes the common table, calls the existing executor bridge
  and retires the mapping before reporting success. The actual path is
  synchronous GetScatterGatherListEx with offset zero and WriteToDevice
  FALSE; release uses FreeAdapterObject (DmaSyncStage.c:126–134).
  Do not mistake the separate MapTransferEx implementation in
  DmaV3Transfer.c for this runtime path or import parallel DMA backends.
  Microsoft documents synchronous GetScatterGatherListEx and explicit
  FreeAdapterObject release:
  https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pget_scatter_gather_list_ex
  Verify the exact cache/bounce-buffer visibility contract and completion
  ordering before reuse; the source and completion counts do not prove
  that user-visible sample bytes are correct.
- **Descriptor format:** September Acquisition.c:116–256 and November
  DmaLayout.c:10–131 both use DWORD counts, address entries, page links,
  and a zero terminator. The newer encoder checks 32-bit DMA address
  ranges and exact mapped byte totals, splits logical segments at page
  boundaries, and reserves the link slot even when appending a final
  terminator. Candidate for reuse. Test decoded logical byte coverage,
  offsets, chain boundaries, capacity and termination; do not demand
  identical numerical CPU and device addresses.
- **MAM:** September Ioctl.c:3385–3696 versus November :3781–3965 and
  :4139–4253 retains the observed normal-path configuration values,
  shadow updates, transfer count and four-byte success response.
  The mapping, launch synchronization, and completion qualification
  differ. Preserve the baseline control logic, normal ordering and
  response, and isolate mapping/lifetime changes.
- **Specific MTT compatibility delta:** September Ioctl.c:2942–3003
  allows a registered transfer when the requested launch units cover its
  data bytes; its comment records a 0x180 launch accepted for the same
  0x400-byte registration as the usual 0x80 launch. November
  Ioctl.c:3185–3252 retains that outer validation, but
  LecExecuteWdmMttTransferLocked (:4083–4138) and its executor (:3971–4082)
  reject every launch value except 0x80 and every data size except 0x400.
  A request otherwise accepted by the September caller can therefore
  produce a failing local protocol response in November. The source
  comment is historical evidence, not a newly verified raw trace.
  Check the existing private trace and hardware transfer bounds before
  restoring the observed variant; do not remove admission safeguards
  wholesale. Keep the eight-byte response semantics. No causal link to
  relay cycling has been established.
- **Completion ownership:** September Acquisition.c:674–807 reads
  CurrentTransfer and signals its event; November :1096–1256 protects
  that lookup with DmaCompletionLock and qualifies the DMA signal by
  generation. Legacy command-event branches remain present. Reuse
  necessary lifetime synchronization without changing normal IRQ/event
  ordering. A software generation is not a hardware tag and cannot
  prove physical bus-idle after timeout.
- **PnP/file lifetime:** September Device.c:527–578 tears down resources
  without the later IOCTL drain; Driver.c:258–281 frees process
  registrations on CLOSE. November Driver.c:261–404, Device.c:482–774,
  Acquisition.c:574–688 and :1350–1391 add remove locks, admission/drain,
  last-file-of-owner cleanup and interrupt/DPC quiescence. Preserve the
  required coordinated lifetime protection. Review START failure,
  STOP/REMOVE, cancellation, timer lifetime and lock order together;
  no unrelated power-management expansion. Unknown-active DMA retains
  pages and mapping ownership across teardown; this is a non-production
  recovery limitation, not an accepted permanent solution.

Proposed dependency selection (owner review required):
1. Preserve the September registration, request/response and acquisition
   configuration paths. Retain the existing validated WDM mapping,
   descriptor and common-buffer components as candidates; audit their
   transitive dependencies (adapter, sync owner, publication, transaction
   and completion) before importing, not every experimental module.
2. Integrate necessary file/process and PnP/IRQ/DPC lifetime protection as
   one coherent safety dependency, not as a separate redesign.
3. Preserve MAM and MTT behavior including historically observed request
   shapes where mapping and hardware bounds are justified. Resolve the
   exact-shape MTT discrepancy from existing evidence first.
4. Keep the experimental cumulative admission budget separate from normal
   operation. No broadened admission without explicit owner review.
5. Require focused offline checks for mapping coverage, response bytes,
   normal event order, error propagation and teardown. Then one separately
   approved known-signal functional regression. Do not treat a dry test as
   functional acceptance.

Still open: exact September installed SYS provenance; raw MTT variant
evidence and safe bounds; cache/bounce-buffer visibility; full dependency
and lock-order audit; relay/waveform/control root cause. No source changes,
builds, signing, or live actions authorized or performed by this review.

## 6. Proposed integration file scope and review gate

Static direct-call and header dependency inspection of Batch 37 source
`5fe3c025044cf42d5b8a042510d45dc5a430b2bd` (not a link-map or build
verification) identifies this existing active path:

```text
Ioctl.c -> DmaPnpPublication -> DmaPnpStage
                                |-> DmaSyncStage -> DmaAdapterStage
                                |-> DmaTransaction -> DmaLayout
                                +-> existing executor callback
Acquisition.c / Ioctl.c -> DmaCompletion
Driver.c / Device.c -> PnpIrpLifetime
Acquisition.c / Ioctl.c / Driver.c / Device.c -> InterruptControl
```

Proposed scope, subject to owner approval:

| Source file(s) | Disposition |
| --- | --- |
| DmaLayout.c/.h, DmaAdapterStage.c/.h | Reuse reviewed descriptor encoder, adapter and common-buffer ownership. Preserve alignment, range and byte-count checks. |
| DmaSyncStage.c/.h, DmaPnpStage.c/.h, DmaPnpPublication.c/.h, DmaTransaction.c/.h | Reuse the existing synchronous mapping/transaction/publication dependency group, with focused review of normal completion, mapping retirement, error and teardown paths. Do not invent a third mapping implementation. |
| DmaCompletion.c/.h, InterruptControl.c, PnpIrpLifetime.c | Reuse necessary completion, shared interrupt-mask and IRP lifetime protection; integrate against September behavior. |
| Acquisition.c, Ioctl.c, Driver.c, Device.c, LecS65Drv.h | Targeted edits to September files only: registration/mapping boundary, DMA execution and completion ownership, file/process lifetime, IRP admission and PnP/power safety. Preserve normal configuration, commands, events and public ABI. |
| LecS65AcqDrv.vcxproj | Add only selected sources/headers and reviewed build settings. |
| DmaV3Transfer.c/.h, DmaScatterGatherStage.c/.h, DmaMappingOwner.c/.h | Not referenced by the inspected active MAM/MTT path. Leave in experimental evidence branch; do not port these alternate mapping implementations. |
| DmaExperimentGate.c/.h | Contains the first-transfer/cumulative-admission test policy and shape types used by DmaPnpStage.h and Ioctl.c. Retain necessary type and safety dependencies for initial offline integration; do not treat cumulative counts as a functional requirement or broaden live admission without explicit review. |
| CfDc2110Protocol.c/.h, new register writes, Dallas changes | Not part of the first mapping/lifetime patch unless specific evidence establishes a required dependency. |
| Pci.c, public include/ ABI | Preserve baseline unless a documented safety dependency requires a focused change. |

### Completion/data visibility qualification

The active synchronous GetScatterGatherListEx path in DmaSyncStage.c
(:402–408, :126–134) calls FreeAdapterObject(DeallocateObject) on release,
without an explicit FlushAdapterBuffersEx call. The separate, unreferenced
MapTransferEx experiment in DmaV3Transfer.c does call FlushAdapterBuffersEx.
Microsoft documents explicit resource release for the synchronous SG
path, but also requires that scatter/gather completion ensure data is
flushed before IRP completion and map-register release:
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pget_scatter_gather_list_ex
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pfree_adapter_object
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pflush_adapter_buffers_ex

The existing release API documentation does not explicitly establish
cache/bounce-buffer copyback for this precise usage. Do not infer either
correctness or corruption solely from absence of an explicit flush.
Resolve the applicable API contract; do not invent a map-register handle
or invoke a flush before physical completion. If the selected mapping path
cannot be justified, stop for owner review of a bounded correction.
No causal relationship to Batch 37 waveform or relay anomalies is proven.

### Historical reference provenance

The September 30 canonical investigation
(cfdc2194-status-latch-investigation.md, lines 20–75 in 27fcb8c5) records
Debug/x64 signed package oem99.inf, DriverVer
09/29/2026,0.2026.930.23, build query 1002, successful idle 29-byte ABI
test and the owner's subsequent practical no-malfunction report.
Build 1002 and INF version are identifiers, not cryptographic proof of
source identity. Seek archived package/manifest and SHA-256 locally,
read-only; absence of a surviving archive is an explicit evidence gap.
The owner superseded the historical reinstall prohibition on November 30
for restoration of oem99.inf unchanged. No source modification until owner
functional PASS. Do not claim individual feature results not recorded.

### Patch sequence and acceptance gate

All steps below are proposed; no source patch or live test is authorized
by this review.

1. Pin the September source and preserve both historical and Batch 37
   references. Create an isolated source branch from the September
   reference with the mandatory contract present. Record exact installed
   provenance if available, otherwise retain the explicit uncertainty.
2. Integrate the necessary IRP/PnP, file/process and IRQ/DPC/timer
   lifetime dependency group; preserve normal startup/command/event
   semantics. Check admission, cancellation, START failure, teardown
   ordering and lock ordering. Do not activate or ship an intermediate
   PFN-based driver.
3. Integrate the existing active mapping dependency group and replace
   only the September mapping/transfer ownership boundary for MAM and
   MTT. Preserve registration data extent, normal request/response and
   acquisition semantics. Resolve completion/data visibility and the
   historical MTT variant before qualifying compatibility. Keep
   unknown-active resources quarantined; no unsafe fallback.
4. Focused offline regression: descriptor decoding and total byte coverage,
   registration range, MAM/MTT response lengths and status, normal
   completion/event order, mapping release ordering, pre-launch failures,
   cancellation/timeout quarantine, file close, stop/remove and failed
   start. Select applicable existing tests rather than importing every
   experimental test contract. Verify Debug and Release builds and
   source/package provenance. Neither build nor dry tests qualify hardware.
5. Present the complete candidate and known-signal acceptance matrix
   before one owner-authorized hardware milestone. Do not silently
   extend admission or use a test limit as a substitute for normal
   operation. Stop on unexpected relays or other regression and isolate
   the affected change. Rollback reference is the pinned September
   source tree; do not reinstall its unsafe historical binary.

The module selection is source-backed, but no compile/link verification
or full lock-order proof has yet been performed. The approved implementation
must resolve remaining ownership, data visibility and MTT evidence gaps;
no architecture change, new feature, or live action is implied.

## 7. Open evidence gaps

Exact installed September SYS/source identity; detailed historical
per-feature timings and tolerances; complete comparison of both driver
trees; physical DMA idle on abnormal completion; root cause of current
relay switching, unavailable channel changes and waveform anomaly.
This ledger does not claim that any particular newer implementation
is the cause of those regressions. No active hardware action is authorized.


## Active owner authorization (2026-12-01)

The owner accepts `2f21a53d92ca283c42e322f2fc661c67a986e855` as the best-supported oem100 source baseline despite unresolved cryptographic provenance. Active source branch: `feature/oem100-ram-dma32`. The owner authorizes M1 review and the bounded >4 GiB DMA implementation and offline tests only; all functional preservation, DMA safety and stop criteria remain binding. No installation or hardware test without separate approval. This supersedes older pending source-selection and scope-approval statements, not safety gates. See `docs/oem100-ram-dma-compatibility.md` for current technical decisions.
