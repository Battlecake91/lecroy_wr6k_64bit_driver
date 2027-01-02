# oem100 RAM compatibility: scoped investigation and proposed correction

Status: analysis only, no source modification or live-test authorization.
Owner functional reference: oem100.inf 0.2026.930.54 with 2 GiB installed
RAM. Previous failures occurred with 8 GiB and other package selections;
a controlled same-package capacity comparison is not yet documented.
Do not infer a 2 GiB addressing limit or that all failures have one cause.

## Source evidence

Candidate oem100 source: 2f21a53d92ca283c42e322f2fc661c67a986e855.
Exact source/binary identity remains open. Acquisition.c lines 55-111
probe/lock user pages in MDL chunks; lines 116-255 allocate a 0x33000-byte
nonpaged table and derive both data and descriptor page addresses directly
from CPU PFNs. The first table page, chain pages, and data extent each
reject addresses beyond MAXULONG with STATUS_NOT_SUPPORTED. Lines 258-357
build this table before publishing the registration token. Ioctl.c
4435-4487 returns the registration status via CFDC2124; the 32-bit user VA
is not the DMA address. The data length excludes the four-byte trailer.
The 96 MiB registration maximum is distinct from the MAM request limit
(<16 MiB); MDL chunks are 32 MiB. Preserve existing request limits.
Ioctl.c 1780-1900 (MTT) and 3440-3690 (MAM) both consume the table address
and dword count. MAM reports requested bytes even after some hardware
failures; do not extend that behavior to a failed mapping/copyback.
Descriptor format: 8-byte count/address, page links and zero terminator.
No high address truncation, assumed 64-bit FPGA DMA, or permanent RAM cap.

## Existing evidence that narrows the diagnosis

At experimental reference 5fe3c025044cf42d5b8a042510d45dc5a430b2bd,
docs/dma-architecture.md lines 232-264 record Batch 15 CFDC2124 returning
ERROR_NOT_SUPPORTED before any launch; the two matching categories were
table/source PFNs above 4 GiB. Batch 17 subsequently demonstrated a 4-KiB
MDL-only registration and Windows logical SG/common-table preparation on
the actual adapter with no launch. These are historical observations,
not a trace of the latest oem100 failure. Later transaction success counts
did not establish functional parity. Do not copy launch budgets, MTT
experimental restrictions, MMIO sequences or unrelated rewrites.

## Proposed bounded correction

1. Preserve exact historical binary and 2 GiB hardware configuration.
   Establish the exact oem100 source/tree as far as local evidence permits.
2. Keep CFDC2124 ABI/token ownership, length checks and locked MDL chain.
   Remove dependency on CPU PFN address representability at registration.
3. At START acquire the real PDO's Windows DMA adapter with 32-bit device
   address capability. Allocate the page-aligned hardware descriptor
   common buffer via the adapter. Use returned logical addresses, not PFNs.
4. For both existing serialized MAM and MTT transfers, obtain a complete
   DMA mapping of the requested data extent. Review existing explicit v3
   MapTransferEx/FlushAdapterBuffersEx staging and DmaLayout encoder for
   selective reuse; compare classic GetScatterGatherList/PutScatterGatherList
   only if it yields a simpler verified ownership contract. Do not introduce
   two competing active backends. Choose DDI pairing and IRQL/ownership
   model before implementation. Validate all segment lengths, full address
   ranges, alignment, page chains and exact coverage. Do not silently
   split a board command or assume map-register capacity.
5. Keep existing acquisition/control ABI, MAM/MTT programming and normal
   IRQ/event sequencing. Replace only the memory preparation/publication
   and necessary safe ownership/completion boundaries. Require proven DMA
   completion/visibility before mapping release or success to user mode.
   On uncertain active DMA, retain resources and close admission; PnP and
   file/process lifetime must cover all owned buffers. Existing normal IRQ
   observation alone is not independently proven physical idle.
6. Offline tests: high CPU PFNs with valid 32-bit device mappings, high
   descriptor address rejection, fragmented/multi-MDL coverage, 4 KiB
   boundaries, trailer preservation, map failure, cleanup/error propagation,
   capacity, reuse and ownership. Only after owner approves exact scope and
   live safety preflight, compare candidate at 2 GiB to accepted baseline,
   then 8 GiB. Require actual known-signal waveforms and controls, repeated
   acquisition, no abnormal relays, both MAM/MTT and no memory/descriptor
   failures. No automated fault injection on production scope.

A permanently allocated common data/bounce buffer is an alternative if
complete SG mapping is demonstrably impractical, but incurs allocation
and copy overhead (registration cap 96 MiB), requires same DMA/lifetime
guarantees and is not the selected parallel fallback. Merely allocating
descriptor pages below 4 GiB leaves arbitrary user data pages unresolved.

References:
- https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/performing-dma-in-64-bit-windows
- https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/using-scatter-gather-dma
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-iogetdmaadapter
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pallocate_common_buffer

Open: exact oem100 source provenance, current installed image identity,
exact failing address/NTSTATUS in oem100 at 8 GiB, board normal completion
ordering and resource-lifetime review. No implementation/build/install
performed. Individual owner authorization remains required.

## M0 provenance review (2026-12-01)

The owner authorized only the >4 GiB RAM/DMA compatibility workstream,
with source selection and architecture review before implementation and
separate live-test approval. No other workstream is reopened.

GitHub comparisons establish the following source interval:

- `27fcb8c50ed7fb6a8dedc82800ffe382da17f689` to
  `2f21a53d92ca283c42e322f2fc661c67a986e855`: 26 commits, only
  Acquisition.c (+54), Ioctl.c (+39) and LecS65Drv.h (+9) change under
  driver/; no include/ or build-script changes.
- `1c914c377a1eb34fecb638d8955eb69e183dae6d` (22:48:14 UTC,
  September 29) to `2f21a53d92ca283c42e322f2fc661c67a986e855`
  (22:50:34 UTC): seven commits, documentation only.
- Candidate to `db80aea860be5dffc57d6964ed3d88dd8d5ae95b`
  (22:57:17 UTC): eight commits, documentation only. This brackets
  the reported 22:54 UTC oem100 package build.
- The CFDC2400 investigation at db80aea8 records the owner's successful
  real-PCI zero-mask call at the newly implemented IOCTL. The original
  full build/sign/install transcript is explicitly absent.
- The candidate scripts/build-driver.ps1 does not record a Git revision,
  dirty-tree state or source-to-binary manifest.

Thus the tracked driver/include/build inputs are unchanged throughout
the immediate build window, and the historical positive test corroborates
the presence of CFDC2400. Recommend 2f21a53d as the best-supported oem100
source base, subject to owner acceptance of the residual uncertainty:
no cryptographic source-to-binary proof, local uncommitted inputs not
excluded, independent installed-image hash still pending. No claim of
an exact Git tree-object SHA from the compare endpoint. Preserve all
historical refs. Defer creation of the source branch and code changes
until that decision; do not spend disproportionate time on provenance.

## M1 initial DDI and reuse decision (2026-12-01)

Prefer a single explicit WDM v3 MapTransferEx/FlushAdapterBuffersEx
backend, selectively derived from recovery reference
8de907821a2e8b81f79b9c4ebfd3025ca55b9296. This is a proposed choice,
not a completed integration or a finding about the cause of prior
waveform/relay failures.

- Microsoft documents classic GetScatterGatherList/PutScatterGatherList
  as supporting MDL chains within available map-register capacity and
  flushing on Put. It is valid but introduces a callback allocation
  model into the current serialized paths.
- Synchronous GetScatterGatherListEx documents FreeAdapterObject release,
  but does not explicitly establish data copyback in this exact usage.
  The explicit v3 pair provides a documented map-register handle and
  flush contract. No claim that the older path necessarily corrupted data.
- AllocateAdapterChannelEx with DMA_SYNCHRONOUS_CALLBACK and no callback
  requires DISPATCH_LEVEL, fails rather than waiting if resources are
  unavailable, and yields the map-register handle. MapTransferEx and
  FlushAdapterBuffersEx allow IRQL <= DISPATCH_LEVEL. The latter must
  follow every successful mapping before resource release, and must
  not run prematurely while the device is active.
- Use the real PDO at START, version 3 bus-master SG adapter with
  DmaAddressWidth=32, common-buffer logical base and full-range validation.
  GetDmaTransferInfo must be checked against the returned capacity;
  MaximumLength is not a map-register guarantee. No split board command
  or silent alternate backend to handle an insufficient mapping.
- Candidate DmaLayout.c at 5fe3c025 (blob
  5f0f0b66eb907337cedc2f13683753253ec1cb67) validates extent, alignment,
  page splits, link slots, range and total bytes. Reuse subject to
  focused tests including terminator boundaries and hardware semantics.
- DmaAdapterStage.c at 8de90782 (blob
  06e7c897b6cd44132ef62379ba701d49ed3168d4) requires the explicit
  mapping DDIs; the earlier version instead required GetScatterGatherListEx.
- DmaSyncStage.c at 8de90782 (blob
  6d5c3d5f9840339bda57a0784ad0b7ad2704d887) already implements the
  explicit map/flush path: allocation and mapping at lines 430-535;
  flush before free at 178-212; possible-launch/completion-qualified
  release at 580-690. Prefer this code over the earlier standalone
  DmaV3Transfer.c (which is not present at 8de90782).
  The earlier standalone version can lose ownership on successful
  allocation with a NULL handle and discard cleanup state on some
  failures; the newer stage explicitly owns a successful allocation.
  Neither variant is approved for wholesale import. Review zero-register
  and NULL-handle contracts, error preservation, pre-launch flush and
  copyback effects, MDL ownership, all cancellation/teardown paths and
  lock order. No assertion that CompletionObserved proves hardware idle.
- Preserve the exact oem100 MAM DataBytes/requestedBytes equality and
  DWORD count; MTT also programs the registered descriptor extent.
  Registration can retain the full locked MDL chain and public token
  without reserving map registers for all registered buffers forever.
  Map the complete historical data extent for the actual serialized
  transfer, excluding the existing four-byte registration trailer.
  Preserve normal command, control, response and interrupt sequencing.
- A hardware completion indication that actually qualifies mapping
  retirement for both MAM and MTT remains a safety gate. Inspect the
  existing status/interrupt evidence and do not equate event or software
  generation alone with physical DMA idle. On uncertain activity retain
  resources and close admission; no new MMIO sequence or live probe
  without owner approval. Do not silently turn a normal interrupt into
  permission to release an unqualified mapping.

Official DDI references:
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pget_scatter_gather_list
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pput_scatter_gather_list
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pget_scatter_gather_list_ex
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pallocate_adapter_channel_ex
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pget_dma_transfer_info
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pmap_transfer_ex
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pflush_adapter_buffers_ex

Status: M0 source recommendation ready for owner decision; M1 initial
backend preference and reuse review recorded, completion and resource
capacity qualification open. No source modification, build, CI run,
hardware access, RAM change or installation performed in this review.


## Active owner authorization (2026-12-01)

The owner accepts `2f21a53d92ca283c42e322f2fc661c67a986e855` as the best-supported oem100 source baseline despite unresolved cryptographic provenance. Active source branch: `feature/oem100-ram-dma32`. The owner authorizes M1 review and the bounded >4 GiB DMA implementation and offline tests only; all functional preservation, DMA safety and stop criteria remain binding. No installation or hardware test without separate approval. This supersedes older pending source-selection and scope-approval statements, not safety gates. See `docs/oem100-ram-dma-compatibility.md` for current technical decisions.


## Accepted baseline and staged M2 encoder (2026-12-01)

The owner accepted source pin 2f21a53d and the bounded implementation.
Branch feature/oem100-ram-dma32 was created directly at that SHA; the
five mandatory documents were transferred before any source changes
(documentation head 8be80148e79b5c96b616c42423ac2d1941c0f74f). The
GitHub compare confirmed zero driver/include/build changes at that point.

The first implementation increment is the standalone hardware-independent
DmaLayout encoder, not yet linked or called by the kernel driver.
Reused the recovery encoder with one source-backed compatibility change:
September Acquisition.c:116-255 emits a page link in slot 511 only while
more data remains, and permits the final {0,0} in slot 511. The recovery
encoder unnecessarily forced the terminator onto another page. Restore
September termination semantics and keep all mapped address, alignment,
capacity and exact coverage checks. Never publish a partial failed table.
The caller must validate mapping ownership and order; this encoder alone
does not validate physical page mappings or perform DMA.

- Source blob: f3265a59ea6a882c626ee58644fe1a80eab73148.
- Header blob: 2e4dff129f8856c103e27d290790eb77fa59c85a.
- Test blob: 942e13752c0b1f57ce306c2dc6c64dca9f19f6e0.
- Tests: 17/17 PASS on local GCC 14.2 with -Wall -Wextra -Werror
  -pedantic, AddressSanitizer and UndefinedBehaviorSanitizer. All three
  tested files were verified against their GitHub blob IDs.
