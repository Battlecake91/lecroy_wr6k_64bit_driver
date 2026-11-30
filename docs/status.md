# Current restoration status (2026-11-30)

**Owner freeze:** restore unchanged September driver oem99.inf,
0.2026.930.23. No driver changes, new builds or CI qualification until
owner explicitly confirms practical operation. Historical reference
27fcb8c50ed7fb6a8dedc82800ffe382da17f689; actual original source tree retained.
Failed candidate oem114.inf 0.2026.1130.2 startup CAAcqDescBuilder::Init /
FAILED to Initialize Memory! NumSeg: 300. Last verified installed binary
is that candidate. Historical package survives in Driver Store; restore
pending. Previous recovery branch frozen. Historical PFN-based DMA is not
production qualified; binary-source cryptographic provenance unverified.
See prototype-recovery-status.md and prototype-development-contract.md.
