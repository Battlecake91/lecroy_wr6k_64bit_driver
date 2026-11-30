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