- GitHub Actions run 46702864956 at 5fe3e66f4c219b007077f24b15f89d5cc7caa4d4:
  Linux and Windows MSVC jobs both SUCCESS; both job logs independently
  confirm 17/17 PASS. The Windows job compiles portable C only; no WDK
  driver build, no real Windows DMA adapter or hardware test.
- Added cases for a terminal zero in slot 511, continuation when additional
  data remains, last valid 32-bit dword/table page, synthetic fragmented
  SG order, excess four bytes, and exact 96 MiB encoding within the
  historical 0x33000-byte table. This 96 MiB test is descriptor capacity,
  not proof of HAL map-register capacity or supported hardware launch size.

## M1 completion and integration boundary (2026-12-01)

The current source review confirms an additional concrete obstacle to
connecting the new per-request mapping lifetime directly to the September
wait event:

- Baseline Acquisition.c:503-672 reads physical INTST and acknowledges
  bit 0; the DPC at 674+ consumes the common pending bitmap and signals
  CurrentTransfer. CFDC2400's existing software pending-dispatch helper
  can also supply bit 0 to the same DPC. The wait event is therefore not
  independent physical DMA completion evidence.
- Baseline MTT and MAM wait and mask cleanup at Ioctl.c:1780-1900 and
  3600-3696 do not establish an independent hardware-idle predicate.
  MAM already reads IIMST and ERRS after the wait; MTT does not share
  that exact postlude. Do not copy MAM register operations into MTT.
- The existing later evidence document dma-lifetime-and-timeout.md at
  5fe3c025 (lines 15-74 and 84-104) distinguishes the empirically tested
  matching physical IRQ/DPC/wait/cleanup normal-compatibility boundary
  from an independent PCI-idle guarantee. The historical Batch 23
  transfer did not retain destination data, and Batch 37's counts did
  not qualify waveforms. The earlier abort/bus-idle audit found no
  verified board stop/abort protocol.
- Generic PCI ordering evidence: Linux kernel PCI MSI guide explains
  that an INTx interrupt alone can arrive ahead of posted DMA data, and
  a read from the interrupting device provides ordering for preceding
  writes under the applicable PCI transaction-ordering rules:
  https://docs.kernel.org/6.4/PCI/msi-howto.html .
  September already reads INTST at ISR entry. This may support the
  normal-path ordering argument; it does not establish that WR6k bit 0
  is terminal for both producers, that no new transactions follow, or
  that timeout/STOP/REMOVE is safe. Do not add speculative reads/writes.
- Microsoft confirms that MapTransferEx may return a partial mapping;
  a successful mapping requires a corresponding FlushAdapterBuffersEx,
  and early flush while DMA is active can cancel or cause undefined
  behavior. Synchronous AllocateAdapterChannelEx and
  FreeAdapterObject(DeallocateObject) are a documented pair. A v3
  DEVICE_DESCRIPTION uses DmaAddressWidth=32, not Dma32BitAddresses;
  the returned DMA_ADAPTER.Version is not the operations-table version.
  AllocateCommonBuffer must run at PASSIVE_LEVEL; its CacheEnabled
  argument is ignored on x64, so FALSE does not imply uncached memory.
  Do not assume MaximumLength guarantees map-register capacity.
- References:
  https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pmap_transfer_ex
  https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pflush_adapter_buffers_ex
  https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pallocate_adapter_channel_ex
  https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pfree_adapter_object
  https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pallocate_common_buffer
  https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-iogetdmaadapter
  https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/ns-wdm-_device_description

Continue offline with the explicit map/flush adapter and mapping-owner
dependency audit, narrowly separated physical completion ownership and
resource lifetime, preserving the legacy event ABI and MMIO sequence.
Before authorizing release of active mappings, resolve the device-specific
normal-completion premise or present a concrete bounded compatibility
decision to the owner; never substitute a software event, artificial
delay, successful flush or IRQ mask for that premise. No import of
the November acquisition executor or launch budget. Do not treat
quarantine on every normal transfer as a functional implementation.
No source change to Acquisition.c, Ioctl.c, Device.c, Driver.c,
LecS65Drv.h or the driver build project has been made in this increment.
No full driver candidate or installation is authorized by this record.


## Staged adapter and explicit mapping owner (2026-12-01)

The second M2 increment selectively stages DmaAdapterStage.c/.h and
DmaSyncStage.c/.h from recovery commit 8de907821a2e8b81f79b9c4ebfd3025ca55b9296,
with focused tests isolated from DmaPnpStage and the experimental executor.
No change to the original driver project or active acquisition paths.

Changes against the reuse reference:
- Obtain the actual requested map-register count from GetDmaTransferInfo
  rather than rejecting requests based on a CPU page-span estimate.
  Reject insufficient reported capacity before channel allocation.
  The conservative zero-register and NULL-handle rejection remains;
  actual adapter behavior must be checked before live qualification.
  No board-command splitting, new launch budget or PFN fallback.
- The mapped-list capacity calculation now permits the final zero descriptor
  in slot 511, matching the September encoder. A link remains necessary
  when additional data follows.
- LecSgSyncReleaseCompleted requires an explicit RetirementQualified
  argument in addition to the existing possible-GO and completion state.
  FALSE rejects release without flushing or freeing. The future parent
  must quarantine uncertainty; TRUE in the fake test is not a hardware
  completion proof. No active caller supplies this argument yet.
- Preserve synchronous channel allocation, per-adapter serialization,
  exact SG coverage/range checks, partial-map rejection, matching
  FlushAdapterBuffersEx before FreeAdapterObject, and quarantine on flush
  failure. Parent ownership of the locked MDLs and one context per physical
  PDO remain prerequisites; the standalone owner does not establish these.
- The historical test file was reduced to adapter/mapping-only cases.
  Added partial mapping with exact returned flush length, terminal-slot
  coverage, separately qualified completion release and failed-flush
  retention tests. Mock tests do not exercise actual HAL cache/bounce
  behavior or real kernel IRQL.

CI commit b7929d29b58b1146f8719ad9397d170f5e17f3d1, run:
https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46706002669
All three jobs SUCCESS; job logs confirm mapping-windows 89/89 PASS,
layout-linux 17/17 PASS and layout-windows 17/17 PASS (106 distinct
test cases, 123 executions). Native MSVC host tests use fake WDM DDIs;
no WDK kernel build or hardware qualification has occurred.

Next integration boundary: audit and integrate minimal file/process,
PnP/rundown and physical ISR completion ownership against the accepted
September functions. Establish the device-specific retirement premise
before connecting a live map/flush path. Review malformed HAL returned
lengths, pre-launch flush copyback effects, real map-register capacity,
and the parent lifetime/lock contract. Do not copy the experimental
executor or treat successful mock retirement as hardware-idle evidence.
No new SYS package, installation or hardware test.

## Integrated September path and first kernel compile (2026-12-01)

Implementation commits:
- 6bcdddc77adac74991b170d0169ebe6c0640189a: actual integration.
- 2322fa82f6362d6be07e980d49bc3fcdb47a1c0b: IRQ publication and WDK CI.
- bc9c7ff0f1cadcba6ea84d2398592d345fbd5eaa: Release linker correction and native/source tests.
- fff68012523956c06395544dfda9e18b1ec5f205: surprise quarantine, final status logging and warning correction.

Concrete defects and changes relative to the accepted September pin:
- Acquisition.c CFDC2124 no longer derives SGTA or data descriptors from
  CPU PFNs. It owns the same process registration, data extent (four-byte
  trailer excluded), MDL chain and dword count. Descriptor allocation and
  mapping move to the serialized MAM/MTT request. Capacity failures are
  now detected before acquisition setup rather than during registration.
- DmaRuntime.c owns one v3 adapter and one 0x33000-byte DMA common table
  per started device, plus a bounded scratch SG copy and segment array.
  The existing TransferMutex spans map, encoding, GO, completion and
  flush/free. Actual returned map-register capacity is respected without
  splitting the legacy hardware request or imposing a launch budget.
- Ioctl.c MAM and MTT call prepare before the first acquisition MMIO.
  Existing GPIO, MAMDAT/PGO/SEQ, SGTA, IIMTC, INTEN, IIMCL, GO values,
  five-second wait and ordinary MAM IIMST/ERRS postlude remain in the
  same order. Only IIMCL=1 and the original GO write are moved into
  an ISR-synchronized callback. No new board register write/read is
  introduced by the mapped acquisition path. Preserve normal return
  shape and MTT's registered-extent/LaunchUnits distinction. The final
  logged NTSTATUS includes DMA flush outcome.
- The reused DmaCompletion tracker separates physical ISR observation
  from software pending bits. Publish the physical marker after the
  original IRQ acknowledgement. DPC consumes the matching marker under
  the selection lock and signals the existing transfer event. CFDC2400's
  non-DMA events remain unchanged; software bit 0 alone cannot satisfy
  the internal mapped DMA wait. This is a deliberate safety change, not
  a new debug ABI or a software-injected completion test.
- On possible GO with failed wait, cleanup, matching physical evidence
  or flush, keep the transfer's pinned MDLs, map-register ownership,
  PDO reference, common table and runtime allocation. Close further
  DMA/IOCTL admission. Successful map returning a zero or overreported
  extent also quarantines without an invalid flush. Valid partial mapping
  is flushed for its returned extent and rejected before GO.
- Driver.c/Device.c add remove-lock lifetime and synchronous IOCTL rundown
  before STOP/REMOVE, disconnect and DPC rundown before freeing, and
  early quarantine request on surprise notification. Retained DMA
  resources survive FDO deletion; a latch blocks START before board
  startup MMIO within the loaded driver image. This is not a verified
  hardware reset/abort or a guarantee across image unload/reload.
  No resume requalification is implemented: a device power-down closes
  admission until a new qualified START. This intentional fail-closed
  boundary may affect suspend/resume and is not part of the D0 functional
  test. The process-close semantics and unrelated register/command paths
  are otherwise retained. Concurrent already-admitted non-DMA accesses,
  power/PnP behavior and actual HAL IRQL/cache effects remain unqualified.
  CFDC2190's existing ERRM/INTEN update is serialized with TransferMutex
  to avoid racing the acquisition-owned bit-0 update; values unchanged.

Offline validation at bc9c7ff:
- WDK CI run 46716842790: Release x64 compile/link PASS for both
  normal retirement policy=0 and policy=1. Microsoft WDK NuGet
  10.0.28000.2526, SDK shared headers 10.0.28000.1721, MSVC 14.44,
  installed MSBuild SDK 10.0.26100.0. Initial Release build failed at
  LNK1295 (/MANIFEST with /DRIVER); disable GenerateManifest, as the
  September Debug configuration already does. Two C4701/C4703 ERRM
  warnings in bc9c7ff are addressed by explicit pointer initialization
  at fff6801; verify the new build independently.
- Host/source CI run 46716842888: mapping 94/94, layout 17/17 on
  Linux and Windows, completion 39/39, deterministic interleavings
  2/2 and 5000/5000 race iterations, source checks PASS.
- Current integration revision fff6801: host/source CI run 46717396790
  has all five jobs SUCCESS. WDK CI run 46717396846 is the authoritative compile review for that exact
  revision. Both Release x64 policy modes PASS with 0 warnings and 0 errors.
  The CI job log records the unsigned review-only SYS outputs:
  policy 0, 63,488 bytes, SHA-256
  44CD891BA2B2F61A4FF72BA689C990494AC85183A33C50923A6630B56E868F6B;
  policy 1, 64,512 bytes, SHA-256
  D199192161D921934AAB29E04F88B35422F2E0BE5FF3A6C776A6953F078DB46D.
  Host logs confirm 94/94 mapping, 17/17 layout on both platforms,
  39/39 completion, 2/2 interleavings, 5000/5000 race iterations and
  all four source-check groups PASS. No package is published or signed.

### Explicit pre-functional-test decision

The build property LecDmaNormalRetirement defaults to 0; both modes are
compiled in CI, but default runtime rejects the MAM/MTT mapping before
acquisition MMIO. No PFN fallback. Mode=1 is a compile-review configuration,
not an approved or published installation package.

The precise bounded normal-path compatibility premise proposed for owner
review is: an enabled physical INTST bit 0 observed after synchronized
GO for the selected generation, existing ISR acknowledgement including
the device register read, matching DPC/event delivery, exact successful
wait, successful existing interrupt-mask cleanup and applicable original
postlude qualify the normal DMA completion for MapTransferEx/FlushAdapterBuffersEx
retirement. This is supported by September functional history and the
later bounded WDM-v3 normal-path evidence, not by an independent board
contract proving producer stop or retirement of every PCI transaction.
A late physical IRQ cannot carry the software generation. A timeout,
uncertain cleanup, surprise, mismatch or failed flush is never allowed
to qualify retirement. No guessed abort or forced fault test.

