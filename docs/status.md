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


Owner requested alternative rollback to unchanged oem108.inf
(0.2026.1030.2). Exact archived package hashes known; restoration pending.
Historical one-admission limitation remains. No source changes and no
functional acceptance claimed.

October export and historical package hashes PASS; Windows update API
returned success but immediate CIM identity remained oem99.inf. Script
stopped before restart; postboot verification pending. No functional PASS.
