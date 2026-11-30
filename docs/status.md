# Recovery branch status (2026-11-30)

This branch is the owner-approved September source recovery, not the
currently installed test driver. Source baseline: `27fcb8c5`.
PFN descriptor construction removed; WDM mapping/publication, completion,
interrupt mask and IRP/file lifetime prerequisites integrated in source.
The default DMA launch gate is closed. No installation or hardware test
is approved.

- Last host CI: [46330421483](https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46330421483),
  success at `0ea8e0391ad3f97bb1062c2ebb8efd010c7c452b`.
- Pinned-WDK build on `f6be21b4582f7bbcd06963db831ac1c95729f56e`:
  Debug and Release x64 PASS, no reported errors or warnings.
  Exact hashes recorded in the recovery status. Closed launch gate.
- QUERY/CANCEL parent coupling staged after the clean build; new source
  build pending. No resume qualification.
- Explicit map/flush boundary proposal requires owner review before
  replacing the previously selected GetEx path.
- Physical regression: pending, separately owner-approved only.
- Current limitations and exact source-change/test history:
  [prototype-recovery-status.md](prototype-recovery-status.md).
- Approved scope and acceptance criteria:
  [prototype-recovery-ledger.md](prototype-recovery-ledger.md).