Before producing the first functional candidate, obtain the owner's
explicit acceptance of that bounded premise. Preserve the exact oem100
archive and independently verify the running 2 GiB baseline. Prepare one
versioned, hash-pinned test package, no install without separate approval.
First physical regression is normal stable-D0 XStream at 2 GiB, known
stimulus and ordinary controls, stop at any unexpected relay, waveform,
DMA, trigger or startup behavior. No suspend/rebind/reset experiment or
forced DMA fault. Use the same candidate SYS with 8 GiB only after
the owner's 2 GiB functional PASS and separate 8 GiB approval. Return
to the exact baseline package if practical regression fails. Mock/compile
success is not a board-level retirement or 8 GiB compatibility proof.

Open limitations: real HAL map-register capacity and zero-register/NULL
handle behavior, prelaunch bounce copyback on rejected mapping, exact
source-to-oem100 binary provenance, normal MAM/MTT device completion
premise, real PnP/power/concurrent-IOCTL behavior and waveform integrity.

## Candidate 1 preparation authorization (2026-12-01)

The owner explicitly accepts the documented normal physical DMA retirement
premise as a bounded compatibility assumption, and authorizes preparation
of the first functional 2 GiB candidate only. No installation or hardware
tests are authorized. Do not equate this acceptance with hardware-idle proof.

Freeze driver revision fff68012523956c06395544dfda9e18b1ec5f205. CI
builds the exact validated driver and build sources (checked by diff),
Release x64, normal retirement policy 1, using the existing WDK review
build. Candidate INF only receives fixed DriverVer=12/01/2026,0.2026.1201.1.
No driver implementation, ABI, certificate trust, BCD or hardware changes.
Publish the unsigned SYS/INF plus SHA-256 manifest as a CI artifact;
the prior review SYS was not retained and its hash is not substituted.
Use the actual successful run manifest hash as the independent pin.

Local preparation uses scripts/prepare-oem100-candidate1.ps1. It checks
the manifest and file hashes, 2 GiB installed RAM, present PnP package
oem100.inf / 0.2026.930.54, installed SYS and published INF, Driver Store
package hashes, and the exact private archive. It copies the immutable
reference into a separate rollback folder and uses only the existing
DBB8F215BE00ACA1D6F7D258773DBE8748387D90 certificate and existing
trust. Sign only candidate copies, generate and sign their catalog,
verify signatures and catalog membership, and record final signed hashes
separately. No new certificate, trust changes, package staging, PnP
restart, driver removal or test. Missing prerequisites stop preparation.

Rollback plan for a future separately approved test: preserve oem100 in
Driver Store and both original archive and verified rollback copy. If the
candidate regresses, stop XStream and do not restart/rebind the device
while DMA ownership is uncertain. Use controlled shutdown/cold restart as
appropriate to return to a known hardware state before selecting the
exact old package. Windows driver ranking may keep the newer candidate;
use Device Manager's explicit driver selection (Have Disk, verified
rollback INF) rather than assuming pnputil /install downgrades. Never
delete the reference package. Reverify installed version, INF, SYS hash,
PnP state and normal operation before further work. A fresh rollback
approval/execution plan is required; this is not an executable live action
or proof that a software reset safely drains the board.


### Frozen unsigned candidate identity

Packaging commit afd38f2bff784cf69e34dc7e497f6b01493a48af; driver
source unchanged from fff68012523956c06395544dfda9e18b1ec5f205.
CI run 46752263459 / job 143018304627 SUCCESS: both build policies
compiled and linked with zero warnings and zero errors. Candidate is
the 64,512-byte policy-1 SYS. Build log hash equals package SYS hash.
Artifact 15541934770 (oem100-candidate1-unsigned.zip), 35,019 bytes,
not expired at verification, expires 2026-12-31 21:45:46 UTC:
https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46752263459/artifacts/15541934770

SHA-256:
- Archive: 46120EE0EBBFD319BE109681F920A8CB52BD47C5258ED7246A9DFD1D4C8DFD09
- Manifest: CE82952F948FAA9A5C3702D8F95EB4533F7DD24BBF0E3C951AB25B60D7DF7EBB
- Unsigned SYS: F9B8D1CD69ED96AF677CE32BCA392CFA97A128FD467D29AB147C451ADE751321
- INF: 112151E12272A4C2ABA9E9CF60930AE9C9277715CD7CFA6F9BA4B9336C017C6C

Artifact digest was read independently from the GitHub Actions artifact
metadata; per-file hashes are from the CI job log. Archive bytes have not
been downloaded or independently rehashed here. The local preparation
script at d3e9aae936a47ff69434261e42a32a13319f7f00 validates the pinned
manifest and file hashes before using the existing local signing key.
The local preparation script has not been executed against the actual
scope; no signed hashes, local baseline verification, installation or
hardware test yet. Retain the exact downloaded artifact locally rather
than rebuild after expiration; a fresh build can have a different hash.

### Permanent test-only pre-release

The owner requested permanent, explicitly labeled test candidates. Publication
run 46757137364 retrieved the original CI ZIP, independently verified its
SHA-256 and all three contained files, and uploaded the unmodified archive.
GitHub release metadata confirms prerelease=true, draft=false, not Latest;
asset digest matches the original CI archive. No rebuild or signing.
Tag test-oem100-ram-dma32-0.2026.1201.1 targets the validated driver revision fff6801.
Release: https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/releases/tag/test-oem100-ram-dma32-0.2026.1201.1
Direct download: https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/releases/download/test-oem100-ram-dma32-0.2026.1201.1/oem100-candidate1-unsigned.zip
Local compilation is possible, but any locally rebuilt SYS is a different
binary identity until independently hashed and recorded. Prefer the frozen
artifact for candidate 1, with local signing and baseline verification only.


### Local preparation PASS (owner console evidence)

The owner supplied the complete successful preparation transcript. ZIP
SHA-256 PASS, 2147483648 bytes installed RAM, exactly one healthy LeCroy
PCI binding to oem100.inf / 0.2026.930.54, installed SYS and published INF
hash checks PASS, Driver Store and private archive checks PASS. The
script copied and checked all three rollback files before signing.
The result explicitly records installation_performed=false.

Candidate 1, source fff68012523956c06395544dfda9e18b1ec5f205,
CI run 46752263459 attempt 1, version 0.2026.1201.1, manifest SHA-256
CE82952F948FAA9A5C3702D8F95EB4533F7DD24BBF0E3C951AB25B60D7DF7EBB.
Existing signer CN=LecS65 x64 Test, thumbprint
DBB8F215BE00ACA1D6F7D258773DBE8748387D90. Inf2Cat reports zero
errors/warnings. SignTool /pa verification of SYS and CAT and catalog
membership of SYS and INF all succeeded. Signatures are not timestamped;
certificate expires September 25, 2027. This is local test signing,
not WHQL or kernel-load qualification.

Final signed package SHA-256 (full file hashes from preparation JSON,
not Authenticode content hashes):
- SYS: 048B76AD012E0E9F4F4410B7FB76BA0ABE5FC618015767210FEA09078D5DA1A6
- INF: 112151E12272A4C2ABA9E9CF60930AE9C9277715CD7CFA6F9BA4B9336C017C6C
- CAT: 53226B08025DBA7C2DF1239143153A80C413723382BA08954EDA828FDDEC2C62

Local directory: %USERPROFILE%/Lecroy-candidate1-prepared, with
candidate1-signed, rollback-oem100 and preparation-result.json.
Preserve these exact files. Do not rebuild or resign between the
2 GiB and subsequent separately authorized 8 GiB test.
The public release remains unsigned. The signed local package and
reference archive are not published.

Preparation is complete; installation and functional testing remain
NOT AUTHORIZED. Before installation, confirm the normal stable-D0
test conditions, current PnP/RAM/hash state, no active XStream acquisition
and the agreed recovery plan. Do not delete the baseline package.
Owner acceptance of the bounded normal retirement premise does not
constitute installation approval or hardware completion proof.


### M4 owner authorization and execution boundary

The owner explicitly authorizes installation of the prepared, signed
candidate 1 (version 0.2026.1201.1) and normal functional testing with
the existing 2 GiB configuration. Preserve oem100; no RAM change, no
8 GiB test, no forced fault or unrelated hardware experiment.

Before installation, record a known-signal reference with the existing
oem100 and matching ordinary XStream settings, then stop acquisition
and close XStream normally. Recheck all three signed candidate hashes,
all three rollback hashes, current healthy PCI binding, installed
reference SYS and published INF, RAM, existing test-signing state and
inactive Driver Verifier. Do not modify BCD, verifier or certificate
trust. Do not use the historical build-test-install or build-sign-load
script: those can delete or restart device packages.

One normal pnputil /add-driver <candidate INF> /install operation is
authorized, without deleting any package, forced device restart,
disable/enable or automatic fallback. Normal Windows installation
may rebind the device. Inspect exit status and binding; stop on
unexpected selection or failure. A successful command is not proof
of active image identity. Use a normal cold boot with no ongoing
acquisition if required, and verify current PnP binding, version,
installed SYS SHA-256 and retained oem100 before starting the
functional check. No automatic reboot or start of XStream by script.

Normal stable-D0 checks: XStream startup, known-signal waveform
amplitude/frequency/shape/time alignment at the same settings as
the owner's reference, repeated acquisitions, ordinary trigger and
channel/timebase controls, normal relays. Compare measured reference
values using identical measurement settings and applicable instrument
tolerances; do not invent absolute signal values. Stop immediately on
unexpected relay cycling, errors, abnormal waveform or DMA uncertainty.
Preserve logs. No repeated restart or rebind after possible uncertain
DMA ownership. Recovery remains the exact verified oem100 package
after controlled hardware quiescence/cold boot and explicit selection
as documented above. A rollback operation is not performed here.
M4 result pending; the owner must explicitly accept functional PASS
before any separate authorization for 8 GiB.


### M4 owner functional result (2026-12-01)

The owner reports all eight normal functional regression checks PASS
for candidate 1 with 2 GiB:
- XStream starts without an error.
- Known input signal is displayed correctly.
- Repeated acquisitions work.
- Trigger works.
- Timebase is adjustable.
- Vertical scale and offset work.
- Coupling and channel switching work.
- No unexpected relay switching.

This is an owner-observed functional PASS, not a quantitative waveform
measurement log or a comprehensive hardware DMA retirement qualification.
The post-install pnputil transcript, current bound PnP INF/version,
installed SYS full-file SHA-256 and reboot/load state were not provided.
Do not infer the installed candidate identity from preparation alone.
Before changing RAM, obtain passive post-install readback (2 GiB,
healthy PCI device, candidate version 0.2026.1201.1, installed SYS
048B76AD012E0E9F4F4410B7FB76BA0ABE5FC618015767210FEA09078D5DA1A6,
preserved oem100 store and rollback package). Confirm a normal
boot with the candidate if a reboot was required. If identity differs,
the functional result cannot qualify candidate 1.

No new source/build/signing change. M5 remains separately gated:
after identity verification and explicit owner authorization, power
down normally with acquisition stopped, install 8 GiB with power
disconnected, boot normally and verify the same signed candidate
identity before ordinary XStream regression. No new driver, forced
fault, suspend/resume experiment or automatic recovery action.


### Installation transcript and current 8 GiB identity readback

The owner supplied the previously missing installation transcript.
The 2 GiB preflight and all candidate/reference hashes passed; existing
test-signing was confirmed, verifier flags 0 and no verified drivers.
PnPUtil added and installed oem115.inf, exit code 0; device status OK,
CM_PROB_NONE. No forced restart or package deletion. The installed SYS
full-file hash matched candidate 1, but the immediate CIM signed-driver
query still reported oem100.inf / 0.2026.930.54. This may reflect delayed
metadata or pending activation; the transcript alone cannot prove which
image was executing during the earlier 2 GiB functional test.
Retain the owner-reported 8/8 functional result with that qualification.

The subsequent owner readback shows two 4294967296-byte DIMMs (8 GiB
installed), oem115.inf / 0.2026.1201.1 bound to the LeCroy device, and
installed SYS SHA-256
048B76AD012E0E9F4F4410B7FB76BA0ABE5FC618015767210FEA09078D5DA1A6,
exactly the locally signed candidate. oem100.inf / 0.2026.930.54 is
still retained in Driver Store. The owner recalled oem109, but the
actual current readback identifies oem115, not oem109.
The owner changed RAM before separate M5 approval; do not infer an
8 GiB functional PASS or an active >4 GiB DMA allocation from this
passive readback. No source, package, signing or configuration changes
performed by this chat. No further installation required. Confirm
healthy device state and normal boot, obtain separate approval for
ordinary 8 GiB functional testing; use the same test checklist.


### M5 owner authorization: ordinary 8 GiB functional test

