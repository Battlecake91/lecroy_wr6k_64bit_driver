# Recovery branch status (2026-11-30)

This branch is the owner-approved September source recovery, not the
currently installed test driver. Source baseline: `27fcb8c5`.
PFN descriptor construction removed; WDM mapping/publication, completion,
interrupt mask and IRP/file lifetime prerequisites integrated in source.
The default DMA launch gate is closed. No installation or hardware test
is approved.

- Last host CI: [46330421483](https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46330421483),
  success at `0ea8e0391ad3f97bb1062c2ebb8efd010c7c452b`.
- Pinned-WDK build on `09524e4`: Debug PASS (two linker warnings);
  Release compile PASS, link FAIL (LNK1295). Restored November build
  properties; corrected Debug/Release rebuild pending.
- Physical regression: pending, separately owner-approved only.
- Current limitations and exact source-change/test history:
  [prototype-recovery-status.md](prototype-recovery-status.md).
- Approved scope and acceptance criteria:
  [prototype-recovery-ledger.md](prototype-recovery-ledger.md).
