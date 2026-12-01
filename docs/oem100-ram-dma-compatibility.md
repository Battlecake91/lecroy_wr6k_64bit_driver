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