The owner explicitly authorizes normal functional testing with the
already installed candidate 1, oem115.inf / 0.2026.1201.1, with 8 GiB
installed. No driver changes. Retain the exact signed SYS SHA-256
048B76AD012E0E9F4F4410B7FB76BA0ABE5FC618015767210FEA09078D5DA1A6
and the existing oem100 rollback package. No rebuild, resigning,
installation, forced device restart, power-state experiment or fault
injection. Before XStream startup confirm healthy PnP status, running
driver service and a normal boot after the RAM change. Use the same
eight ordinary functional checks as M4, with known input signal and
matching settings, including repeated acquisitions and normal trigger,
timebase, vertical, coupling and channel controls. Include the
previously failing ordinary timebase/segmented acquisition configuration
if already known and normally available; do not guess register values
or exercise undocumented interfaces. Stop on any abnormal relay
cycling, startup error, waveform corruption or uncertain DMA completion.
Record actual observations and any error messages. An owner functional
PASS at 8 GiB would demonstrate practical compatibility in the tested
configuration, not prove that the HAL actually mapped pages above
4 GiB, establish universal DMA retirement, or resolve the earlier
2 GiB loaded-image ambiguity. No functional result yet.


### M5 functional FAIL: transfer size/timebase transition (2026-12-01)

Owner reports XStream startup and initially correct known-signal acquisition
with 8 GiB and oem115, followed by memory errors when changing timebase,
"Unable to Arm the Board", partial recovery on XStream restart, then
hardware communication errors. M5 FAIL; do not promote candidate 1.
Earlier M4 owner PASS and its loaded-image qualification remain unchanged.

Owner-provided XStreamDSO log (private, do not commit raw file) distinguishes
historical September/November memory initialization and EEPROM errors from
the current test. Current entries, using the log's own clock:
- 23:54:35 startup, 23:54:51 DSO started.
- 23:55:32 through 23:55:36: 79 handle-specific DataTransfer Failed
  records, each paired with channel/MAM context. Handle 0x73, channel 0,
  MAM 0: 64 failures; handle 0x7a, channel 0, MAM 1: 15 failures.
  All request 3334144 bytes (0x32e000, 814 * 4096 bytes), start address 512.
- 23:55:47: HardwareAccessPCI AAC read-write errors (Last Error 1),
  acquisition stopped for communication problems, Unable to Arm the Board.
- 23:56:18-20: unable to start acquisition, Arm board failed, unable to
  stop within 50 ms; separate acquisition event log records the 50 ms wait
  timeout at 23:56:20.
- 23:57:53 startup, 23:58:07 DSO started, communication errors recur at
  23:58:18-19.
No new timestamped CAAcqDescBuilder::Init fatal or EEPROM error is present
in the supplied December 1 test excerpt; owner-reported memory errors are
not a captured kernel NTSTATUS. The 50 ms application wait is not the
driver's five-second DMA wait. Do not equate Last Error 1 with a specific
mapping or hardware cause. Data transfer failure precedes communication
failure in the application log, not necessarily in the kernel.

Frozen source review at fff6801:
- Ioctl.c:3500-3536 checks legacy registered extent then invokes
  LecDmaPrepareTransfer before acquisition setup writes.
- DmaSyncStage.c:410-438 obtains GetDmaTransferInfo, rejects required map
  registers above actual adapter capacity or zero/invalid SG metadata;
  :459-493 allocates synchronously, maps and validates returned length
  and list. A large request can fail before GO. 814 payload pages is not
  the HAL register count (offset, MDL layout and mapping matter).
- Descriptor table 0x33000 / 8 = 26112 slots; 3.18 MiB is below the
  historical 96 MiB registration and separate 16 MiB MAM size limits.
  No evidence the descriptor table is exhausted at this size.
- DmaRuntime.c:139-191 mapping/encoder failures return their status;
  :275-323 failed or uncertain retirement/flush retains ownership and
  sets DmaUnknownActive through LecDmaRetainRuntime (:30-40).
  Driver.c:248 onward closes IOCTL admission in that state; Ioctl.c
  :3867-3874 returns DEVICE_NOT_READY before recording normal traces.
  This can explain later unrelated control failures IF quarantine occurred;
  no trace currently proves it. A simple capacity rejection alone does
  not imply quarantine. Distinguish both from a real board/IRQ failure.

Next step: preserve any already captured private DebugView or IOCTL trace
from the failing interval. Do not restart acquisition, clear the trace
ring, open the device for diagnostic IOCTLs after uncertain ownership,
or force rebind/reset. If no existing trace survives, plan a focused
diagnostic-only increment reporting first failure stage/status, request
and registered length, HAL required/available map registers, allocation
and MapTransferEx results, returned mapped length/SG summary, normal
completion/flush outcome and quarantine transition. No raw PFNs or
proprietary data in public logs. Review offline and obtain new approval
before installing/reproducing. Preserve original September board command
sequences and current candidate identity; no guessed capacity limit,
timeout increase, forced abort, PFN fallback or new architecture.
No code change or new hardware action performed for this analysis.


### Diagnostic-only increment after failed 8 GiB regression

The owner listed the trace-captures directory; its newest files date
to September 29, not the December 1 failing run. This does not exclude
existing captures in other directories. No current kernel status has
been recovered.

Commit 0fe524ceab41c5adfa8d1adad05d9528e41acea4 adds only trace statements
to DmaSyncStage.c, DmaRuntime.c and Ioctl.c, plus a host-test-only trace
stub. Removing the inserted lines marked DMA_DIAG reproduces each
candidate-1 C source exactly (verified before commit). No register
operations, transfer policy, resource limits, descriptor encoding,
timeouts, completion qualification or quarantine decisions changed.
Existing runtime trace infrastructure is used. Mapping info, allocation,
mapped length and SG count, encoding slots, finish phase and flush/release
status are logged for requests at least 3 MiB and relevant failures at
any size. The 3 MiB predicate controls logging only, not DMA admission.
Additional traces report legacy MAM extent mismatch and preparation
failure. No raw PFNs or new addresses are logged by these statements.
The existing general IOCTL trace may contain sensitive local data;
keep raw captures private. Logging can affect timing; the build is
diagnostic, not a fix. Small successful transfers do not get the new
verbose mapping summary.

Offline validation triggered: WDK run 46766254700 and host/source run
46766254708. No signed package, installation or additional hardware
reproduction. Candidate 1 remains frozen. Before a separately approved
diagnostic reproduction, ensure a known cold-boot state and working
private capture before XStream starts; stop at the first new error,
do not reopen/rebind after possible uncertain DMA. A future candidate
must be labeled diagnostic-only and independently hash-pinned.


Offline validation completed successfully at 0fe524c: run 46766254708,
all five jobs green, 94/94 mapping, 17/17 layout on Linux and Windows,
39/39 completion, 2/2 interleavings, 5000/5000 race iterations, four
source-check groups PASS. WDK run 46766254700 job 143067630764 compiled
and linked both policy modes, zero errors and zero warnings. Unsigned
review-only mode 1: 65536 bytes, SHA-256
DD58063E06833B34DB7B3276526024C5FB6EEBBCA1199F2C0C60AA5C37B5F375.
Mode 0: 64512 bytes, SHA-256
3FBD5615F4B8C1ACA89BFF9184A7C12CA03E2B8A264F98F89E756EACB2148F1A.
These are compile-review hashes, not a retained downloadable package.
The existing candidate 1 release and installed driver are unchanged.
No active test or actual DMA failure-stage observation yet.


### Candidate 2 diagnostic-only package (2026-12-02)

The owner requested proceeding with the diagnostic increment. The
validated source 0fe524ceab41c5adfa8d1adad05d9528e41acea4 is frozen;
no additional driver logic changes. Version 0.2026.1202.2, Release x64,
normal retirement mode 1. Packaging commit f9f236f26aebca2339268db906d460dd91638ef1,
CI run 46771713975 / job 143086653727 SUCCESS, zero errors and warnings
in both modes. Actual mode-1 SYS 65536 bytes. Artifact 15552087856,
35525 bytes, independently retrieved and verified in publication run
46771978790 / job 143087572964. The original archive is published
unchanged as a public diagnostic-only pre-release, not Latest.
Release: https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/releases/tag/test-oem100-ram-dma32-0.2026.1202.2
Direct download: https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/releases/download/test-oem100-ram-dma32-0.2026.1202.2/oem100-candidate2-unsigned.zip

SHA-256:
- ZIP: 5BA9907CF3565809F3FF06BEFC47CFDB0C2721EB20A7E1FD611F716F24CB883A
- Unsigned SYS: 85F6DA55469EA60B5F01419A4D84B459D2DF25F9172B76A04066C6EE83D95963
- INF: 9953891DCBFCC57694496B9B383D257926D9FFD6AB3FBB40F800956997D0B0F4
- Manifest: A110BBE527DEAF5A78CF94BAB6D8A1AD3E6205C2498EDB951DF6FE19D6DD258F

Local preparation script scripts/prepare-oem100-candidate2.ps1 at
f9f236f verifies the pinned manifest, expected 8 GiB configuration,
current oem115/candidate 1 identity, all three preserved candidate-1
files and the original oem100 rollback copy and store hashes. It
creates a separate candidate2-prepared directory and signs copies
with the existing certificate only, preserving both previous packages.
No PnP, BCD, trust or hardware operations. Local preparation not yet
executed; final signed hashes pending.

After separately approved installation from a known cold-boot state,
require healthy device binding, exact installed candidate-2 hash, and
a working private DebugView kernel capture before normal XStream start.
Use the previously known working DebugView CLI kernel capture mode
(--kernel --no-win32) if available; do not assume an executable path.
Capture from before XStream startup through the first failing ordinary
timebase change. Stop at first new failure and preserve the original
capture locally; share only the relevant diagnostic/status lines.
No further retries or rebind after uncertain DMA. No installation or
hardware reproduction performed for this package publication.


### M5 failure stage recovered from the XStream hardware log (2026-12-30)

Read-only analysis on the scope. No driver, package, device or XStream action.
On-disk identity rechecked: oem115.inf / 0.2026.1201.1, installed SYS SHA-256
048B76AD012E0E9F4F4410B7FB76BA0ABE5FC618015767210FEA09078D5DA1A6 (candidate 1,
fff6801), device started, 8 GiB installed, oem100 SYS still in the Driver Store.

**Evidence.** `HWError.mauiLog` holds fixed 532-byte records from offset 32
(FILETIME at +12, message at +128, detail at +268). Every one of the 158
`DMADataTransfer FAILED` records between 23:55:32.885 and 23:55:36.536 names
`IOCTL_ALADDINDRV_MAM_READOUT_DMA_FULL`, size 0x32e000 and `Last Error : 5aa`.
Win32 0x5AA is ERROR_NO_SYSTEM_RESOURCES, the translation of
STATUS_INSUFFICIENT_RESOURCES. The system log pairs them as 79 failed calls.

**Conclusion (static plus real log).** On the CFDC2138 path only the pre-GO
mapping stage produces that status: required map registers above
`NumberOfMapRegisters` (DmaSyncStage.c:427 at 5b8280c), a small nonpaged stage
allocation (:446), or `AllocateAdapterChannelEx` with DMA_SYNCHRONOUS_CALLBACK, which
returns it when map registers are not immediately available. The failure
is therefore a HAL mapping-resource limit, not a timeout, a missing IRQ or a
board fault. The handler leaves before the first MAM register write.

**Quarantine did not cause the first failure.** Quarantine rejects every IOCTL
until the image is reloaded. XStream restarted at 23:57:53 and read the JTAG
chain (23:57:58) and EEPROM (until 23:58:06) successfully. The 79 failures are
about 11 ms apart in the first series, which also excludes five-second waits.
The System event log excludes a reboot between the sessions: Windows started at
23:52:40 on 2026-12-01 and ran until the normal shutdown at 02:17:10. It records
no bug check, so ending the failed XStream process did not crash the system.

**Measured limit (13:11, owner approved).** One `pnputil /restart-device` of the idle
card with candidate 1, XStream closed, under a DebugView kernel capture:

    [LecS65x64] DMA32: v3 adapter capacity=512 table bytes=208896

The HAL grants 512 map registers, which is 2 MiB of page-aligned data. The failing
request spans 814 pages, or 815 if the buffer is not page-aligned. It therefore
fails the capacity check at DmaSyncStage.c:426 every time. The required count is
calculated from the request size, not logged. The device was started and healthy
afterwards. Candidate 2 is no longer needed for this question. The capacity with
2 GiB was not measured.

**Second, separate failure class.** Two bursts of 11 `AAC read-write operation
error / Last Error : 1` records follow at 23:55:47 and 23:58:18. Win32 1 is
the translation of STATUS_INVALID_DEVICE_REQUEST, which the CFDC2110 admission
gate returns. For 2026-11-29 the kernel trace documents six rejected 128-byte
family-2 opcode-0x03 requests at 12:52:21 UTC; this log shows exactly six such
records at 13:52:21 local time. Candidates 1 and 2 and the accepted pin do not
admit that opcode at all. The December bursts have the same code but a different
count, so the rejected request is not identified. After 23:58:19 every
interrupt-register read failed until the log filled at 01:35. That cause is open.
Candidate 2 does not change the gate, so this class can recur in its capture.

