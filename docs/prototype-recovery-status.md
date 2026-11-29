# Prototype recovery implementation status

Owner approved the bounded integration plan on 2026-11-30.
Source base: `27fcb8c50ed7fb6a8dedc82800ffe382da17f689` (September 30).
Experimental comparison source: `5fe3c025044cf42d5b8a042510d45dc5a430b2bd`.
This branch is an offline development branch; no build from it may be
installed until the coherent safety repairs and offline review are complete
and the owner authorizes a specific physical regression. The historical
PFN implementation is not a permitted runtime fallback.

The owner approved the scope in section 6 of the recovery ledger, not a
new architecture, broader live admission, a merge, or a live test.
Exact September installed binary identity, MTT variant bounds and
DMA data visibility remain open. The experimental branch remains evidence.

Current step: first lifetime prerequisite patch staged (source only).

## Patch 1: IRP rundown and deferred-work teardown

September forwards asynchronous IRPs without remove-lock ownership,
tears down BARs with IOCTLs potentially active, and disconnects IRQs
without draining queued DPCs or cancelling the timer. CREATE reads
the IRP after completion. START admits active IOCTLs even if IRQ
connection fails.

Changes: Driver.c AddDevice/Create/Close/PassThrough and IOCTL admission;
Device.c PnP/Power; Ioctl.c dispatch entry/exit only; Acquisition.c
deferred-work quiescence; LecS65Drv.h and project list. PnpIrpLifetime.c
is reused from Batch 37 with optional diagnostics disabled.
No changes to normal MAM/MTT, SPI/JTAG, command/response bodies or
IRQ source handling.

Remove locks cover forwarded IRPs through completion; admission closes
and drains before teardown, REMOVE awaits lower completion and rundown.
DPCs and timer are drained/cancelled. START fails on IRQ connection
failure. Power dispatch only receives lifetime protection.

Static checks: exact replacement anchors and preservation of original
IOCTL and Acquisition bodies. No Windows build or runtime validation.
Rollback: previous source commit, not an installation of historical PFN
code.

NOT READY FOR HARDWARE: DMA mapping, timeout quarantine, CurrentTransfer
locking, last-handle/process lifetime, shared INTEN, surprise-removal
MMIO exclusion, power transition coordination and full lock-order proof
remain open. Draining IOCTLs is not proof of bus-idle or safe surprise
removal. No installation or live operation of this intermediate branch.
Next: complete lifetime dependencies and safe mapping.
