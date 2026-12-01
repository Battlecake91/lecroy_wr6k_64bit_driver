# Current restoration status

**Owner functional PASS: historical reference recovered.**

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

Earlier recovery candidate, oem99 and oem108 failed XStream descriptor
initialization in the later environment. These are historical failure
observations; see [recovery history](prototype-recovery-status.md).
Original x86 system also reported working. Do not infer a comprehensive
hardware acceptance matrix. Preserve experimental branches only as evidence.

Next proposed work: [scoped RAM/DMA compatibility analysis](oem100-ram-dma-compatibility.md). Analysis only; owner approval required before implementation.


## Active owner authorization (2026-12-01)

The owner accepts `2f21a53d92ca283c42e322f2fc661c67a986e855` as the best-supported oem100 source baseline despite unresolved cryptographic provenance. Active source branch: `feature/oem100-ram-dma32`. The owner authorizes M1 review and the bounded >4 GiB DMA implementation and offline tests only; all functional preservation, DMA safety and stop criteria remain binding. No installation or hardware test without separate approval. This supersedes older pending source-selection and scope-approval statements, not safety gates. See `docs/oem100-ram-dma-compatibility.md` for current technical decisions.