**Consequence for the correction.** Retries, longer waits and a PFN fallback
cannot fix a map-register limit. One MAM command needs its complete extent
mapped at once, so splitting the mapping is not equivalent. The proposed option
is a driver-owned pool of adapter common buffers, allocated at START, described
by the existing SG table and copied to the caller after qualified completion.

Microsoft limits each common buffer to `NumberOfMapRegisters` pages and states
that it may use map registers if the system requires them. One 3.3 MB buffer is
therefore not allowed. The pool must consist of several smaller buffers. Whether
their sum also counts against the 512 registers is not documented and must be
measured at START before any DMA uses the pool. If it does, this option fails and
a different one is needed. This changes the DMA architecture and needs an explicit
owner decision. (Decided and measured the same day, see the buffer pool section below.)

### Process exit after quarantine: Windows bug check contract (2026-12-30)

`LecDmaRetainRuntime` sets `DmaUnsafeToFree`; `LecFreeTransfer` then keeps the
MDL chain locked beyond CLOSE. Those pages belong to the calling process
(`MmProbeAndLockPages` on the user buffer). Windows requires a driver to unlock
them before the process terminates and otherwise raises
PROCESS_HAS_LOCKED_PAGES (0x76). A quarantined transfer therefore turns closing
XStream, or shutting Windows down, into an expected system crash. The analysis
and Batch 33 branches retain user pages the same way.

Evidence level: source plus documented Windows contract. Not reproduced. No
MEMORY.DMP, minidump or bug-check event exists on the scope (System log since
2026-09-25, read with administrator rights). Quarantine must
still not release the pages. The clean resolution is the same driver-owned DMA
memory: it can be retained indefinitely without process-owned locked pages.
Until then, preserve evidence before closing XStream after any DMA timeout.

### Driver-owned buffer pool: measured, implemented, tested (2026-12-30)

The owner approved implementation, installation and testing on the scope. The work
is on the branch `feature/common-buffer-pool-20261230`, based on 5b8280c, and
is not published.

**Measurement.** Package 0.2026.1230.1 (`011f920`) only allocated the pool at START
and did not use it. Windows granted 256 of 256 buffers of 64 KiB, 16 MiB in total,
at bus addresses 0xD803C000 to 0xD906D000, in 27.8 ms. The 512 map registers limit
a single buffer, not the sum. This holds for this 8 GiB system.

**Implementation (`7cdfff8`).** `DmaPool.c` owns the buffers from START to REMOVE.
CFDC2124 registers a transfer against the pool, the launch copies the caller's data
in before GO, and the result is copied back only after a qualified completion. The
board never receives the address of a user page. If a completion is uncertain, the
driver keeps the pool and closes admission. It no longer keeps user pages locked, so
the bug check 0x76 path described above does not exist in this version. A request
larger than the pool is refused before GO. This affects only MTT transfers above
16 MiB, which have not been observed.

**Package 0.2026.1230.2**, test-signed, installed as oem117.inf at 13:27:

    SYS CCD0C316654737D12A562E64F11DD87308DF62B573C1B33E181E04A38EC71EF9
    INF 0F817B915B616E83687CAB740F0777E2AF6456D79A47E1C5CEE8CF2302F303F6
    CAT 277355CC0DCA60CE1A44237130BBB61B58966612B9EAEB0161DFC9E4F2BAAAA7

Rollback: `pnputil /delete-driver oem117.inf /uninstall`, then the same for
oem116.inf. The device then uses candidate 1 (oem115.inf). oem100 also remains in
the Driver Store.

**Results on the scope, 8 GiB, XStream 8.5.1.1:**

| Check | Result |
| --- | --- |
| Offline: pool, runtime, layout, completion, races, mapping, integration | 22/22, 17/17, 17/17, 5000/5000 and 2/2, 94/94, 4/4 PASS |
| Safe hardware batch | 11/11 PASS |
| Sweep of memory depth and timebase, 10 us/div to 2.5 ms/div, up to 12,000,078 samples | 24/24 acquisitions PASS, each with new data and no value outside 30 mV |
| MAM transfers traced in the sweep | 96, all status 0. 12 of 3,334,144 bytes, 6 of 4,167,680, 6 of 8,000,512, 6 of 8,001,536 |
| Native XStream suite with 5 M samples, four channels and live mode | 14 PASS, 0 FAIL, 3 SKIP |
| Native suite after the roll test, same XStream process | FAIL as expected, stopped after three failed checks |
| Native suite after an XStream restart, 12 M samples and live mode | 13 PASS, 0 FAIL, 3 SKIP |

The inputs were open. The data therefore shows fresh low-noise baselines, not the
shape of a known signal. Not tested: a known input signal, cold boot with this
package, Driver Verifier, long runs, DMA timeout on hardware, MTT, and 2 GiB.

### Roll mode: the communication failure identified (2026-12-30)

At 50 ms/div XStream uses real-time sampling and no request fails. At 1 s/div it
switches to roll mode and the driver rejects two CFDC2110 requests with
STATUS_INVALID_DEVICE_REQUEST, which XStream logs as `Last Error : 1`:

| Request | Original handler | Meaning | Count in one roll test |
| --- | --- | --- | --- |
| family 0 opcode 0x91 | 0x15F7C | write a 16-bit value to RMIDIV (selector 0, BAR1+0x0E4) or ACQDIV (selector 1, BAR1+0x0EC) | 10, selector 0, value 3 |
| family 1 opcode 0xA0 | 0x15B64 | read RMICUM (selector 0, BAR1+0x0E8) or ACQCUM (selector 1, BAR1+0x0F0) | 1, selector 0 |

XStream then reports "Unable to Arm the Board" and "Communication Failure". All
later acquisitions fail, also at fast timebases, until XStream restarts. The same
happened at the first start, because the saved setup was 1000 s/div. The driver and
the card stay healthy.

The gate lacks both opcodes in 2f21a53, fff6801, 5b8280c and `main`, so this is not
caused by the pool. It explains the December symptom. That the December log was
caused by the same two packets is likely but not proven, since they were not
recorded. The family-2 opcode-0x03 rejections of 2026-11-29 are a separate item.
Both opcodes were implemented the same day, see the next section. Roll mode works
since 0.2026.1230.4.

### Roll mode: both commands implemented, sample readout still gated (2026-12-30)

Commit `2ae5773` implements the two rejected CFDC2110 commands after the original
handlers. Package 0.2026.1230.3 is installed as oem118.inf since 17:02:

    SYS 3B212EC3F1C2C8F17537B6811D86E11722EE3E3ABC4AAAC36EFE99A6EAAA736B
    INF CC97245F8B842EFF5DF9F84E73B6597EBDDD2652427FFB7272162EFB8535C3AF
    CAT 1708407B60B52DCBEBB6DA852ACE02AFC465189FEAD929CE093670F6407A7898

Rollback: `pnputil /delete-driver oem118.inf /uninstall`. The device then uses
0.2026.1230.2 (oem117.inf).

| Check | Result |
| --- | --- |
| New host test on the extracted driver code | 18/18 PASS |
| 798 distinct recorded CFDC2110 packets against the structural gate | only the two roll commands change from rejected to accepted |
| All earlier offline suites, release build | PASS, no warnings |
| Safe hardware batch | 11/11 PASS |
| Native XStream suite, 5 M samples, four channels, live mode | 14 PASS, 0 FAIL, 3 SKIP |
| Roll mode at 1 s/div | both commands succeed, but **FAIL**: no roll trace, then "Communication Failure" until XStream restarts |

RMICUM works: 313 reads, 4 to 1252 in steps of 4, one per roll interrupt (INTST
0x10, pending bit 0x0800), about every 38 ms.

**Next missing step.** After the second interrupt XStream reads the samples with
`0xCFDD219F` (METHOD_NEITHER). The driver returns STATUS_NOT_SUPPORTED by design.
XStream issued 11 such calls and then stopped acquiring. They are the first real
requests of this kind on record:

| Input (11 bytes) | Output length | Calls |
| --- | --- | --- |
| `01 01 02 C0000000 01000000` | 196 | 7 |
| `01 01 02 C0000000 02000000` | 388 | 4 |

They match the decoded layout: 1 channel, MAMSEQ channel 2, 192 bytes per launch
unit, 1 or 2 units. The data size equals the output length minus the 4-byte result.
The caller is a 32-bit process, and both pointers are below 4 GiB.

The driver-owned pool removes the main reason for the gate, because the board would
not receive caller pages. What remains is to capture the input safely, probe the
whole output buffer, and use the existing MAM launch with only MAMSEQ refreshed.
The owner approved implementing it the same day, see the next section.

### Roll mode working: sample readout implemented (2026-12-30)

Commit `54dbae0` implements `0xCFDD219F` for the observed one-channel form. Package
0.2026.1230.4 is installed as oem119.inf since 17:26:

    SYS BD810D2BD1388C4D624DA3B2A16EF359E1B35CF6A3838BD752303C4936C9694D
    INF 0261AB318C91229EF6FE9ABD6D9BDCE62149675F000288F51B48D417F09B49B7
    CAT 9DB2F29E97F76AF9BB2F6145DB20FADB9E24F3951F3D54CE8898F53E8A3E4AE8

Rollback: `pnputil /delete-driver oem119.inf /uninstall`. The device then uses
0.2026.1230.3 (oem118.inf).

**Implementation.** The register sequence of CFDC2138 moved unchanged into one shared
function. `0xCFDD219F` uses it without the MAMDAT and MAMPGO channel setup, as the
original does (`0x13DC6`, `0x12D6A`, `0x17CDC`): it refreshes MAMSEQ and writes the
launch units of the request to MAMRGO. The board only receives addresses of the
driver-owned pool.

Three deliberate differences from the original: the request is copied once before it
is checked, both user pointers are probed and guarded, and a failed transfer reports
no samples. The original reports the full size even after a failure.

| Check | Result |
| --- | --- |
| New host test on the extracted driver code, both acquisition requests | 32/32 PASS |
| All earlier offline suites, release build | PASS, no warnings |
| Safe hardware batch, before and after the roll tests | 11/11 PASS each |
| Roll mode at 1 s/div | 10 of 10 looks had new data, then fast acquisition works in the same XStream process |
| 0.25, 0.5 and 5 s/div, four channels | C2, C3 and C4 had new data in 5 of 5 looks |
| 100 and 1000 s/div, C1 | new data in 5 of 5 and 9 of 9 looks |
| Full native suite: 12 M samples, four channels, live mode, roll mode | 17 PASS, 0 FAIL, 3 SKIP (no known input signal) |
| Driver requests in the three recorded runs | 29247, none failed; 4812 of them `0xCFDD219F`, all with the full length |

Requested unit sizes were 64, 192, 384 and 448 bytes with 1 to 4 units per call.

Two observations that are not driver failures:

- In the four-channel run C1 hardly changed, because its saved offset of -0.7 V at
  50 mV/div puts the open input outside the ADC range. With offset 0 it updates.
- The first switch to 1000 s/div showed no new data for 5.6 s. XStream issued 1079
  ordinary CFDC2138 transfers in that time, all successful, which looks like an
  internal calibration. Two repeats of the same switch updated within 0.9 s.

Not tested: a known input signal, so the time and voltage accuracy of the roll trace
is not verified. Also untested are long roll runs, a DMA timeout on hardware, and
multi-channel `0xCFDD219F` requests, which XStream did not send and the driver rejects.

### Device access restricted, raw register write refused (2026-12-30)

Commits `fbb3469` and `354a847` fix review findings R3 and R7. Package 0.2026.1230.6 is
installed as oem121.inf since 19:19:

    SYS 618B12BAE4AE20B1F3CD685A62735F74C94EC05B3CA9EA18666EED106DE724E3
    INF 52E425D8DEFE43F5A389E285A4F82DD5FC405A35B4F22FA1098EFE718DE807AD
    CAT A1410430996332EABDC875F9D42B9E62650B1D6B1CC4032619622E34CA122C03

Rollback: `pnputil /delete-driver oem121.inf /uninstall`. The device then uses
0.2026.1230.5 (oem120.inf, access list without the integrity label), after that
0.2026.1230.4 (oem119.inf). Whether a rollback to 0.2026.1230.4 also removes the
access list from the device was not tested. XStream works with it either way.

| Who opens the device | 0.2026.1230.4 | 0.2026.1230.6 |
| --- | --- | --- |
| Service account (LOCAL SERVICE) | opens it, commands run | cannot open it |
| Logged-on user or administrator, read and write | commands run | commands run |
| The same, read-only or no access requested | commands run | opens it, every command is refused |
| The same at low integrity (sandboxed process) | not tested | no write access, every command is refused |
| `0xCFDC21C4` raw register write | reaches the register code | refused for everyone |

The table holds for the interface path, a name below it, and the device name. The
check is `tests/hardware/test-device-access.ps1`. It uses an unaligned offset, so no
register was written on either version.

- XStream does not need `0xCFDC21C4`. It is absent from all recordings of 2026-12-30
  and from those of the original driver. In September XStream used it to write 4, 2
  and 1 to START, but only while the driver rejected `0x00222400`.
