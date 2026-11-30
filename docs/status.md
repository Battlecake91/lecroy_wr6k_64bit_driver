# Recovery branch status (2026-11-30)

This branch is the owner-approved September source recovery, not the
currently installed test driver. Source baseline: `27fcb8c5`.
PFN descriptor construction removed; WDM mapping/publication, completion,
interrupt mask and IRP/file lifetime prerequisites integrated in source.
The default DMA launch gate is closed. The separate signed bounded
candidate 0.2026.1130.2 is owner-approved for one installation and limited
physical acceptance; no result yet.

- Last host CI: [46333688081](https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46333688081),
  success at `66ef99a3c2c88d35801d641bec88b2e8418dfa0e`.
- Pinned-WDK build on `f6be21b4582f7bbcd06963db831ac1c95729f56e`:
  Debug and Release x64 PASS, no reported errors or warnings.
  Exact hashes recorded in the recovery status. Closed launch gate.
- QUERY/CANCEL parent coupling staged after the clean build; new source
  build pending. No resume qualification.
- Owner priority: restore real oscilloscope operation before optional
  implementation changes. Freeze the integrated functional paths; defer
  the proposed explicit map/flush replacement pending demonstrated need
  or necessary safety qualification. Launch gate remains closed.
- First bounded candidate preparation approved; shared existing 100000
  MAM/MTT ceiling, separate opt-in Debug build, standard GO gate closed.
  Candidate build PASS on `66ef99a3c2c88d35801d641bec88b2e8418dfa0e` without reported warnings/errors.
  Exact unsigned SYS hash recorded in recovery status. Requested read-only
  preflight passed; rollback export and SYS identity verified. Unsigned
  candidate INF/SYS staged and hashed. Existing rollback signatures valid;
  matching signer and all required WDK tools identified. Package-only
  signing completed: version 0.2026.1130.1, INF/CAT/SYS validated,
  exact signed hashes recorded. Final DDI review found an unresolved
  data-visibility contract; owner decision on narrow correction required.
  No installation.
- Physical regression: pending, separately owner-approved only.
- Current limitations and exact source-change/test history:
  [prototype-recovery-status.md](prototype-recovery-status.md).
- Approved scope and acceptance criteria:
  [prototype-recovery-ledger.md](prototype-recovery-ledger.md).

**Immediate regression:** Owner reports XStream no longer recognizes the
scope. Snapshot confirms old Batch 37 (oem113.inf), PnP OK, service
Running, expected on-disk SYS hash. Recovery candidate remains uninstalled.
Cause inside XStream/driver interaction unverified; freeze optional work.

Owner reports recurrence of unwanted relay switching after Windows restart.
Avoid further acquisition on the rejected Batch 37 baseline; recovery
candidate remains untested. No new code or package changes.

Recommended next source change: narrow explicit DMA mapping/flush ownership
correction only, pending scope approval; no FPGA/control changes. Existing
signed candidate retained, no further package checks.

Owner approved narrow mapping/flush correction. Implementation staged in
existing owner, no acquisition/control changes; host CI 46425705540 PASS
at dcba1320 (167/167 mapping-owner checks); bounded Debug WDK build PASS
at 54d6433e. New package signing PASS (0.2026.1130.2); final hashes recorded.
Physical acceptance blocked: identity verification still shows Batch 37.
Recovery package now staged as oem114.inf (0.2026.1130.2), import exit 0.
BCD testsigning Yes and Verifier inactive confirmed. Recovery binding verified: oem114.inf selected/installed, SetupAPI
successful device restart at 16:54:24; later 259 was already up to date.
Post-restart identity PASS: oem114.inf 0.2026.1130.2, PCI OK, service
Running, exact signed SYS hash. Bounded XStream acceptance FAILED: CAAcqDescBuilder::Init, Timebase
Descriptor, FAILED to Initialize Memory! NumSeg: 300. Stop live tests;
root cause analysis against September reference required.
