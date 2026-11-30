# Current restoration status (2026-11-30)

**Owner freeze remains in force.** Historical oem99.inf 0.2026.930.23
restored; installed/exported SYS hash matches
24FD50347927FAD214007B6D52D4C32104CAB517E4BBA8937DEC3CC099F916A5.
Owner functional test FAILED at CAAcqDescBuilder::Init, Timebase Descriptor,
NumSeg 40 (dump 152). Recovery candidate failed at same site, NumSeg 300.
No code changes until owner functional PASS. Diagnose host/application
state and failure path using passive evidence; no blind retries. Original
source reference 27fcb8c50ed7fb6a8dedc82800ffe382da17f689 remains unchanged.
Historical source-to-binary cryptographic provenance and DMA safety are
not established. See prototype-recovery-status.md.


October rollback confirmed after Windows restart: oem108.inf 0.2026.1030.2,
exact historical SYS SHA-256, PCI OK / CM_PROB_NONE. Functional startup FAILED at CAAcqDescBuilder::Init, Timebase Descriptor,
NumSeg 40 (dump 154); same dialog as September rollback. Owner plans
original x86 system comparison; hardware damage not established. September source
freeze remains in force. No further installation or source changes.


Owner reports original 32-bit Windows still works. Detailed XStream
measurement/control results not yet specified. Investigate host/application
state and existing failure evidence; x64 functional gate remains closed.


Local Codex report found a second same-version September SYS with a
different whole-file SHA-256; executable equivalence and provenance
unknown. Compare archived and exported binaries offline. No further
installation or source changes. XStream logs/dumps were not inspected.