- Windows labels device objects as low integrity, and PnP ignored a label stored for
  the device. In 0.2026.1230.5 a low-integrity thread could therefore still open the
  device for writing. The driver now sets the label itself at START_DEVICE.

| Check | Result |
| --- | --- |
| Offline access policy test | 10/10 PASS |
| All earlier offline suites, release build | PASS, no warnings |
| Safe hardware batch | 11/11 PASS |
| Native XStream suite with 12 M samples, four channels, live and roll mode | 17 PASS, 0 FAIL, 3 SKIP |
| Recorded XStream requests on 0.2026.1230.6 | 17030, none refused |

**Remaining exposure.** Any normal program of the logged-on user can still send the
commands that XStream uses, and read registers. XStream runs with the same rights, so
the driver cannot tell them apart by account. Not tested: a second interactive user
and a remote desktop session.

### PC restart with the installed package (2026-12-30)

The PC was restarted at 19:26 with 0.2026.1230.6 installed, 7.88 GiB of memory visible
to Windows. The driver loaded during boot and the card started without a problem code.
The system log since the restart holds no error from the driver, and no crash dump
was written.

| Check after the restart | Result |
| --- | --- |
| Installed SYS equals the package | PASS |
| Access test for three accounts and low integrity | identical to the run before the restart |
| Safe hardware batch | 11/11 PASS |
| Native XStream suite with 12 M samples, four channels, live and roll mode | 17 PASS, 0 FAIL, 3 SKIP |
| Recorded XStream requests | 20409, none failed |

This was a restart, not a start after the scope had been switched off.

### Known input signal (2026-12-30)

Package 0.2026.1230.6. The scope's own calibration output (square wave, 0.7 V) was
connected to C1 with a 10:1 probe. Every rising edge of a record was located and
compared with an even grid. The record rates were chosen so that a lost, repeated or
swapped 64 KiB block shifts the edges by a fraction of a period.

| Record | Edges found / expected | Largest deviation from the grid |
| --- | --- | --- |
| 12 M samples, 50 MS/s, 1 kHz, three records | 239 / 240.0 each | 1.9 samples |
| 12 M samples, 50 MS/s, 1 kHz, noise filter off, one record | 239 / 240.0 | 11.9 samples (0.024 % of a period) |
| 12 M samples, 2.5 GS/s, 100 kHz, three records | 479 to 480 / 480.0 | 2.5 samples |
| Roll 0.2 s/div, 250 Hz | 624 / 625.0 | 1.1 samples |
| Roll 0.5 s/div, 250 Hz | 1249 / 1250.0 | 0.8 samples |
| Roll 1 s/div, 250 Hz | 2499 / 2500.0 | 0.8 samples |

One edge fewer than expected is normal, depending on where the record starts. The
measured frequency was 999.99 Hz. The signal comes from the same instrument, so this
does not prove the absolute accuracy of the timebase.

**Voltage, first attempt: not passed.** The native suite with `/vpp:0.7 /hz:1000` gave 18 PASS, 1 FAIL,
1 SKIP. The failure is the C1 amplitude, 0.33 V instead of 0.7 V.

- The level changed by itself. Repeated records with unchanged settings gave settled
  steps from 0.16 V to 0.66 V, and an edge shape that changed from overshoot to a slow
  rise. The best records span 0.685 V.
- During 11 seconds of this drift the driver received the same 20 requests each second,
  with no new payload. Switching coupling, range or bandwidth did not trigger a change.
- This points to the analog side, most likely the probe contact. A fault in the C1 input
  stage is not excluded.

**Voltage, after the probe was attached again: passed.** From the fourth record on the
level stayed at 0.690 V with a spread below 0.002 V, and the edge shape was clean. The
first three records still showed 0.658 V. Settled step, calibration output at 0.7 V:

| Range | Offset | Step |
| --- | --- | --- |
| 0.1 V/div | -0.35 V | 0.683 V |
| 0.2 V/div | -0.7 / -0.35 / 0 V | 0.680 / 0.690 / 0.679 V |
| 0.5 V/div | -0.35 V | 0.690 V |
| 1 V/div | -0.35 V | 0.684 V |

At 0.2 V/div the output settings 0.2, 0.5 and 1 V measured 0.203, 0.491 and 0.972 V.
Settings that cut off the signal at the edge of the screen are left out. The output and
the probe were not checked with a second instrument, so the remaining 1 to 3 % cannot be
assigned to the scope, the probe or the output.

The roll records need the C1 setting "Enhanced resolution" at None. The scope was set to
+3 bits. This XStream noise filter reduces a 250 Hz signal to half its height at
0.5 s/div and to almost nothing at 1 s/div. That is not a driver fault.

All 12937 recorded requests of the suite run succeeded.

### Repeated suite and a pause of the live view (2026-12-30)

Package 0.2026.1230.6, calibration signal on C1. The full native suite ran 16 times in
about nine minutes: 15 runs with 21 PASS, 0 FAIL, 1 SKIP, and one run with one FAIL. All
242789 recorded requests succeeded. The amplitude stayed between 0.684 V and 0.687 V,
and no deep or roll record had a gap.

The one FAIL, and an identical one in an earlier run, was "Live acquisition keeps
updating". The display kept an old record for about four seconds. The driver is not the
cause:

- In the 15 good runs XStream reads blocks of 334848 bytes during this check. In the
  failed runs it reads several hundred blocks of 5120 and 8192 bytes from all six
  converter ids instead. It does the same after a change of the vertical range.
  This is XStream's own calibration.
- Both calibrations started about 130 seconds after XStream was started. No other extra
  one occurred in the nine minutes.
- Prediction test: XStream was restarted and the live view watched in that window. The
  display paused for 8 of 26 looks and then went on by itself.

The live check now reports such a pause and fails only if the updates do not resume.
Whether the original driver shows the same pause was not compared.

### Stale completion before GO and bounded waits (2026-12-30)

Commit `012e0a9` fixes review findings R4 and R9. Package 0.2026.1230.7 is installed as
oem122.inf since 21:42:

    SYS 019BD3B13A922289068C7228271C36928FA38D9A97B0C434BE3108DA04852C16
    INF 54919AF504EE6A0B13BCCBE9E4975155E3EB60F356B7E80B406480AE9239B07C
    CAT 7FABE0EA739DE10195A7D7290341710A999B65ED9CA82C95A240C1E323D8B745

Rollback: `pnputil /delete-driver oem122.inf /uninstall`. The device then uses
0.2026.1230.6 (oem121.inf).

**R4.** One INTST read with XStream closed returned `0x00000020`. The completion bit is
clear at idle, so the fault is a rare case and not a permanent state. The driver now reads
INTST once before it arms a transfer. If bit 0 is set, it acknowledges it with the two
writes that the ISR uses for this source, `IIMCL = 0` and `INTST = 1`. If the bit stays
set, the request fails with STATUS_DEVICE_BUSY before GO and without quarantine. An
interrupt between arming and GO still leads to quarantine as before.

**R9.** `0x00222C00` and the family-2 timer are limited to 214748 ms, the longest wait
that the 32-bit multiplication of the original allows. Both waits also end when STOP,
REMOVE or a power-down closes admission. XStream uses 1, 10 and 100 ms for the timer and
never sent `0x00222C00` in the recordings of 2026-12-30.

| Check | Result |
| --- | --- |
| Offline: transfer runtime with a stale, a stuck and a missing completion bit | 25/25 PASS |
| Offline: launch order of CFDC2138, CFDD219F and MTT | 35/35 PASS |
| Offline: wait times, new `tests/dry/test-legacy-wait.ps1` | 14/14 PASS |
| All other offline suites, release build | PASS, no warnings |
| Access test for three accounts and low integrity | identical to 0.2026.1230.6 |
| Safe hardware batch | 11/11 PASS |
| `0x00222C00` on the scope, short delays | 0, 1, 20, 250, 1000 ms took 24, 9, 30, 250, 1007 ms |
| `0x00222C00` on the scope, request of 1202501000 ms (13.9 days) | returned after 214.8 s |
| Native XStream suite | 21 PASS, 0 FAIL, 1 SKIP |
| Recorded XStream requests | 16659, none failed |

Not tested on the scope: a stale completion bit, because it must not be forced, and a
STOP or REMOVE during a wait.

### Interrupt mask on stop and transfer ownership (2026-12-30)

Commit `b183332` fixes review findings R8, R10 and R11. Package 0.2026.1230.8 is
installed as oem123.inf since 22:14. It was built from a commit with the same tree and
an earlier message:

    SYS 5E463277FBF5A9E50B64D6A398F536D07D993BF0986C5A35222228ABD7AB7DB5
    INF 4DBF6877DD7003F19587A6892C1CB381FE048CF6E6E1C92C6D997CD7035C032E
    CAT 9D0CF05B1F4444F21E946AA4835F576E7BFF92DA8D991E25C45D73B8FF0BB029

Rollback: `pnputil /delete-driver oem123.inf /uninstall`. The device then uses
0.2026.1230.7 (oem122.inf).

**R8.** STOP and REMOVE write `INTEN = 0` under the interrupt lock and read INTST once to
push the write to the board. Then the handler is disconnected. The original writes the
same value on removal. A board that is gone or powered down is not touched. This masks
interrupts only and does not stop DMA.

INTEN cannot be read back: BAR0 + 0x84 returns the interrupt status. A read of 0x84
before or after a device restart therefore proves nothing about the mask. The evidence
is the driver's own record: after an XStream session it held `0x0E`.

**R10.** A transfer is released when the handle that registered it is closed. The
original releases all transfers of the process on every close; this driver keeps the
transfers of the other handles. Tokens are still valid for the whole process.

CFDC2124 now checks the buffer and releases the pages again. Each MAM or MTT request locks
them for its own duration. A buffer that the client frees in between fails that request
before GO. No caller page stays locked between requests, whatever happens to the
handles.

**R11.** The record is complete before it enters the list, and nothing reads it after the
mutex is released.

| Check | Result |
| --- | --- |
| Offline: ownership, page locking and interrupt mask, new `tests/dry/test-transfer-ownership.ps1` | 25/25 PASS |
| Offline: acquisition requests with page locking | 38/38 PASS |
| All other offline suites, release build | PASS, no warnings |
| Scope, 0.2026.1230.7: close one of two handles | FAIL, the other handle's transfer was gone |
| Scope, 0.2026.1230.8: the same, new `tests/hardware/test-transfer-ownership.ps1` | PASS |
| Scope: owner exits with 8 registered buffers while a duplicate handle stays open | PASS, Windows kept running, 8 transfers released on the last close |
| Scope: device restart after an XStream session | INTEN `0x0E` cleared, card OK |
| Access test for three accounts and low integrity | identical to 0.2026.1230.7 |
| Safe hardware batch, before and after XStream | 11/11 PASS |
| Native XStream suite | 21 PASS, 0 FAIL, 1 SKIP |
| Recorded XStream requests | 22276, none failed |

Not tested: a power-down (see the section on shutdown below). An MTT request with the new page locking was only tested offline.

### Completion together with a board error (2026-12-30)

Commit `7e5271e` fixes review finding R5. The owner chose the behaviour of the original.
Package 0.2026.1230.9 is installed as oem124.inf since 22:58:

    SYS 31AD960A58998A8AFDD418653F02D60B0AD8481BDA34A3D9B11A5B4327AEB4BC
    INF 72D9B20ADB5643986383220096E81C3C1CEB880C0C92166299CC4BBC339138CA
    CAT 1FDC3151BF340FDF3641C60348CE8E53BF2F45E889F681C8800B2FC44EDA5A30

Rollback: `pnputil /delete-driver oem124.inf /uninstall`. The device then uses
0.2026.1230.8 (oem123.inf).

One interrupt can carry the completion bit and an ERRS event. The driver treated that
transfer as unknown: the request timed out after 5 s and all further DMA was refused until
a driver reload. The same error one interrupt earlier or later had no such effect. The
original DPC `0x11390` evaluates its sources independently.

The completion now counts. The client gets the data and learns of the error through
CFDC218C and CFDC2194, as before. The data of such a transfer may be wrong, as with the
original. The driver writes one trace line for this case.

Unchanged: a completion before GO, a transfer without completion, and a board that reads
as all ones still end in quarantine.

| Check | Result |
| --- | --- |
| Offline: real ISR and DPC with a register model, new `tests/dry/test-interrupt-service.ps1` | 16/16 PASS |
| The same test against `b183332` | shows the defect |
| All other offline suites, release build | PASS, no warnings |
| Safe hardware batch, before and after XStream | 11/11 PASS |
| Transfer ownership and access test on the scope | PASS, identical to 0.2026.1230.8 |
| Native XStream suite | 21 PASS, 0 FAIL, 1 SKIP |
| Recorded XStream requests | 21956, none failed |
| Driver messages during the suite, filter checked with a known message | no completion with a board error, no quarantine |

Not tested on the scope: the error case itself, because it must not be forced.

