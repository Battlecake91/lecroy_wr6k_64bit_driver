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


Second Codex report corrects earlier package identity: archived package
is oem100.inf 0.2026.930.54, not another 0.2026.930.23 binary. PE comparison
and XStream log/dump analysis remain pending. No source changes.

Local evidence now confirms both package identities and all three hashes;
PE section differences and historical source-to-binary proof unresolved.
XStream system log contains descriptor and Data Transfer Failed entries;
causal ordering/status unresolved, dumps not decoded. Offline diagnosis only.

PE comparison confirms oem99/oem100 executable section differences. MAUI
log contains October 1 timestamp before first retained NumSeg40 failure
(dump129); exact failure date/active package require correlation. Multiple
transfer mismatch reports precede descriptor errors. Current 8 GiB installed
RAM, no explicit current BCD memory cap; cause unknown. Freeze unchanged.

SetupAPI/dump chronology correction: oem100 selected Sep30 00:54, next
recorded selection oem17 Oct18. Dump129 actually Oct30 under oem107,
not Oct1. Sep30 dumps124-128 not decoded. No retained Oct1-29 dumps is
not a functional PASS. oem100 is a distinct, not-yet-restored historical
candidate. No further installation without owner decision.

Owner identified a material historical environment change: confirmed working
x64 configurations used 2 GiB installed RAM, subsequently upgraded to 8 GiB.
Historical PFN descriptor construction rejects addresses above 4 GiB; this
is a strong candidate explanation, not a proven exact 2 GiB threshold or
confirmed failing status. Restore known-good hardware/package conditions
before any development; await owner functional result. Freeze unchanged.