### Shutdown, stack checks and the installation script (2026-12-30)

Package 0.2026.1230.10 from commit `c151d4b` is installed as oem125.inf since 23:39:

    SYS 8B325584AF4C5E5A58598A0BFE107D2538F73C0494C4227EE70A37857FF5A726
    INF 311BB7F9345FFA10F841A747C950C618DFE0BA96F72561648D3FBBF5472AA251
    CAT 59C229F233E382F981B919737F816C54510B876FB2551922C4D84592D08951CE

Rollback: `pnputil /delete-driver oem125.inf /uninstall`. The device then uses
0.2026.1230.9 (oem124.inf).

**Shutdown.** The original writes INTEN = 0 when the device powers down (`0x1B096`,
`0x138D4`). The x64 driver only reacted to a device power IRP. It never requests one, so
its power-down branch was never reached. It now also handles the system state
`PowerSystemShutdown`: it closes admission, drains the requests, masks the board and
forwards the IRP. XStream leaves INTEN at `0x0E` when it exits.

Sleep is unchanged and not handled in this version (review finding R17). For the next one
see [sleep support](#sleep-support-and-first-sleep-test-2026-12-31).

**Stack checks (R14).** `BufferSecurityCheck` is on. The entry point already initialized
the cookie for wdmsec.lib.

**Installation script (R13).** `scripts/build-test-install.ps1` no longer deletes the
bound package.

| Check | Result |
| --- | --- |
| Offline: real power handler, new `tests/dry/test-power.ps1` | 14/14 PASS |
| Offline: script functions with a pnputil replacement, new `tests/dry/test-install-script.ps1` | 9/9 PASS |
| The first script check against the old script | shows the defect |
| All other offline suites, release build | PASS, no warnings |
| Functions with a stack cookie in the binary | 6, before 2 |
| Safe hardware batch, before and after XStream | 11/11 PASS |
| Transfer ownership and access test on the scope | PASS, identical to 0.2026.1230.9 |
| Native XStream suite | 21 PASS, 0 FAIL, 1 SKIP |
| Recorded XStream requests | 22385, none failed |
| PC restart after an XStream session, 23:48 | clean shutdown, no bug check, driver loaded at boot |
| After the PC restart: hardware batch before and after XStream | 11/11 PASS |
| After the PC restart: native XStream suite | 21 PASS, 0 FAIL, 1 SKIP |
| After the PC restart: recorded XStream requests | 26010, none failed |

The register write during a real shutdown cannot be observed: no log survives that
phase, and INTEN does not read back.

### Limits of the request recordings (2026-12-31)

The recordings behind "Recorded XStream requests" in this document are not complete. The
driver keeps the last 256 requests, and `lecdiag trace-capture` cannot always read them
fast enough. The sequence numbers show how many are missing:

| Recording | Recorded | Missing |
| --- | --- | --- |
| Loop, 0.2026.1230.6 | 242789 | 2.9 % |
| Other recordings with 12000 or more requests, 0.2026.1230.4 to 0.2026.1230.6 | 12087 to 30133 | 1.5 to 11.8 % |
| 0.2026.1230.7 | 16659 | 1.8 % |
| 0.2026.1230.8 | 22276 | 6.8 % |
| 0.2026.1230.9 | 21956 | 4.7 % |
| 0.2026.1230.10 | 22385 | 6.4 % |
| 0.2026.1230.10 after the PC restart | 26010 | 18.6 % |

"None failed" therefore covers the recorded requests only. A failed request in a gap is
not excluded by the recording. The suite results do not depend on it.

### Endurance run and a live view starved of processor time (2026-12-31)

Package 0.2026.1230.10, calibration signal on C1. The full native suite with 150 s of live
acquisition ran in a loop from 00:06, with a restart of XStream after 30 cycles. The run
stops at the first finding that is not explained. It stopped at 02:21 in cycle 39.

| | Result |
| --- | --- |
| Cycles | 38 good, 1 with a FAIL |
| Recorded XStream requests | 5423284, none failed, 0.54 % missing |
| Driver messages about errors | none |
| Hardware batch before and after | 11/11 each |
| XStream | 115 to 120 MB, 1232 to 1263 handles, no trend |
| Driver allocations (tag `LS65`) after 8.8 million | 3, together 8352 bytes |

The nonpaged pool of the whole system grew from 106 MB to 141 MB. It does not belong to
the driver, as the last row shows.

The FAIL was "Live acquisition keeps updating": 170 of 190 looks had new data. Acquisition
ran at less than half its usual rate, with pauses of up to 3.6 s, and then went on by
itself. No request failed.

**Cause: XStream did not get enough processor time.** The scope has four cores.

- The Visual Studio background download ran from 02:17:38 to 02:25:30 and covers the whole
  cycle. It used about 1.2 cores. The two cycles right after it passed.
- The test itself took two shares. The kernel capture tool uses a full core, and XStream
  was started by a scheduled task, which runs it below normal priority.
- Controlled comparison: live acquisition for 11 s per step, with a hashing load below
  normal priority switched on and off, and the state of XStream's threads sampled ten
  times per second.

| Load | Acquisitions/s, XStream below normal | Longest pause | Acquisitions/s, XStream normal | Longest pause |
| --- | --- | --- | --- | --- |
| none (three steps) | 46.0 to 47.6 | none | 47.0 to 47.7 | none |
| 1 thread | 33.8 | 0.05 s | 42.4 | none |
| 2 threads | 0 | whole step | 3.3 | 0.46 s |
| 2 threads and disk reads | 0.7 | 11.4 s | 8.9 | 0.14 s |

A pause here is a gap of more than 50 ms between two requests. The live check failed in
the first run and passed in the second. During the pauses two to three XStream threads were
ready and waited for a core. None was waiting inside a driver request.

The test now starts XStream at normal priority, as a start from the desktop does, and runs
the capture tool below normal.

**Second part, 02:39 to 07:03, with that setup.** If only the live view pauses while another
program uses at least 60 s of processor time in the cycle, the cycle is counted and the run
goes on, for at most four such cycles.

| | Result |
| --- | --- |
| Cycles | 75 good, 2 with a paused live view beside the background download |
| Recorded XStream requests | 11502271, none failed, 0.75 % missing |
| Driver messages about errors | none |
| Hardware batch before and after | 11/11 each |
| XStream | 119 to 121 MB, 1228 to 1247 handles, no trend |
| Nonpaged pool of the whole system | 138 to 145 MB |
| Driver allocations (tag `LS65`) after 26 million | 3, together 8352 bytes, as at the start |

The background download started again at 05:17:17 and ended at 05:24:18. Cycles 47 and 48
are the two that overlap it, and the only two with a FAIL: 138 of 197 and 180 of 200 looks
had new data. The longest pauses were 7.5 s and 6.8 s, so normal priority alone does not
prevent them. Both cycles went on by themselves and all their other checks passed. The
pauses again lie between a finished transfer and the next command. Thread states were not
sampled in these two cycles. In the comparison above threads of XStream waited behind a
below-normal load even though XStream ran at normal priority, so some of its threads
probably use a lower priority.

Over the whole night all three cycles with a paused view overlap the background download,
and none of the other 113 failed. Two more cycles between the parts also passed. Programs
that use one or more cores should not run during measurements on this scope. The original
driver was not compared.

## Sleep support and first sleep test (2026-12-31)

**Change.** `aacc607` handles sleep (R17). The driver closes admission, drains the
requests, masks the board and requests D3. After D0 it runs the startup probe, writes the
state of the original's [resume sequence](original-driver-analysis.md#sleep-and-resume),
opens admission and signals `HibernateUp`. The hibernation handshake followed in `09af194`.

Installed as oem127.inf / 0.2026.1231.1:

    SYS 84A4C7D60B2FFAB82B61275A77C73AEF0F6EB1E4C6D904D12EAC2109DA9C65FF
    INF 591ED60F7ABCF71035E7664851EB80812477E534288E16737FE5E2EFF28A33E5
    CAT DC630E5B295D3B7149E846EED2151CBB6DFBBA2582F58B85B528EA9FD9347588

Rollback: `pnputil /delete-driver oem127.inf /uninstall`. The device then uses
0.2026.1230.10 (oem125.inf).

| Check | Result |
| --- | --- |
| Offline tests, 15 scripts | PASS |
| Hardware batch after the installation | 11/11 PASS |
| Native XStream suite | 21 PASS, 0 FAIL, 1 SKIP |
| Sleep with XStream open and live view running | **System crash before the sleep** |
| Hardware batch after the crash and restart | 11/11 PASS |

**Crash.** Bug check `0x10D` (WDF_VIOLATION), parameter 1 = `0xD`, at 10:40:45, in the
moment the system was sent to sleep. The minidump names the device and its driver:

- Parameter 2 is the device object of `\Driver\sctouch`, the ScreenCoder touch driver
  (oem126.inf, branch `feature/screencoder-touch-20261231`).
- Parameter 3 is a device power IRP for D3 to this device.
- The stack is `PopIrpWorker`, `FxDevice::DispatchWithLock`,
  `FxPkgFdo::DispatchDeviceSetPower`, `FxVerifierBugCheckWorker`.

The touch driver declares itself the power policy owner. HIDCLASS already is the owner
for its collections: `HidpPdoPower` requests the device power IRP itself. KMDF stops the
system when an owner receives an IRP that it did not request.

The acquisition driver is not on the crash stack. The dump does not show how far its own
power-down had come, so the test says nothing about R17.

`HidpPdoPower` requests D3 for every system state other than S0, so a normal shutdown or
restart with that version probably crashes in the same way. This was not tested.

**Second test, 11:07 to 11:09.** Touch driver 1.0.0.2 (oem128.inf, `2cf63e7`) leaves the
power policy to HIDCLASS. A normal restart with it was clean. The system then slept for
29 s with XStream open and live view running. It was woken by hand before the timer, so the
timed wake is not tested. There was no bug check, and the touch devices returned to D0.

The acquisition card did not come back. Kernel log, UTC:

    10:07:59.330 POWER: minor=0x02 type=1 state=4
    10:07:59.330 IRQ masked: INTEN 0x0000000E -> 0
    10:07:59.330 POWER: device state D3 status=0x00000000
    10:08:26.830 POWER: minor=0x02 type=1 state=1
    10:08:26.920 POWER: device state D0 status=0xC000000E

- The way into sleep worked: requests drained, board masked, D3.
- PCI.SYS failed the D0 request with STATUS_NO_SUCH_DEVICE. In its power-up timer callback
  it reads the identity of the device once and returns this status if the read fails or the
  identity differs (static reading of the 19045 binary).
- The driver kept refusing requests, as designed. XStream stayed responsive, without new
  data, and closed normally.
- About 4.5 minutes later a device restart succeeded at once: D0, START bit 0 set. Hardware
  batch 11/11, native suite 21 PASS, 0 FAIL, 1 SKIP, without a system restart.

So the board was probably not ready yet after the wake. How long it needs was not measured.

**Change.** `59d2532` repeats the D0 request every 250 ms, up to 40 times, while it holds the
system power IRP. PCI.SYS keeps no state from a failed attempt that would refuse the next
one (same static reading). Offline tests: 15 scripts PASS.

**Third test, 11:32 to 11:34.** 0.2026.1231.2 (oem129.inf, `59d2532`) was installed at 11:29:
hardware batch 11/11. The system slept for about 70 s with XStream open and live view running,
and woke by the timer. There was no bug check. The card still refused requests. UTC:

    10:33:45.800 POWER: minor=0x02 type=1 state=1
    10:33:45.890 POWER: device state D0 status=0xC000000E
    10:33:46.150 POWER: minor=0x02 type=1 state=1
    10:33:46.166 LEGACY_START: START readback=0x00000000 bit0=0
    10:33:47.381 POWER: board set up again, status=0xC0000001
    10:33:47.381 POWER: device state D0 status=0x00000000

- The repeated D0 request worked: the second attempt succeeded, 350 ms after the first
  request.
- START bit 0 was clear right after it. The startup probe tries once, so the driver stayed
  closed, as designed.
- XStream stayed responsive without new data. It had changed the trigger mode to Single, as
  in the second test.
- A device restart 200 s later found START bit 0 set at once. The PCI configuration was the
  same as before the sleep. Hardware batch 11/11, native suite 21 PASS, 0 FAIL, 1 SKIP.

So the board most likely needs more time until START works. How long is still not measured.

**Change.** `9e89027` repeats a silent START attempt every 250 ms, up to 40 times, before the
startup probe, and traces each one. Offline tests: 15 scripts PASS, six deliberate faults
caught. Built as 0.2026.1231.3.

**Fourth test, 11:57 to 11:59.** 0.2026.1231.3 (oem130.inf, `9e89027`): hardware batch 11/11.
The system slept for about 70 s with XStream open and live view running, and woke by the
timer. There was no bug check, and the card came back by itself:

- The second D0 request succeeded. START bit 0 was set 3.1 s after the wake, at the eleventh
  attempt, and the board was set up 3.8 s after the wake.
- The PCI configuration was the same as before the sleep.
- XStream did not go on. It showed "Unable to Arm the Board" and sent no more requests, also
  after its messages were confirmed and the trigger mode was set to Auto. A restart of
  XStream alone was enough.

XStream measures until the power goes down, and its first request after the wake was refused.
See [how XStream handles sleep](original-driver-analysis.md#sleep-and-resume).

**Experiment without sleep.** The events of `0x00223100` were signalled by hand to a running
XStream. After `HibernateDown` it answered with `HibernateDownReady` within 0.3 s and stopped
all requests. After `HibernateUp` it set up the board, measured again by itself and showed no
message. `HibernateUp` alone had no visible effect on a measuring XStream.

**Change.** `09af194` uses these events for every sleep state. When the system asks about
sleep, the driver signals `HibernateDown` and waits up to 30 s for `HibernateDownReady`.
`HibernateUp` follows when requests are accepted again, when the wake fails, or when the
system stays awake. Offline tests: 15 scripts PASS, six deliberate faults caught.

Installed as oem131.inf / 0.2026.1231.4:

    SYS 6D272C81080305777AF32972565287763E1DDF7DE1EBFCB5CF5ED9496F2A7822
    INF 2EC02BF7834028F758549A7970D0DDFF9E0F141471C78982B0AAAA9DD033854B
    CAT 16F31C63B635AAB995740D55C9738F0A4C509BA3D24EB6F69E62231214CC4C5B

Rollback: `pnputil /delete-driver oem131.inf /uninstall`. The device then uses
0.2026.1231.3 (oem130.inf).

**Fifth and sixth test.** Both with XStream open and measuring, about 70 s of sleep, wake by
the timer, no bug check and no card restart afterwards:

| Check | Fifth, 12:20, 10 us/div | Sixth, 12:28, roll mode at 1 s/div |
| --- | --- | --- |
| XStream answers before the sleep | PASS | PASS |
| Card works again by itself | PASS, 3.8 s after the wake | PASS, time not recorded |
| XStream error message | none | none |
| Trigger mode after the wake | Stopped | Stopped |
| Live view after setting Auto | 8 of 8 | 5 of 5 in roll mode, then 5 of 5 at 10 us/div |
| Hardware batch | 11/11 PASS | 11/11 PASS |
| Native XStream suite | 21 PASS, 0 FAIL, 1 SKIP | 21 PASS, 0 FAIL, 1 SKIP |

The kernel log of the sixth test ends before the wake, because the capture time was set too
short. The card check 1 s after the return to the test program passed.

**What the user sees.** XStream is in trigger mode Stopped after the wake and measures again
after Auto is selected. XStream does this itself: its resume handler sets the trigger mode.

**Seventh test, 14:06, XStream closed.** Same driver, 0.2026.1231.4. No bug check, the card
worked again by itself 3.7 s after the wake, hardware batch 11/11. XStream then started and
measured normally, native suite 21 PASS, 0 FAIL, 1 SKIP. But the way into sleep took 30 s:

    13:06:07.327 POWER: minor=0x03 type=0 state=4
    13:06:37.342 POWER: client asked to pause, status=0x00000102
    13:06:37.347 POWER: device state D3 status=0x00000000

The driver kept the events of the closed XStream until the device was stopped, so it asked a
client that was gone and waited the full time. The wake by the timer came about 21 s after
the set time, 60 s after the board lost power. When it lost power, 39 s were left until the
set time. In the other timed tests with a kernel log at least 60 s were left, and the wake
was on time. So a minimum of 60 s is likely, but it was not examined.

**Unplanned sleep, 14:11 to 14:56, XStream closed.** After a timer wake without user input
Windows sleeps again after two minutes. The test program had released its lock too early. The
system slept for 45 minutes and was woken with the power button. The card worked, XStream
started and measured (5 of 5 looks with new data). The hardware batch was not repeated.

**Change.** `7f76b4d` releases the three events when the handle closes through which they
were registered. This also ends a wait that is running. XStream registers them through one
of its first handles, and those stay open until it ends. Offline tests: 15 scripts PASS, six
deliberate faults caught.

Installed as oem132.inf / 0.2026.1231.5:

    SYS B2F1EFBCDD7F75645C5313500423DDC4633539A338642CFF38AC31B8079E26E9
    INF 4124A8C9BF3AEE59A2A27184709680C85EAF7AF2A291619BA1DBD81F8A67BF31
    CAT 069BC9BA858BADCF57266A6ED86437C942D70140694C48A1A5354EE7D3798F6F

Rollback: `pnputil /delete-driver oem132.inf /uninstall`. The device then uses
0.2026.1231.4 (oem131.inf).

**Tests with 0.2026.1231.5.** Both about 70 s of sleep, wake by the timer on time, no bug
check. XStream was closed between the two tests, so the second one is the case that failed:

| Check | 15:06, XStream measuring | 15:09, XStream closed before |
| --- | --- | --- |
| From the question about sleep to D3 | 16 ms | 13 ms, no pause request |
| Card works again by itself | PASS, 3.7 s after the wake | PASS, 3.7 s after the wake |
| XStream | no error message, Stopped, 6 of 6 after Auto | starts and measures normally |

Hardware batch 11/11 after the installation and after the second sleep. Native suite after the
second sleep: 21 PASS, 0 FAIL, 1 SKIP. The touch devices work.

**Not tested.** Sleep during a self-calibration or a transfer of long records. Hibernation
(S4), hybrid sleep and fast startup cannot occur on this instrument, because hibernation is
switched off.

## Merged driver (2027-01-01)

The branch `integration/main-merge-20270101` starts at `main` `8158c71` and joins the pool
driver, the docs, the test corrections and the touch driver. From `analysis/re-closure-20261230`
only its three documentation commits were taken, because that branch carries the older DMA code.

In `driver/` the merge result `e1750eb` differs from `7f76b4d` (0.2026.1231.5) only by
`SetOneRegister` (`0x0022303C`) from `main`. Installed as oem133.inf / 0.2027.101.1:

    SYS CC003276CA24A7A64782AA0907B121CEE96A3B41EC1175184ACC4ADD2DA3CE03
    INF 56E8445965ACAA1693A703CA17C5EEE5228F0E70DB065307242A46550D405847
    CAT 48E754E34D81B0841857FECF2DAACFD8FA05850DD15D739BD975B142A96649E5

Rollback: `pnputil /delete-driver oem133.inf /uninstall`. The device then uses
0.2026.1231.5 (oem132.inf).

| Check | Result |
| --- | --- |
| Offline tests, integration test, release build | 16 of 16, PASS, PASS |
| Hardware batch after the installation and after the suite | 11/11 both times |
| Native XStream suite, 12 M samples on four channels and roll mode included | 21 PASS, 0 FAIL, 1 SKIP (no probe name given) |
| Recorded driver requests | 28,723, none failed, no `0x0022303C` among them |

**SetOneRegister reopened a closed path (R18).** The function from `main` checked length and
index only. Any logged-on user who can open the device could write the DMA address and GO
registers, ONEWIRE and GPIODAT. The raw register write `0xCFDC21C4` has been refused for exactly
this reason since `fbb3469`. XStream uses `SetOneRegister` only on its service page for kernel
PCI registers; no recording of normal operation contains it.

`b92ea8e` refuses 28 of the 43 entries with STATUS_ACCESS_DENIED:

- programmed by the driver only: ERRS, START, SGTA, IIMTC, IIMCL, INTST, INTEN, CLRERR, CLRIRQ,
  JTAGNUM, JTAGDAT, MAMDAT, MAMPGO, MAMSEQ, MAMRGO, MTTCTL, MTTRGO, GPIODIR, GPIODAT, ONEWIRE;
- read-only: FVER, IIMST, SPIDIN, JTAGDIN, MTTNUM, ACQFVER, RMICUM, ACQCUM.

The other 15 stay writable, among them TxCount, the only register the original client was
recorded writing. The new `test-set-one-register` runs the real function and the real table on
the host: 13 checks PASS, six deliberate faults caught. All 17 offline tests, the
integration test and the release build pass.

Installed from `148d202` as oem134.inf / 0.2027.101.2:

    SYS 4DC7774AB47718EB6751E56722C10C53F9989BADCE2BC28B2F59A50EE3AE1336
    INF B65F74B06E3D911B962C230FA7390CFE1B28A822180A1B78EB6F4809AA0510ED
    CAT 18C3021AA0B465AB2733B8D8E510C1B09E11BD2783439F3B3880896789264415

Rollback: `pnputil /delete-driver oem134.inf /uninstall`. The device then uses
0.2027.101.1 (oem133.inf).

Hardware batch 11/11 after the installation and after the suite. Native XStream suite:
21 PASS, 0 FAIL, 1 SKIP. 46,159 recorded requests, none failed, no `0x0022303C` among them.

**Not tested.** The refusal of a protected register on the scope. Sleep was not repeated with
the merged driver, its power code is unchanged.

## Driver Verifier (2027-01-01 and 2027-01-02)

Driver under test: 0.2027.101.2 (`148d202`, oem134.inf), Windows 10 build 19045, kernel
10.0.19041.6456, `LecS65AcqDrv.sys` only.

**Do not switch DMA checking on with `verifier /volatile`.** The first attempt did, without a
restart, and the PC stopped on 2027-01-01 at 19:03:20 with bug check `0xE6`, parameter 1 `0x18`
("driver has attempted to access an adapter that has already been released"). The stack is
`LecS65Pnp` -> `LecDmaRuntimeStart` -> `LecDmaAllocateCommonTable` -> `VfAllocateCommonBuffer`.
The driver had requested the adapter with `IoGetDmaAdapter` immediately before. The minidump
and the kernel code show why Windows objected:

1. `VfSetVerifierInformation` calls `ViHalApplySettings` before it stores the new flag word, so
   that function decides on the old flags. Switching DMA checking on sets
   `ViDMADisabledNoRebootNeeded` to 1, switching it off enables the checks. The dump holds the
   flag word `0x8BB` together with `ViDMADisabledNoRebootNeeded` = 1.
2. `verifier /volatile /adddriver` set the flags back to 0. The kernel log of the second load
   says `flags 0x0`. By rule 1 that load was the one with DMA bookkeeping. The verifier keeps
   its record of the adapter, and a reference to it, after the driver has released the adapter.
3. At the third load `VfGetDmaAdapter` skipped its bookkeeping because of the switch and did
   not remove the old record. `HalGetAdapterV3` looks for an existing adapter of the device
   first and returned the same object, still with the verifier's function table.
4. The first call through that table found the old record with a count of 0.

The record in the dump names the previous, unloaded driver image as its creator, which agrees
with this order. The command that started the third load was not recorded, and the crash was
not reproduced. No driver change follows from it.

Use this instead. The settings apply to the next start only:

    verifier /flags 0x209BB /driver LecS65AcqDrv.sys
    verifier /bootmode oneboot

**Result: no violation.** One start with these settings, 2027-01-01 20:49 to 2027-01-02, XStream
8.5.1.1. Special pool, IRQL, pool tracking, I/O verification, deadlock detection, DMA checking,
security checks, miscellaneous checks and DDI compliance checking were active
(`0x209BB`, confirmed by `verifier /query` and by the kernel log of every load).

| Check under Driver Verifier | Result |
| --- | --- |
| Start of the PC with the card driver | no violation, card OK |
| Normal use of XStream by the owner from 23:19 to about 02:03 | no violation, about 2.9 million requests since the start of the PC |
| Hardware batch, before and after the reloads, three times | 11/11 each time |
| Native XStream suite with a fresh start of XStream, last three of four runs | 21 PASS, 0 FAIL, 1 SKIP each time; 79,067 recorded requests, none failed |
| Card disabled and enabled three times (Unload, pool release, new adapter) | no violation, no leaked allocation, card OK |

The third and fourth load are the case that crashed after the volatile switch.

**First suite run: no input signal.** The run at 02:05 stopped at the C1 amplitude, 0.012 V instead
of 0.7 V. The acquisitions before it delivered new numeric data, and no request failed.
Every start command common to the good runs was also sent in this run. The signal was there
again at 02:09 and stayed for the next three runs, with no change to the driver. The cause is not
known; a loose probe would explain it.

That run also showed a defect in `tests/xstream/test-xstream-native.vbs`: without a signal
XStream returns no frequency, the script ended with an error, and the time base, vertical scale,
offset and P1 kept the test values. The script now reports FAIL, restores the settings and
continues. Checked with stand-in objects: the old version stops, the new version reports and restores.

**Disabling the card while XStream is open.** Windows refuses it (event 225, `pnputil` exit 3010) and
XStream continues, but the card is then marked to be disabled at the next start
(`ConfigFlags` = 1) and `pnputil` refuses to enable it. `Enable-PnpDevice` clears the mark.

**Not covered.** Surprise removal, a failed START, sleep and the board error path under Driver
Verifier, low-resource simulation, and systems other than this one.
