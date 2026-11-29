# Current project status

## Development direction correction (2026-11-29)

The owner reports relay switching on every acquisition with Batch 37,
in addition to the earlier channel-control and suspect-waveform
regressions. Stop further live Batch 37 tests. The cause of relay
switching is not established; successful DMA return values are not
functional acceptance.

The development objective is to improve the functional September
prototype, not replace its working oscilloscope behavior. The historical
commit `769e9cb19768be19097de27deb2794d5eba4ebf9` is accessible and its
README explicitly records correct-looking amplitude/frequency, timebase,
vertical scale, coupling, bandwidth, trigger changes and two-channel
10-GS/s operation in the normal-operation regression. A later historical
revision `0f7a122` documents AP015 recognition, hotplug and jaw state,
but also distinguishes the subsequent error-status patch from the last
fully tested XStream baseline. Identify the exact last known-good
driver tree and its original test evidence before choosing the base.
The current branch is 947 commits ahead of the September reference
according to the repository comparison; core acquisition and IOCTL
sources have changed and numerous DMA/lifetime modules were added.

Preserve this branch and all private evidence. Further development must
start with an offline baseline-versus-current source and behavior
comparison, explicitly separating necessary memory/DMA ownership fixes
from changes to already working protocol, interrupt and acquisition
behavior. Carry only reviewed necessary changes into a separate
baseline-derived development branch. Do not restore unsafe CPU-PFN DMA,
weaken quarantine, modify licensing, or install/run the historical
binary without separate review and authorization. A working historical
prototype is a functional reference, not a safety certification.
Acceptance is measured by preservation of normal channel settings,
trigger, waveform fidelity, acquisition rate, relay behavior, and
AP015/ProBus operation, not by dry-test counts alone. No additional live
attempt or DMA-budget increase is authorized.


## XStream acquisition restoration


- On 2026-11-29 the owner reported an XStream fatal initialization dialog:
  `CAAcqDescBuilder::Init`, `FAILED to Initialize Memory! NumSeg: 40`,
  description `Timebase Descriptor`. The owner subsequently supplied an
  offline x86 CDB analysis of the 863,749-byte minidump written at 14:42:24.
  Process uptime was 80 seconds. The exception was `0x80004005` raised via
  KERNELBASE, with eventlogsvr frames and COM/RPC dispatch on the recorded
  exception stack. Unwind information and vendor symbols were unavailable.
  The dump does not identify the original failed acquisition operation.
  Hardware-access and acquisition-manager worker threads were present.
  A second passive snapshot found no XStream process, approximately 3.62 GiB
  free physical memory and 10.90 GiB free system virtual memory; this is
  not a measurement of the failed process's address space at failure.
  The relevant system, HWError and HWInfo .mauiLog files were identified
  but not decoded by the initial .log/.txt search. Another dump exists
  from 13:52:22; its cause is unknown. The current run's IOCTL sequence
  is still unverified.
  The owner supplied a passive Windows snapshot: full boot at 13:49:12
  local time (BootType 0), latest wake at 13:37:06 before that boot,
  unchanged `oem109.inf` / version / SYS hash, running service and PCI
  device OK, automatic standby timeout zero, Verifier flags zero and
  test-signing enabled. The screenshot is timestamped 14:42:24.
  The snapshot found no XStream process at its sampling time; its exact
  relationship to the failed launch is unknown. Live PCI decode, BAR
  contents, MAM admission and DMA completion remain unverified.
- The identical fatal summary was previously traced to a rejected MAM
  request in trace 230317 and to a rejected MTT request after successful
  MAM in trace 235712. The error disappeared in trace 000706 when the
  then-current MTT path was enabled. See [historical runtime evidence](runtime-trace.md#trace-230317-caacqdescbuilder-reaches-the-gated-cfdc2138-path).
  Source review confirms that `LecExecuteLegacyMttTransferLocked` returns
  `STATUS_NOT_SUPPORTED` with unsafe PFN DMA disabled; the family-1
  opcode 0x50/0x51 dispatcher encodes that result in the eight-byte local
  response (protocol status 8). Inspect protocol response status, not
  merely the outer IOCTL completion, when qualifying the next startup.
  The owner subsequently extracted MAUI log strings including
  `S65 TimeRecord Iterator: Data Transfer Failed!`, arm/stop failures
  and two 21,504-byte transfer failures. The extraction lacks per-record
  timestamps and status codes; it does not identify MAM admission versus
  MTT rejection for the latest run.
- A source-only opt-in WDM-v3 MTT implementation now routes the historical
  1,024-byte / 0x80 helper shape through the existing Windows logical SG
  mapping, transaction stage, interrupt completion and quarantine paths.
  It shares the existing cumulative MAM GO budget, requires a positive
  bound, rejects other MTT shapes, and is default-off. The build-only
  switch is `-WdmV3MttDma`; initial compilation used the standalone
  build script. The owner compiled Release x64 on commit `f9da0187` with MAM,
  MTT, PnP diagnostics and a shared limit of one: zero warnings and zero
  errors. Source contracts initially passed 78/79; the failed global
  call-count check had not included the additional MTT ownership path.
  Its expected counts were corrected while keeping the path-specific
  MTT contracts. The owner verified commit `8c01829a`: source contracts
  79/79, opcode-0x03 tests 25/25 and Release x64 with both DMA modes and
  limit one built with zero errors and warnings. The package workflow now
  supports an explicit MTT switch, checks the binary marker in both
  configurations and staged SYS, and records consistent MTT mode in the
  manifest. Package workflow compatibility passed 37/37 on PowerShell 5.1
  at commit `5fe3c025`. The unsigned package build stopped before rebuilding
  because two untracked local files made the worktree dirty. No package was
  created by that attempt. Preserve the files outside the worktree and retry.
  The owner preserved the untracked files outside the repository and
  completed offline package creation on workflow commit `0ab4bceb`.
  The reviewed driver commit was `5fe3c025`, driver tree
  `2182f535db24c5cee4677b54f034864d26c8dd9b`, include tree
  `eb1420b7c97a5e9d827aee59dadd8b0d6dbf3add`. Both x64 builds had
  zero warnings and errors; the dry suite passed, including 79/79
  source contracts, 25/25 opcode-03 cases, and 42/42 synthetic trace
  tests. DMA stress passed 5,000 plus 50,000 iterations; INTEN stress
  completed 1,000 plus 10,000 iterations. The trace-hook test compiler
  emitted C4152 warnings (not driver warnings). Both SYS/PDB pairs
  matched; INF validation and catalog signability succeeded.
  `Batch34-UnsignedCandidate-01`, version `0.2026.1129.1`, is
  `UnsignedValidationOnly`, manifest SHA-256
  `8202A8BEF7A34FF078E056D2700416D20569C2BDD312E3210C14639D39A7FE0A`.
  The candidate has both DMA modes enabled and a shared limit of two,
  for offline preparation only; any later live use requires separate
  authorization.
- The owner authorized offline signing of Batch34-UnsignedCandidate-01.
  Batch34-SignedCandidate-01 passed INF validation, SYS/CAT Authenticode,
  catalog membership and SYS/PDB identity checks. The Microsoft kernel
  signing policy rejected the local test certificate as expected.
  Signed manifest SHA-256:
  `F5B2262107288ABE35577E2EDD73CBA7341521E5A2CC3E7E24B7AA8C462D05D9`.
  Signed SYS SHA-256:
  `B28F73B1C4BA18491559A2EB00AB925AC15AD1DAB2C990F595DDFF5280F77262`.
  INF: `788AD0ADEE1D9A57BCE16668175843A8675A8D547623531311C28FCB7D51E5C8`;
  CAT: `AF71D790C07400354F9EB188C240536B607A45A904869F4479775D25E811AC8E`;
  PDB: `212FE9C1F124F8A9A85B35AC4261B60F6818081DA5515587B5C3F579CEF5E6FE`.
  The signer reported 855 functional tests and 66,000 stress iterations
  in the existing manifest contract. No rebuild or installation occurred.
  The owner subsequently confirmed physical isolation of the productive
  x86 disk and authorized one installation of version 0.2026.1129.1 and
  one GUI startup with at most two shared MAM/MTT admissions. The launcher
  retains its ordinary one-admission requirement and adds an explicit
  GUI-only exception pinned to the signed Batch 34 manifest and SYS above.
  Source contracts passed 80/80 on launcher commit `2f707abe`. The
  single authorized installation finished successfully at
  2026-11-29T16:44:13.7746459Z: one capture, one PnPUtil installation,
  zero restart, no-launch or XStream invocations. Windows published
  `oem110.inf`, bound version `0.2026.1129.1` to the stable PCI
  instance, reported device OK/problem 0 and running service; the
  System32 driver file SHA-256 matched the signed candidate above.
  Evidence remains in private `Batch34-InstallWithCapture-01`.
  The subsequent read-only preflight passed: boot 13:49:12 local,
  last recorded wake 13:37:06 (before boot), BDF 5:1.0, PCI Command
  0x0006, status 0x0208, INTx enabled, IRQ line/allocation 19, pin 1.
  Live BAR0/1/2 (0xF7CBFE00, 0xF7CC0000, 0xF7CBFC00) match the
  Windows resource starts. FVER=2, ACQFVER=3 and ONEWIRE=2 (BUSY
  clear, DATA set) were returned as four-byte replies. The current
  PCI decode and bounded register health checks passed. The FDO
  admission count and actual Batch 34 DMA completion were then unmeasured.
  Private evidence: `Batch34-HardwarePreflight-01`.
- Batch 34 captured GUI attempt B34-XSTREAM-GUI-01 began at
  2026-11-29T17:05:42.2194035Z; passive preflight and kernel capture
  readiness passed. The owner reported failure when triggering started
  (whether automatic or operator initiated is not yet established).
  Screenshot at 18:06:13 local shows `CAAcqDescBuilder::Init`,
  `FAILED to Initialize Memory! NumSeg: 40`, now described as
  `Segment Descriptor` rather than the earlier `Timebase Descriptor`.
  XStream wrote LecMiniDump145.dmp (924,430 bytes). The owner supplied
  matching native and kernel summaries from the private capture.
  At 17:06:12.815 UTC admission 1 completed a 3,072-byte MAM transfer
  (token 1, one segment, two descriptors), native seq 4017 SUCCESS with
  four returned bytes. At 17:06:12.816 UTC admission 2 completed a
  1,024-byte MTT transfer (token 2, one segment, three descriptors);
  native seq 4019 family 1 opcode 0x51 returned 14 bytes, protocol 0.
  Both transactions reported completed=1, released=1, quarantined=0,
  status 0. Six subsequent MAM attempts (seq 4022, 4023, 4026, 4027,
  4065, 4066) were denied by the shared limit, returning
  STATUS_DEVICE_BUSY (0x80000011) with zero returned bytes. Four
  requested 21,504 bytes and two requested 3,072 bytes. Each reported
  completed=0, released=1, quarantined=0. The explicit limit-denial
  trace and status establish the rejection despite launchDenied=0
  in the transaction summary. This is strong evidence for the
  immediate Segment Descriptor initialization blocker, not proof that
  later stages are functional. No opcode-03 calls appear in the supplied
  native summary, so the short transport fix remains live-unverified.
  The native capture has 4,991 records, no footer, UNKNOWN_TERMINATION,
  SHA-256 1C30C9B398286876C1F290DD6E9405F8DA0A4CF61701849ED72269209D8B3497.
  PID 12308 exited with code 0 at 17:06:51.669 UTC without a launcher
  termination request; the parent flushed the trace. The final outer
  launcher/collector result was not supplied. No retry or waveform is
  reported. The single startup authorization is consumed.
  Next qualification should exercise the larger MAM transfers and
  repeated MAM/MTT retirement under a separately reviewed finite budget.
  Batch35-UnsignedCandidate-01 was successfully built offline at
  workflow commit `baebffdb`, with the same reviewed driver/include
  trees as Batch 34, both WDM modes enabled and shared limit 16.
  Version: `0.2026.1129.2`; manifest SHA-256:
  `EB4202AE141E14BF31CFD92A1CD91FC7A0CA817BF381101C705B0A2548D6334D`.
  Debug and Release x64 built with zero warnings/errors; the full
  dry regression passed (80/80 source contracts, 25/25 opcode-03,
  42/42 trace tests, 55,000 DMA stress iterations and 11,000 INTEN
  iterations). Existing trace-hook C4152 warnings remain. SYS/PDB
  identity, INF validation and catalog signability passed. Package
  state was UnsignedValidationOnly. The owner subsequently authorized
  signing and successfully promoted Batch35-SignedCandidate-01 without
  rebuilding. The signer reported 856 functional tests and 66,000
  stress iterations. INF validation, SYS/CAT Authenticode, catalog
  membership and SYS/PDB identity passed. Microsoft kernel policy
  rejected the local test certificate as expected. Signatures are not
  timestamped. Signed manifest SHA-256:
  `072149E07D35065406AEFB50C3FBF1268AAB7E3C935206CE4D2A56ED123227DC`.
  Signed artifact SHA-256:
  INF `19FEA2848C124140CFF4F0B98E881DCE7F33952A6E347D376BB9CFDA7AD54919`;
  CAT `8FADB725F53511B12C13545B6023244E27158D1254993BFE62A8679EB2D6B54B`;
  SYS `A2D69BB5A61CB4A7CF5462A0E380AECDE90F689815708BA14E6701AC43F8CF10`;
  PDB `8122F6D940CC5455EB716D995A6C7A9D8BA7372CEFC7910C1E41BB7378B58C95`.
  Release PDB RSDS GUID 57A97B24-EFA8-4155-970F-729A3DD576FB, age 1.
  The owner confirmed the productive x86 disk remains physically
  disconnected and authorized one installation of the exact signed
  Batch 35 candidate and one captured GUI startup with at most 16
  shared MAM/MTT admissions. The consumed Batch 34 GUI exception has
  been replaced by the exact signed Batch 35 manifest/SYS pins and
  authorization ID B35-XSTREAM-GUI-01. The ordinary one-admission
  requirement remains unchanged. Local source contracts passed 80/80
  at launcher commit `8ac48093`. The authorized installation completed
  at 2026-11-29T17:33:41.3564440Z with one capture, one installation,
  zero PnP restart, no-launch and XStream invocations. Windows bound
  `oem111.inf`, version `0.2026.1129.2`, to the stable PCI instance;
  device OK/problem 0, service running and System32 SYS hash matched
  the signed candidate. Evidence: private `Batch35-InstallWithCapture-01`.
  The repeated console transcript represents the same single installation.
  Batch 35 read-only hardware preflight passed on the same boot
  (13:49:12 local; last recorded wake 13:37:06). BDF 5:1.0, PCI
  Command 0x0006, status 0x0208, BAR0/1/2 0xF7CBFE00/0xF7CC0000/
  0xF7CBFC00 match allocated resources; IRQ 19, pin 1, INTx enabled.
  Four-byte register replies: FVER=2, ACQFVER=3, ONEWIRE=2 (BUSY
  clear). Private evidence: Batch35-HardwarePreflight-01.
- Batch 35's one authorized GUI attempt began at
  2026-11-29T17:56:52.4792029Z. Passive preflight and capture readiness
  passed. At 18:00:43.777–18:00:43.830 UTC all 16 shared admissions
  completed with status 0, completed=1, released=1, quarantined=0:
  two 3,072-byte MAM, twelve 21,504-byte MAM and two 1,024-byte MTT.
  The MTT protocol response was 0 on both opcode-0x51 calls.
  The larger MAM requests used five to seven SG segments and seven
  to eight descriptors, including repeated registrations/tokens and
  different device-logical mappings. Tokens 1, 2, 4, 5, 6, 8, 9 and 10
  each completed twice. Two further 3,072-byte MAM requests were
  denied at limit 16 (STATUS_DEVICE_BUSY, completed=0, released=1,
  quarantined=0), despite the known misleading launchDenied=0 field.
  At 19:00:44 local XStream displayed the same Segment Descriptor
  CAAcqDescBuilder::Init / FAILED to Initialize Memory! NumSeg: 40
  error and wrote LecMiniDump146.dmp. The explicit finite-budget
  denial is again the observed blocker; waveform data correctness
  and full initialization are not proven. Native capture classification
  was UNKNOWN_TERMINATION, GUI runner exit 1, outer collector PASS.
  No complete native trace summary has yet been provided.
  The owner reported a prolonged wait after XStream exit. The outer
  launcher waits for Complete-CaptureJob even after GUI runner
  failure, with a configured 420-second capture duration; that
  explains a plausible remaining fixed capture interval, not a
  demonstrated kernel hang. Inspect existing result timestamps
  before attributing the delay. One GUI authorization consumed.
  No further live attempts, reboot or deliberate Single authorized.
  Batch36-UnsignedCandidate-01 was built successfully offline at
  workflow commit `f84e9ef8`, with unchanged reviewed driver/include
  trees, both WDM DMA modes enabled, FirstMamExperimentOnly=false,
  shared limit 2048 and DriverVer `0.2026.1129.3`.
  Debug and Release x64 built with zero driver warnings/errors.
  Dry regression passed: source contracts 80/80, opcode-03 25/25,
  native trace 42/42, DMA stress 55,000 and INTEN stress 11,000.
  Existing trace-hook C4152 warnings remain. SYS/PDB identity,
  INF validation and catalog generation passed.
  UnsignedValidationOnly manifest SHA-256:
  `CD09155A555B2D566E264E5F4B5DFA128602BBB03487E3BC6E952ED8A72374EE`.
  The finite budget was chosen from the historical prototype's
  1,261 MAM and 114 MTT requests, not from proven current startup
  requirements. The owner subsequently authorized offline signing;
  Batch36-SignedCandidate-01 passed frozen source validation, INF
  validation, SYS/CAT Authenticode, catalog membership and SYS/PDB
  identity. The signer reported 856 functional tests and 66,000
  stress iterations. Microsoft kernel policy rejected the local
  test certificate as expected; signatures are not timestamped.
  Signed manifest SHA-256:
  `8CBFF6FA76D0972BC96DE88843BE39A3646CF48F87D13BAC79BFEFD84D911E9F`.
  Signed artifact SHA-256:
  INF `68B2C5A0329FAA23A041F083E8D748E1A2B351DF3C2E916F4DEF106E2D851472`;
  CAT `49AC1F89CA687DC0625D83475BBF1DCAD89AC93C529A4639E3077A07BA3A729A`;
  SYS `D60892A56826EF7B3AD5D0EC87A32AD26E8B950A6DDC25288112C17BE61B5717`;
  PDB `A09CA1D58A8B1F795D84E380637C993D29D2B22C1E70231725EE141491B28494`.
  Release PDB RSDS GUID E3E33ABD-E6A2-4085-9A1F-B0C0CE3F8E71, age 1.
  The owner confirmed physical isolation of the productive x86 disk
  and authorized one installation of the signed Batch 36 package and
  one captured GUI startup with a shared limit of 2048 admissions.
  The consumed Batch 35 GUI exception was replaced by the exact
  signed Batch 36 manifest/SYS pins and B36-XSTREAM-GUI-01 authorization.
  The ordinary one-admission requirement remains unchanged.
  Local source contracts passed 80/80 at launcher commit `5262e9b5`.
  The authorized installation completed at 2026-11-29T18:44:28.3273374Z
  with one capture, one installation, zero PnP restart, no-launch
  and XStream invocations. Windows bound `oem112.inf`, version
  `0.2026.1129.3`, to the stable PCI instance; device OK/problem 0,
  service running and System32 SYS SHA-256 matched the signed candidate.
  Private evidence: Batch36-InstallWithCapture-01.
  Batch 36 read-only hardware preflight passed on the same boot
  (13:49:12 local; last recorded wake 13:37:06). BDF 5:1.0,
  PCI Command 0x0006, status 0x0208, BAR0/1/2
  0xF7CBFE00/0xF7CC0000/0xF7CBFC00 match allocated memory resources.
  IRQ line/allocation 19, pin 1, INTx enabled. Four-byte replies:
  FVER=2, ACQFVER=3, ONEWIRE=2 (BUSY clear).
  Private evidence: Batch36-HardwarePreflight-01.
- Batch 36's authorized captured GUI startup began at
  2026-11-29T18:54:23.8402861Z. Passive preflight and capture readiness
  passed. The owner reports one Single acquisition with suspect data,
  followed by a fatal error upon switching to Auto trigger. The
  screenshot shows the C1 trace, 2 V/div, 50 ns/div, 2.50 kS,
  5.0 GS/s, with a pulse train followed by a noise-like region.
  Signal integrity and sample validity are not established; the
  input stimulus is not documented. At 19:56:16 local the fatal
  CAAcqDescBuilder::Init / FAILED to Initialize Memory! NumSeg: 40
  dialog specified Timebase Descriptor, not the earlier Segment
  Descriptor, and reported LecMiniDump147.dmp. Native capture
  classification UNKNOWN_TERMINATION was confirmed. Target PID 11996
  exited at 18:56:32.871 UTC with exit code 0 before the deadline,
  without launcher termination. Parent flush succeeded, footer absent,
  valid prefix 16,894 records, trace SHA-256
  `9BB6BAC357979F6C9BF0567FD0F9D38AC55FF4E31019E167FC7F5ED92BC3B18B`.
  The GUI runner completed FAIL at 18:56:38.3903761 UTC.
  Kernel summary: 2,055 WDM-v3 transactions, 2,048 successful
  (1,791 MAM, 257 MTT), all successful entries completed=1,
  released=1, quarantined=0, status=0. Seven further transactions
  were denied by the exhausted shared admission budget, all
  completed=0, released=1, quarantined=0, STATUS_DEVICE_BUSY.
  Admission 2048 and the first denied MTT (1,024 bytes) occurred
  at 18:56:15.749 UTC, immediately before the fatal dialog.
  Six further MAM denials (four 21,504-byte, two 3,072-byte)
  occurred at 18:56:30.472–18:56:30.510 UTC.
  No quarantine or DMA timeout is evident in the supplied summary.
  The corrected kernel histogram confirms 1,524 MAM transfers of
  21,504 bytes, 267 MAM transfers of 3,072 bytes and 257 MTT transfers
  of 1,024 bytes. Native summary independently reports 1,791 successful
  CFDC2138 calls, six STATUS_DEVICE_BUSY CFDC2138 calls, and 258
  family-1 opcode-0x51 calls with NTSTATUS success; protocol results
  must be distinguished from transport NTSTATUS. No transfer size
  should be inferred from firstBytes. The reported native summary
  contains no waveform observer or sample-content validation. The reported waveform anomaly remains
  unresolved and must not be attributed to the budget alone.
  The process inventory showed no XStream, trace launcher or DebugView
  process remaining; outer result.json was not present in the supplied
  output. The fixed capture interval is a plausible explanation for
  the prolonged PowerShell wait, but the final collector metadata is
  still required. The follow-up summary explicitly reported
  capture-worker.result.json missing; subsequent inventory established
  that result.json, launcher.exception.txt and all capture-child logs
  were zero bytes. The live stdout was 10,910,418 bytes and raw
  kernel log 10,785,294 bytes; DebugView stderr reported the 420-second
  limit and "Capture stopped" at 20:01:25 local, exactly 420 seconds
  after start. capture-process.txt contained only the initial PID,
  executable and start timestamp. No recorded OS exit or native
  supervision completion is available. The failure precedes completed
  native-process metadata/log publication; exact blocking location
  is unproven, not a demonstrated kernel hang.
  Native runner change `9167e350` uses one persistent live writer
  per stream instead of opening a file for every output line, adds
  timestamped wait/job-close/drain/snapshot/dispose stage markers,
  records live write failures and avoids unconditional snapshot-lock
  waits following drain timeout. Existing process-tree, timeout and
  worker-sidecar checks remain. The hardware-free high-volume test
  `tests/dry/test-capture-high-volume.ps1` uses the actual worker
  functions and verifies 150,000 synthetic lines, stderr, final logs
  and stage metadata. The owner executed the high-volume test
  successfully under Windows PowerShell 5.1 at commit `72fa6176`.
  Exact output validation passed for 150,000 lines / 15,750,000 bytes
  and stderr. Native process wait took approximately 1.29 seconds;
  worker completion followed the wait return by approximately 220 ms.
  Exit code 0, no timeout or drain timeout, job assigned, process
  tree closed; all six required finalization stage markers present.
  Worker COMPLETED at 2026-11-29T19:18:16.7104636Z.
  Existing launcher mock regression and real DebugView qualification
  remain pending; this synthetic PASS does not prove the original
  live finalization failure is fixed.
  The native runner hash changes; do not reuse old runner pins
  for subsequent hardware preflight or live experiments.
- Batch37-UnsignedCandidate-01 built successfully offline at workflow
  commit `01b365978d79b97fc6d91b03154b1c98abc640fe`. The reviewed
  driver/include trees are unchanged; both WDM DMA modes enabled,
  FirstMamExperimentOnly=false, shared finite admission limit 100000,
  DriverVer `11/29/2026,0.2026.1129.4`. Debug/Release x64 built
  with zero driver warnings/errors. Dry regression passed: 80/80
  source contracts, 25/25 opcode-03, 42/42 native trace, 55,000 DMA
  and 11,000 INTEN stress iterations. Existing tracer C4152 warnings
  remain. SYS/PDB identity, INF validation and catalog generation
  passed. Release PDB RSDS GUID CBB394A7-D73B-4055-A457-6222C9CA3800,
  age 1. UnsignedValidationOnly manifest SHA-256:
  `19319A62A15E284A98CCE54346B02522882C142F75AAB7CC92393EDB550A3ABE`.
  The larger finite budget is intended for controlled qualification,
  not a production safety claim. Offline signing subsequently passed:
  frozen source validation, INF, SYS/CAT Authenticode, catalog
  membership and matching SYS/PDB. The signer confirmed 856 functional
  tests and 66,000 stress iterations. Expected Microsoft kernel-policy
  rejection of the local test certificate; signatures not timestamped.
  Signed manifest SHA-256:
  `A2F094A246D014231DEF896E7BB6F67FA3314E928AD0EEEB35C3189A593E4D89`.
  Signed artifacts SHA-256:
  INF `D3BF7CF1487A53DF5F2673A98B86ED35A67E4D569BA204BB71810990D4AC7574`;
  CAT `36033BCC6100BBA216FE3F66FE23601E98C637DBFB3B442DB7B26DC0CFA40B9F`;
  SYS `E674683582D202D2362AC28F5B79400A95FEE449EA98FCD4EC07958B6A0ADB76`;
  PDB `2ACCF94263C73E16E065D409C73D22BDC4553FE2BD5FF0FB3B67947259C383D8`.
  Private package: Batch37-SignedCandidate-01.
  The owner responded "los" to the explicitly enumerated Batch 37
  scope; interpreted as approval for one installation and one
  captured GUI session including Single and Auto trigger testing.
  Productive x86 disk must remain physically disconnected; reconfirm
  this condition at execution. No retry, reboot or unrelated live
  action is authorized. The consumed Batch 36 exception was replaced
  by the exact Batch 37 signed manifest and SYS pins, finite shared
  100000-admission limit and B37-XSTREAM-GUI-01. The ordinary
  one-admission rule remains unchanged. Source contracts passed 80/80
  at launcher commit `6246df8b`. One installation and one capture
  completed PASS at 2026-11-29T20:13:20.6824898Z, with no PnP restart,
  no-launch or XStream invocations. Windows bound `oem113.inf`,
  version `0.2026.1129.4`, to the stable PCI instance; status OK,
  problem 0, service Running, installed SYS SHA-256 matching the
  signed candidate. Revised native runner completed the real
  180-second DebugView installation capture successfully. This
  establishes installation-capture finalization, not yet high-volume
  live XStream capture finalization. Evidence Batch37-InstallWithCapture-01.
  Batch 37 read-only hardware preflight passed on the same boot
  (13:49:12 local; last recorded wake 13:37:06). BDF 5:1.0,
  PCI Command 0x0006, status 0x0208, BAR0/1/2
  0xF7CBFE00/0xF7CC0000/0xF7CBFC00 match allocated resources.
  IRQ line/allocation 19, pin 1, INTx enabled. Four-byte replies:
  FVER=2, ACQFVER=3, ONEWIRE=2 (BUSY clear).
  Evidence: Batch37-HardwarePreflight-01.
  The owner started the authorized Batch 37 GUI session. Screenshot
  at 21:20:41 local shows C1 AC1M, 10 V/div, zero offset,
  5 us/div, 500 samples, 10 MS/s and Stop trigger mode, with
  large positive/negative excursions. Owner reports channel settings
  cannot be changed. No input stimulus, reproducible setting change,
  GUI responsiveness measurement or completed capture summary has
  yet been supplied. The waveform display alone does not establish
  valid acquisition or full initialization. Determine whether the
  failure is UI dispatch, a blocked request, protocol-level rejection,
  budget exhaustion or another cause from existing trace metadata.
  Treat the one GUI authorization as consumed; no retry authorized.
  Batch 37 kernel summary subsequently reported 22,627 successful
  WDM-v3 DMA transactions, all completed=1, released=1,
  quarantined=0, status=0. MAM: 16,740 x 21,504 bytes,
  2,824 x 3,072 bytes, 120 x 167,936 bytes, 64 x 1,024 bytes,
  39 x 33,792 bytes; MTT: 2,840 x 1,024 bytes.
  Native counts agree (19,787 CFDC2138 and 2,840 family-1
  opcode-0x51 calls with NTSTATUS success). No recorded DMA
  failure or budget denial; last admission 22627/100000 at
  20:20:38.373 UTC. Transport success is not firmware response
  success or sample-content validation. Channel control failure
  therefore cannot be attributed to exhaustion of this budget.
  XStream target exited at 20:22:11.193 UTC, exit code 0, not
  launcher-terminated, footer absent, parent flush succeeded.
  Runner FAIL at 20:22:41.5290781 UTC because the offline
  classifier exceeded its 30-second deadline; classification null.
  DebugView native wait returned at 20:27:30.6143260 UTC after
  660 seconds. Job-close, both stream drains, snapshot and disposal
  completed by 20:27:30.7242581 UTC; no worker result supplied,
  outer result.json empty and final PowerShell metadata absent in
  supplied snapshot. Completion may have still been pending at
  that observation; obtain final file inventory before diagnosing
  a further hang. Real high-volume finalization and full launcher
  mock qualification remain open.
  Final inventory confirms incomplete outer/worker finalization:
  result.json and capture-child logs zero bytes, worker sidecar absent,
  live stdout 99,826,017 bytes, raw kernel log 98,704,860 bytes.
  Native stages reached DisposeCompleted but subsequent PowerShell
  process metadata is absent. The failure is now localized between
  native return/disposal and PowerShell result publication; exact
  cause is unproven. Large in-memory stdout materialization is a
  candidate, not an established root cause.
  First packed A5FB response status summary: family 1 opcode 0x42,
  94-byte requests: 192 status 4, six status 0; other summarized
  first command statuses zero. This is not sufficient to establish
  a JTAG bug: legacy FUN_00015C7E intentionally rejects mode 2
  without hardware access with status 4 and a defined pending
  response header (see docs/ioctl-map.md, Mode-2 JTAG pending
  response closed). Follow-up metadata confirms modes 0 and 1
  each returned status 0 three times; modes 2, 3, 4 and 5
  each returned status 4 forty-eight times. All 198 requests
  returned NTSTATUS success. Every observed first-command
  rejection therefore matches the recovered legacy mode >= 2
  behavior. No change to the JTAG mode admission rule is warranted.
  This does not independently validate the subsequent fetch header
  or data returned by supported modes. Do not enable unsupported
  JTAG modes or copy undefined legacy pool contents. Family 1 opcode 0x96 (28 bytes)
  had the slowest observed calls, approximately 62–94 ms.
  No causal link to failed channel adjustment established.
  Next: inspect packed command/fetch metadata and distinguish
  UI nonresponse from rejected settings. Do not increase the DMA
  budget or change the driver until evidence supports a change.
  Known input stimulus remains unspecified.
  Private evidence: Batch36-XStreamGui-01.
  One startup authorization consumed. No retry or further hardware
  actions authorized. A longer bounded qualification with a known
  input signal is the proposed next experiment, rather than
  additional small budget increments. Current MTT source and
  package contracts require a positive shared limit; do not remove
  that contract or alter mapping/timeout/quarantine semantics without
  explicit review. Collect existing finalization metadata and
  distinguish protocol status from transport status before live work.
  No retry, reboot or deliberate Single action is authorized.
  Preserve all WDM mapping, completion and unknown-active quarantine
  checks. Full initialization and waveform correctness remain unproven.
- Synthetic close/termination tests reproduced missing-footer cases and
  verified the hardened tracer. See the
  [Batch 33 findings and test](handoffs/batch-33-xstream-com-timeout-causality.md#native-trace-finalization-investigation).

- The earlier 13:52 local-time captured attempt followed a verified cold boot
  and successful read-only preflight on unchanged
  `oem109.inf`. The subsequent Single experiment stopped during its only GUI
  startup, before trigger Stop and C1 could be confirmed. Dallas reads and a
  130-byte family-2 opcode-`0x03` request succeeded. A fully captured 128-byte
  variant received six `STATUS_INVALID_DEVICE_REQUEST` responses before the
  process exited. No operator signal, observed Single press, MAM GO or waveform
  occurred. The native footer was absent and the kernel collector completed.
  See the [Single attempt and transport result](handoffs/batch-33-xstream-com-timeout-causality.md#single-attempt-stopped-during-gui-initialization).
  This capture does not identify the cause of the later owner-reported
  Timebase Descriptor failure.
  The shared opcode-0x03 planner now also admits the observed 110-byte
  command payload with the complete 10-byte companion record (128 bytes
  total). The existing 112-byte payload remains accepted. Both retain
  exact record type/signature/output framing, payload-derived send length
  and the existing 10-second response timeout. Synthetic positive and
  negative cases were added; no hardware replay or installation occurred.

- The post-resume snapshot before the cold boot found `1570:0005` in PCI configuration
  space, with Command `0x0000`, Memory Space Enable clear and BAR0–BAR2
  raw values zero. Windows still reported the prior assigned ranges,
  D0, and OK/problem code zero. The comparison stopped before any MMIO.
  The installed `oem109.inf` identity and service remained unchanged.
  The mismatch establishes a PCI memory-decode problem at snapshot time.
  Its onset and the cause of configuration loss remain unknown.
  One authorized cold boot restored Command `0x0006` and BAR assignments.
  Reading FVER, ACQFVER and ONEWIRE returned `0x2`, `0x3` and `0x0`.
  The unchanged driver's ordinary XStream GUI then passed Dallas ROM ID
  and opened its main window in trigger `Stop`. No waveform, MAM request,
  GO or admission-limit denial was observed. The event enable mask
  reached `0x02BF` but the historical `85FB/40/01` transition was absent.
  The GUI exited zero after normal close, with a missing native trace
  footer. See the [cold-boot result](handoffs/batch-33-xstream-com-timeout-causality.md#cold-boot-and-gui-result).
  See the [resume snapshot](handoffs/batch-33-xstream-com-timeout-causality.md#post-resume-pci-decode-snapshot).

- One ordinary GUI launch on the unchanged `oem109.inf` reached a black
  `LeCroy DSO` window and a `No Hardware Detected (2)` dialog. The first
  WR6k request, `GET_DALLAS_ID`, failed after ten 1-Wire reset polls that
  ended at `0xFFFFFFFF`. CDB located the visible wait in the message box.
  Calibration, event status and MAM were not reached. The prior embedded
  attempt on the same driver passed the ID query. Windows woke from sleep
  about 110 seconds before the GUI launch, making resume a lead for the
  unavailable register response.
- The source now stops Dallas ROM retries after an exhausted poll ends in
  an all-ones read. Host-only cases passed 5/5 and source contracts 77/77.
  This offline correction was not deployed. The installed device continues
  to report OK/problem code zero. See the
  [GUI result](handoffs/batch-33-xstream-com-timeout-causality.md#gui-result-and-first-failing-operation).

- The November 28 Batch 33 run passed host and capture preflight. The one
  COM activation coincided with a second XStream process from the service
  host running `DcomLaunch`. All 718 observed `Acquisition` lookups
  returned, but their COM server PID is unverified. The observer timed out
  with no waveform, then the instrumented target was terminated 55 seconds
  later. No RPC exception was recorded before the observer stopped.
- All 511 captured WR6k dispatches from the instrumented PID completed. Event
  registration and the enable mask reached the historical baseline, while
  the later `85FB/40/01` status query and associated acknowledgement were
  absent again. There was no observed MAM request or GO. The capture cannot
  establish whether the expected interrupt or event signal occurred.
- The embedded run's second process was absent before the later GUI
  attempt. Any activity between those checks remains unknown. The normal
  GUI trace observed only its instrumented process. The driver still allows
  at most one MAM admission and the latch remains unknown.
  See the [Batch 33 run](handoffs/batch-33-xstream-com-timeout-causality.md#authorized-startup-on-november-28-2026).
- The normal WDM-v3 retirement path supports reuse by design. The installed
  one-launch budget rules out regular operation. Consecutive hardware
  completions and a valid C1 waveform against a known signal remain open.

## Batch 31 installed candidate runtime qualification

- The signed Release x64 candidate `0.2026.1126.1` was installed once as
  `oem109.inf` on 2026-11-26. The approved INF/CAT/SYS/PDB/manifest hashes
  matched before dispatch; the loaded SYS hash is
  `6596BF9F486DABE2A3D1CF36AE8906DB24663381D724B85CB42C34777F3D3D75`.
- The elevated PowerShell 5.1 installation workflow returned exit code 0 and
  published `oem109.inf` for the stable PCI instance. Its qualified DebugView
  capture recorded an independently attributable StorNVMe kernel message;
  the raw capture SHA-256 is
  `9126FFE835EADB21661756D69B280D3ECCAFD8AC6E8C8421873945AAAE0CBDEF`.
- Post-install state: device `OK`, problem code 0, service running, all five
  legacy interface classes published once for the PCI function, and no
  relevant new Kernel-PnP, Code Integrity, or service errors in the examined
  interval.
- The complete authorized R0/R1 runner passed: R0 9/9 and R1 2/2, each command
  dispatched once with exit code 0 and no timeout. R0-7 returned `0x110`;
  R0-8 returned `0x2CAE`; R1 identified PCI `1570:0005` at observed BDF
  `5:1.0`; both START paths returned `0x00000002`. The persistent evidence is
  outside the public repository at
  `C:\Users\LeCroyUser\.codex\driver-backups\Batch31-R0R1-20261126-01`.
- No XStream start, acquisition, MAM GO, DMA, additional PnP transition, or
  reboot occurred. The candidate's `MamLaunchLimit=1` remains in force; any
  further hardware operation requires separate authorization.

## Batch 31 signed WDM-v3 MAM candidate

- The Batch 30 pre-GO status fix is packaged from source commit
  `50530b8d88cfee36ec23b8648611a4bafd6dfc4e`. Driver tree:
  `5225aaed874c2f5b461280b63f234d83563cd2e3`; include tree:
  `eb1420b7c97a5e9d827aee59dadd8b0d6dbf3add`.
- Release x64 candidate `0.2026.1126.1` is frozen and locally test-signed.
  Its signed promotion was made without rebuilding; the original unsigned
  package remains unchanged. It has
  PnP diagnostics, WDM-v3 MAM, `MamLaunchLimit=1`,
  `FirstMamExperimentOnly=false`, and unsafe legacy PFN DMA disabled. The
  default production build remains no-launch. The manifest records 852/852
  functional tests and 66,000/66,000 stress iterations; Debug/Release builds,
  INF verification and catalog generation passed. Source/ABI contracts are
  76/76. See the [Batch 31 handoff](handoffs/batch-31-package-qualification.md)
  for both artifact sets and test details.
- Signing was completed once for the frozen candidate described below. The
  later authorized installation and R0/R1 qualification are recorded above.

## Batch 32 XStream/MAM qualification result

- Passive inspection reconfirmed `oem109.inf` / `0.2026.1126.1`, the expected
  loaded SYS hash, device `OK` / problem code 0, running service, and all five
  enabled interface instances. The frozen Batch 31 INF/CAT/SYS/PDB/manifest
  hashes matched their approved identities at preflight, before the single
  authorized XStream attempt described below. No installation or PnP operation
  occurred.
- Offline Windows PowerShell 5.1 tests passed: launcher mock suite 51/51,
  COM lifecycle 8/8, IOCTL trace 29/29, and single-waveform observer 13/13.
  The production x86 launcher/hook also passed synthetic end-to-end capture.
- One freshly authorized `XStreamWithCapture` attempt ran with authorization
  ID `B32-XSTREAM-20261127-01`. Elevated passive readback showed BCD
  `testsigning Yes`, Driver Verifier flags `0`, no verified drivers, and the
  expected healthy device/package. Capture readiness was established by a
  captured StorNVMe kernel message. One XStream process/root COM activation
  occurred; the first `Acquisition` lookup failed with RPC server unavailable
  (`0x800706BA`) after about four minutes. No explicit `Acquire()` occurred.
- The XStream observer returned failure and the trace launcher terminated its
  target at the bounded timeout (exit `1460`). The private trace has 3,748
  records, no footer, and classification
  `VALID_PARTIAL_LAUNCHER_TERMINATION`. It contains 482 complete native
  `CFDC2110` calls, all with NTSTATUS `0x00000000`, none pending or truncated;
  family-2 opcode `0x03` and direct `CFDC2138` calls are absent. The kernel log
  has no `CFDC2138` or `MAMRGO` marker. **No MAM GO was observed; because the
  capture is partial and the FDO launch latch is not readable, do not treat the
  limit as reusable or retry.** No waveform was returned.
- After capture ended, `oem109.inf`, SYS hash, device `OK` / problem code 0,
  running service, and all five enabled interface classes were unchanged.
  XStream and DebugView processes ended; the `Dbgv` system-driver service is
  absent. No relevant Kernel-PnP, WHEA, or Service Control Manager errors were
  found. Code Integrity 3033/3089 events were for `svchost.exe` loading
  Bonjour `mdnsNSP.dll`, including an occurrence before dispatch; they are not
  LeCroy driver failures.
- Raw IOCTL and kernel traces remain private and were not committed. Their
  hashes, exact event timeline, preflight evidence and the incomplete-capture
  limits are recorded in the
  [Batch 32 handoff](handoffs/batch-32-mam-status-xstream-qualification.md).

## Batch 33 offline RPC-timeout analysis

- Batch 32's `0x800706BA` is **indeterminate, with strong timing correlation
  to launcher termination**. The observer recorded the error at
  `00:40:28.3430275Z`; the root COM call returned at `00:36:28.5251868Z`, so
  the call lasted 239.813 s. The internal 240-s observer deadline was
  `00:40:28.5251868Z`, 182 ms later. That deadline could not interrupt the
  synchronous `Item('Acquisition')` COM dispatch.
- The native launcher waited 260 s after `ResumeThread` and then terminated
  the target with exit code 1460. The retained hook header at
  `00:36:08.1847243Z` preceded resume; the observer was dispatched at
  `00:36:08.7843545Z`. Therefore the possible native target deadline spans
  the RPC timestamp. Batch 32 did not record resume, timeout, termination-call
  or actual-exit timestamps, so it cannot establish which occurred first.
- The private trace contains 3,748 records, including 532 completed native
  `NtDeviceIoControlFile` records and 482 completed `CFDC2110` calls. Those
  calls returned NTSTATUS success without captured truncation, but protocol
  response semantics were not validated. Repeated family-1/opcode-`0x81`
  and family-0/opcode-`0x84` calls continued during the blocked lookup; the
  final completed native IOCTL was sequence 3748 at `00:38:18.0196946Z`.
  The hook logs after an API call returns and has no in-flight entry record,
  so an active call at termination cannot be excluded. No opcode `0x03`,
  direct `CFDC2138`, MAM GO or waveform was observed.
- Offline diagnostic changes now journal COM call entry/return/exception,
  independently timestamp observer and target deadlines, record process/thread
  snapshots, and persist launcher termination and exit timing. The next
  experiment remains unauthorized and requires fresh physical isolation
  confirmation; the MAM one-shot latch remains unknown. See the
  [Batch 33 handoff](handoffs/batch-33-xstream-com-timeout-causality.md).
- Focused Windows PowerShell 5.1 validation passed: launcher 51/51, COM
  lifecycle/process-deadline 24/24, trace/orchestration 32/32, and
  single-waveform observer 13/13. The x86 launcher/hook tests used synthetic
  processes only; no vendor COM server, driver or hardware was used.
- A later fresh owner authorization for one more XStream run stopped during
  elevated preflight, before the production launcher, DebugView capture, or
  XStream dispatch. The temporary bootstrap was saved as UTF-8 without a BOM;
  Windows PowerShell 5.1 therefore misread the German `Überprüfte Treiber`
  regex literal. Verifier output itself showed flags `0x00000000` and `Keine`
  verified drivers; an ASCII-only PS 5.1 regex using Unicode code points
  matched the same read-only output. The bootstrap failure log SHA-256 is
  `C936EB1BCD9DDF20F81AB590F3F31BE7E6BF696CEDBAD3EC564A00DF55DC36FC` and
  remains private. No capture or XStream attempt marker exists. Post-stop
  passive inspection confirmed `oem109.inf`, version `0.2026.1126.1`, the
  expected loaded SYS hash, device `OK` / problem code 0, service running,
  and no XStream, DebugView, or `Dbgv` service. The authorized live run was
  not dispatched; the explicit stop condition was honored. Any future live
  attempt requires fresh owner authorization.

## Batch 30 MAM status propagation

- Batch 30 resolved the success/zero-information discrepancy in the retained
  Batch 28 trace. The launch-limit validator returned `STATUS_DEVICE_BUSY`,
  but successful no-launch mapping cleanup overwrote it with success before
  IRP completion. The source correction preserves the operation status when
  cleanup succeeds; cleanup failure still takes precedence and quarantines.
- The production-stage regression reproduced the old failure before the fix
  (164/165) and passes after it. Focused DMA, descriptor, gate, MDL, pre-GO,
  and source/ABI suites pass; Debug/Release default-off and WDM-v3 MAM/limit-1
  x64 builds succeed. Exact results and unsigned binary hashes are in the
  [Batch 30 handoff](handoffs/batch-30-mam-status-propagation.md).
- At the end of Batch 30, this correction was source-only and the installed
  `oem108.inf` / `0.2026.1030.2` image still contained the defect. Batch 31
  later installed the signed corrected candidate as `oem109.inf`; its R0/R1
  result is recorded above. Batch 30 itself performed no signing, installation,
  XStream, IOCTL, DMA, PnP, or hardware operation.

## Batch 29 XStream RPC and capture analysis

- Batch 28's one authorized XStream startup returned the root COM object, then
  failed resolving `Acquisition` with RPC server unavailable (`0x800706BA`).
  There was no explicit `Acquire()` call. No retry is authorized. The exact RPC
  server lifetime cause remains unknown; PowerShell was STA, so apartment
  mismatch is not established.
- The private JSONL prefix contains 7,160 records, 2,130 IOCTL API records and
  1,098 `CFDC2110` records, but ends at `21:41:03.3368581Z` without its footer.
  The required family-2 opcode-`0x03` request/response is absent from this
  surviving prefix; later traffic cannot be ruled out. The 130-byte/14-byte
  transaction and `STATUS_INVALID_DEVICE_REQUEST` question remain unqualified.
- Batch 29 reclassified the retained kernel evidence: one 3,072-byte
  `CFDC2138` transaction has `completed=1`, `released=1`, status success, two
  mapped segments and three descriptors. Correlated source shows one MAMRGO
  register write, matching INTST-bit-0 completion via ISR/DPC, and normal map
  retirement. This is source-corroborated one-transfer evidence, not waveform
  proof or independent bus-analyzer evidence. Thirty-three other
  requests have matching `MAM_DMA_LIMIT: admission denied limit=1` records and
  released mappings, proving they were rejected before arm/interrupt-enable/
  GO. The old installed binary reported success with zero information because
  cleanup overwrote the launch-limit rejection. Batch 30 reproduced and fixed
  this source defect offline; the installed `oem108.inf` binary remains
  affected until a separately approved replacement.
- The child was reported exited with code 0, but the trace has no footer and
  lacks durable parent finalization metadata. The capture is therefore
  incomplete; there is no evidence proving a process crash. The observer's
  prior retry loop also obscured the first RPC-failure timestamp. Batch 29 adds
  fail-fast RPC classification, COM timing fields, parent-owned capture
  finalization metadata, and a strict complete/partial/unknown classifier.
- Offline tests pass under Windows PowerShell 5.1: lossless trace and launcher
  suite 28/28, COM lifecycle 8/8, and single-waveform observer 13/13. No live
  XStream, driver, PnP or hardware operation occurred in Batch 29. Any future
  XStream run requires fresh physical-isolation confirmation and explicit
  authorization.
- A passive host snapshot on 2026-11-25 again found the stable PCI device `OK`,
  bound to `oem108.inf` version `0.2026.1030.2`, service running, and on-disk
  SYS hash unchanged. No XStream/acquisition process was present. The five
  interface result is from the prior retained Batch 28 snapshot; it was not
  re-enumerated in Batch 29. The host booted after the Batch 28 attempt; the
  driver initializes its `MamLaunchLimit=1` admission counter with each FDO.
  A future XStream start may therefore admit one MAM GO. Batch 28 authorization
  is consumed; require fresh authorization covering that possibility and
  renewed physical x86-disk isolation confirmation.
- Private evidence is retained at
  `C:\Users\LeCroyUser\.codex\driver-backups\Batch28-XStreamWithCapture-20261106-attempt2`.
  The 33-file final inventory SHA-256 is
  `1C360F4DE289AF40C67F18FC71F9E001686B127261075844B168C572E2BA4EFD`;
  trace SHA-256 is
  `CAC96BA72349C13C7D928A7042F608523E72BD74CB5B4157912BB8B27EE45848`;
  kernel capture SHA-256 is
  `47A0F528C1EC5B24C00E414DAEFAD863D4B80416F215BCCD32BF81FEE10AC868`.
  See the [Batch 28 handoff](handoffs/batch-28-first-xstream-startup.md).
  See also the [Batch 29 analysis](handoffs/batch-29-xstream-rpc-capture.md).
  See the [Batch 30 status-propagation analysis](handoffs/batch-30-mam-status-propagation.md).

## Batch 27 installed candidate R0/R1 qualification

- On 2026-11-04, the existing signed Batch 26 candidate was verified against
  all five approved hashes and installed exactly once through the captured
  launcher. PnPUtil reported success and published `oem108.inf`; no rebuild,
  re-sign, extra PnP cycle, XStream start or MAM launch occurred. The frozen
  identity is recorded in the Batch 27 handoff.
- The installed device remains `OK` with problem code zero, service
  `LecS65AcqDrv` running, and five active interface instances. The loaded SYS
  hash remains
  `2F0F53A707C6B658FF28FAFC4A8904E7EEB5F7B2E9D2BC414A2382A859C68653`.
- The original authorized run completed R0-1 through R0-7 once with exit code
  0; R0-7 returned trace size `0x110`. The previous R0-8 attempt remains
  indeterminate because its marker had no process-info or completion evidence.
  Under a later, separately authorized continuation, R0-8 and R0-9 each
  completed once with exit code 0, followed conditionally by R1-1 and R1-2,
  also once each with exit code 0. The prior R0-1 through R0-7 commands were
  not repeated. The combined result is 9/9 R0 and 2/2 R1 PASS across distinct,
  explicitly labeled runs.
- The installation launcher recorded `INSTALL CHILD PASS` and its child log
  records PnPUtil exit code 0. Its own result JSON remained empty and the
  launcher did not finish after capture collection; the no-child PowerShell
  parent was stopped after it remained hung. The successful installation is
  established independently by PnPUtil output and passive device metadata,
  but the launcher orchestration result is incomplete. Preserve the original
  external evidence at the path in the handoff.
- Offline review found two independent unbounded-wait risks in the prior
  launcher: a parameterless native `Process.WaitForExit()` and collection from
  a PowerShell job stream after its timeout. The retained evidence cannot
  identify which wait held the old parent; no process dump was captured. The
  capture worker itself logged exit 0 at its configured duration. The revised
  launcher writes a durable sidecar result, validates its schema and bounds
  native process and pipe-drain waits.
- The continuation R0-8 output was `AE2C0000` (little-endian `0x2CAE`); R0-9
  accepted the zero-delay request and returned zero bytes. R1-1 identified
  `1570:0005` at observed BDF `5:1.0`; R1-2 returned `0x00000002` from both
  START read paths. The BDF is an observation, not the stable identity. The
  runner's preflight and post-R1 snapshots both passed with `oem108.inf`,
  problem code 0, service running and all five interfaces published. XStream
  and MAM GO were not executed or authorized by this continuation.
- Persistent continuation evidence is in the private local root
  `Batch27-R0R1-20261105-continuation1`. Its 49-entry SHA-256 manifest has no
  mismatches; manifest SHA-256 is
  `93EFE470BC39434FFD7806300EA2223A21EB39843BA187DAAADB574AB3E58E4A`.
  Individual result hashes and exact timestamps are in the Batch 27 handoff.
- Offline validation: source/ABI contracts 74/74; Batch 3 continuation mocks
  24/24; package workflow compatibility 32/32 under Windows PowerShell
  5.1.19041.6456 and 32/32 under PowerShell 7.6.9; diagnostic
  capture/install orchestration 51/51 under Windows PowerShell 5.1.19041.6456.
  The launcher mock suite ran with its explicit test-only elevation override
  (`Elevated=false`); no active mode was executed.

## Batch 27 lossless opcode-0x03 capture preparation

- The retained Batch 25 kernel trace contains only the first 64 of each 130-byte
  opcode-`0x03` request; the missing 66 bytes cannot be recovered and have not
  been guessed. Standalone replay is therefore not a prerequisite.
- The existing external x86 observer now captures complete request/response
  bytes before XStream runs: suspended launch, pre-resume injection, exclusive
  PID readiness, format-4 ordering/correlation/footer metadata and private
  post-capture hash validation. The signed driver does not change.
- Windows PowerShell 5.1 offline results are lossless capture/orchestration
  18/18, single-waveform runner 9/9 and diagnostic launcher 44/44. Raw opaque
  bytes are excluded from repository results.
- Frozen signed candidate `0.2026.1030.2` was reverified byte-for-byte and was
  not rebuilt or re-signed. It was later installed as `oem108.inf`; the
  incomplete R0/R1 result and current device state are recorded above.
- A future XStream capture remains separately authorized and requires a
  complete, reviewed R0/R1 qualification plus fresh physical x86-disk
  isolation confirmation and the existing `MamLaunchLimit=1`.

## Batch 26 opcode-0x03 compatibility preparation

- Original x86 analysis establishes that CFDC2110 family 2 opcode `0x03`
  forwards the complete A5FB record through the existing BAR1 message
  transport, marks a response pending and changes only the next response wait
  from the five-second default to ten seconds. The historical constant `0x19`
  is a nonzero pending-response selector, not a timeout value.
- The six Batch 25 calls have one observed shape: 130 input bytes, 14 output
  bytes, a six-byte-output A5FB record with a 112-byte payload beginning
  `40 02 03`, followed immediately by the eight-byte-output `85FB 40 00`
  fetch record. The 109-byte opcode body is intentionally opaque.
- The native implementation now admits only that complete two-record shape,
  sends 114 bytes from `record + 6`, binds a one-use ten-second wait to its
  companion fetch, and then restores the default timeout. It reuses the
  existing whole-batch `TransferMutex`; it adds no DMA, MAM, MTT or acquisition
  admission. A failed transport is returned in the legacy response record,
  including `0x102` for response timeout.
- Debug and Release x64 rebuilds completed with zero warnings and errors using
  WDK/SDK `10.0.28000.0` and MSVC `14.41.34120`. Focused opcode tests pass
  20/20, source/ABI contracts 74/74, and the complete Windows PowerShell 5.1
  Dry suite passes, including DMA stress 5,000/5,000 and INTEN stress
  1,000/1,000. No live request, XStream start, installation or PnP transition
  was performed.
- The one authorized package run produced signed Release x64 candidate
  `0.2026.1030.2` from source/workflow commit
  `414f18e6c4f8072b05e7d60d8ef2a5c1218ada42`. Package regression is 849/849
  functional and 66,000/66,000 stress iterations. PnP diagnostics, WDM-v3 MAM
  and `MamLaunchLimit=1` are present; unsafe PFN DMA remains disabled.
  Authenticode, the local test chain, CAT membership and SYS/PDB identity pass.
  Frozen hashes are INF `BC7734C1...976CF4`, CAT `28BFF32C...A5617`, signed
  SYS `2F0F53A7...C68653`, PDB `78D8D941...2710B` and manifest
  `F615EA1F...5D116`. At the end of Batch 26 package preparation, installation
  had not yet been authorized and `oem107.inf` remained active; the subsequent
  Batch 27 installation is recorded at the top of this status file.
- The 32-bit COM registration remains present and points
  `LeCroy.XStreamDSO`/CLSID `{03960F1A-A888-4335-AB08-6F8BE55F0D9B}` to the
  expected local server. This weakens a missing-registration hypothesis but
  does not prove that opcode `0x03` was the sole Batch 25 startup failure.

## Batch 25 first XStream attempt

- The authorized `XStreamWithCapture` attempt used `oem107.inf`, version
  `0.2026.1030.1`, loaded SYS SHA-256
  `184471C04BCE4688D3EE6EAC01049606F7878D9A0568419F0A08516282F35CAE`,
  after the owner confirmed physical isolation of the productive x86 disk.
  Capture readiness was established before the durable application marker.
- XStream DSO 8.5.1.1 is registered as the 32-bit COM local server
  `lecroyxstreamdso.exe`. The executable has SHA-256
  `27664EBDB356BB11740312AA68FAF38FB2739D7B4E6421C0A4ADA9FF0C3D0A4F`
  and valid Teledyne LeCroy Authenticode. DebugView CLI 5.02 remains pinned to
  `7954A8BBEB1F650BB5D2B8C4C6B642FD4585319D2092433CA841C7D672A4634B`.
- Exactly one COM activation was dispatched. XStream process 35636 opened four
  driver handles and issued 511 initialization IOCTLs, but the COM class never
  registered. Activation ended with `CO_E_SERVER_EXEC_FAILURE` (`0x80080005`)
  and System DCOM event 10010. The observer made zero explicit `Acquire()`
  calls, changed no CVAR and did not retry or force-kill the application.
- The kernel trace contains zero `CFDC2124`, zero `CFDC2138` and no MAM, GO,
  mapping, descriptor, IRQ or DPC marker. No waveform was returned, no DMA
  resource existed to retire or quarantine, and the per-FDO launch admission
  remains unused. This is classified as **failure before GO**.
- The only failing driver requests were six identical `CFDC2110` chains with
  family 2 opcode `0x03`; the validated gate returned
  `STATUS_INVALID_DEVICE_REQUEST`. Original-driver analysis already identifies
  this opcode as a common-transport send with an extended response timeout.
  Its timing and uniqueness make it the leading concrete compatibility blocker,
  but the trace alone does not prove it is the sole cause of COM registration
  failure.
- Offline evidence passes: single-waveform runner 9/9, MAM gate 21/21,
  source/ABI contracts 73/73 and complete launcher failure injection 44/44
  under Windows PowerShell 5.1. The launcher suite used its test-only
  non-elevated override; real active mode still requires an elevated token.
- Post-attempt state passed: problem code zero, running service, exact loaded
  SYS hash and all five interfaces. XStream and DebugView exited, the temporary
  `DBGV` service was removed, and no target Kernel-PnP, Code Integrity or WHEA
  error appeared. The private kernel-capture SHA-256 is
  `DA4B0DC8066BC645658557728F4FA8F76DEE1AA8827AEA3D2010B51A5CE003B9`;
  the post-state JSON SHA-256 is
  `24CC773D634F062537904E9ACA715E4FD19E8F18B5651ACB6C2454A0420F67EE`.

## Batch 24 regular-MAM candidate preparation

- Historical x64 traces prove that XStream automatically rearms MAM DMA: the
  first visible-waveform trace contains 3,134 successful `CFDC2138` calls and
  the broad control trace contains 43,157. Starting XStream is not a one-GO
  boundary.
- The regular WDM-v3 path preserves the legacy ABI, register order, completion
  response, registration reuse and normal retirement while using Windows DMA
  logical addresses. PFN DMA and MTT launch remain disabled.
- `LecMamLaunchLimit=1` now provides a separate atomic pre-MMIO admission bound
  for the first XStream candidate. It is independent of the consumed Batch 23
  latch; default builds remain no-launch.
- Signed candidate `0.2026.1030.1` from commit `24fe8d90...6b815` passed
  Authenticode, chain, catalog membership, SYS/PDB identity, Dry 847/847 and
  stress 66,000/66,000. Its signed SYS is `184471C0...35CAE`.
- One captured installation published `oem107.inf`; device status is `OK`,
  problem code zero, service running and five interfaces active. The exact-once
  installed matrix passed R0 9/9 and R1 2/2 with PCI `1570:0005` and both START
  reads `0x00000002`. No XStream process or MAM GO was started.

## Batch 23 first physical MAM DMA

- The owner confirmed that the productive x86 disk was physically disconnected
  and authorized one 16-byte MAM GO. The authorization was recorded before the
  exclusive dispatch marker. A PowerShell literal error stopped one orchestration
  invocation before authorization recording, marker creation or process start;
  it caused no device command and did not consume the hardware authorization.
- The hash-pinned command
  `lecdiag mam-dma-once I-AUTHORIZE-ONE-MAM-GO` was then dispatched exactly
  once against installed `oem106.inf`. It returned exit code zero without
  timeout: the four-byte result contained completed count 16, and the token was
  unregistered.
- Kernel evidence records exactly one `CFDC2124`, one exact-shape gate
  consumption, one `CFDC2138` and one `CFDC2128`. The WDM-v3 transaction had
  one 16-byte SG segment and two validated descriptors including the terminator.
  It reports `launchDenied=0`, `completed=1`, `released=1`, `quarantined=0` and
  `STATUS_SUCCESS`.
- `completed=1` on this production path requires a matching physical bit-0 IRQ,
  generation-matched DPC consumption and event delivery, followed by successful
  INTEN cleanup. Normal retirement then released the Windows DMA mapping. No
  `UnknownActive` quarantine exists. The capture does not log each register
  write separately and the diagnostic did not retain or print the 16-byte
  payload, so no waveform-content claim is made.
- Passive post-test state remains `OK`, problem code zero, service running,
  five interfaces and the exact loaded SYS hash. No new target Kernel-PnP,
  Code Integrity or WHEA error was observed. DebugView and Dbgv were removed.
  No second transfer is permitted in this batch.

## Batch 21 installed first-transfer gate

- Batch 22 passive preflight reconfirmed the complete installed identity without
  opening a device handle: `oem106.inf`, version `0.2026.1029.1`, exact loaded
  SYS hash, D0, problem code zero, running service and five interfaces. Test
  signing remains enabled, Secure Boot and Driver Verifier are inactive, crash
  dump policy is retained, and no acquisition or capture client is running.
  The loaded SYS contains all three required diagnostic/experiment markers.
- The frozen `lecdiag.exe` SHA-256 is
  `0AF2D96B95D867EE6B0BCA2066BBE94D0F36E6DA743E81EA06AB078E594CDD34`;
  the qualified DebugView 5.02 SHA-256 remains
  `7954A8BBEB1F650BB5D2B8C4C6B642FD4585319D2092433CA841C7D672A4634B`.
  No Batch 22 dispatch marker exists and GO count remains zero. Software disk
  inventory still exposes only the x64 NVMe, so the owner must explicitly
  confirm physical x86-disk disconnection and authorize one GO before capture
  and command dispatch.

- The Batch 20 frozen candidate was installed exactly once as `oem106.inf`,
  version `0.2026.1029.1`. Loaded SYS SHA-256 is
  `647A7B38597C19D96DF509557E05895C5074727C329EFBD182AD01AC144E3F71`.
  The captured launcher reports one capture, one installation and no PnP
  restart or retry. The device is `OK`, problem code is zero, the service is
  running and all five interfaces are active.
- The PowerShell 5.1 launcher now resolves an omitted PnPUtil path inside the
  elevated process. It rejects literal environment-variable text, relative or
  missing paths and retains absolute-path/hash validation. Focused production-
  path tests pass 41/41.
- The installed candidate completed the permanent exact-once runtime matrix:
  R0 9/9 and R1 2/2 PASS. Trace size is `0x110`, register-list size is
  `0x2CAE`, PCI identity is `1570:0005`, observed BDF is evidence-only `5:1.0`,
  and both START reads are `0x00000002`. Eleven dispatch markers and eleven
  completion records exist; no target failure event was observed.
- The install trace proves the experiment markers, successful local START,
  IRQ connection and five interface publications. Forwarded
  `STATUS_NOT_SUPPORTED` values remain attributable to the lower stack.
- Software inventory exposes only the healthy x64 NVMe disk
  `HFM256GDHTNG-8510B`, serial `ACE4_2E00_9590_A2AA.`. This does not prove that
  the productive x86 disk is physically disconnected. This Batch 21 pre-GO
  condition was later satisfied explicitly for the single Batch 23 transfer.

## Batch 20 first-transfer preparation

- Source commit `389add8559c82a656e5e7a8b45bae12847f72bb5`
  strengthens the first-MAM gate around the actual Windows DMA mapping and
  encoded descriptor table. It requires channel `0x30`, config `0xC00`, 16
  bytes, one complete SG segment, a 32-bit aligned/ranged logical address, two
  exact descriptors including `{0,0}`, and atomically consumes one attempt per
  loaded FDO before any acquisition MMIO. The default production build remains
  no-launch.
- Debug and Release x64 builds completed with zero warnings or errors. The
  package workflow recorded 846/846 functional checks and 66,000/66,000 stress
  iterations. The focused gate suite passed 17/17, including shape, descriptor,
  range, repeat and concurrent-handle rejection.
- The signed Release candidate is version `0.2026.1029.1`.
  Its hashes are INF
  `653622D71A7E4F62954A441947C691D090AC6ABF4B3FDC6BF342BEBF24F88B06`,
  CAT `E28B7EC2870454CFF6B88747D4496C67FCF3F1F8D0045FDB57E22E6D7752DD83`,
  SYS `647A7B38597C19D96DF509557E05895C5074727C329EFBD182AD01AC144E3F71`,
  PDB `AF8FF333B31BCA2FEBD40ACE87BE741296D46F028861D48EF40A95CB093ADCB3`
  and manifest
  `000055E084E4554669ED8D74D2EB747FCA5393DF19415AB14EA0B57E486BE653`.
  Authenticode, the local chain, CAT membership, SYS/PDB identity and all three
  diagnostic/experiment markers passed.
- The first `InstallWithCapture` launcher attempt established kernel-capture
  readiness but failed closed before installation because its caller passed
  the literal text `$env:SystemRoot\System32\pnputil.exe` instead of an absolute
  path. Evidence records `CaptureInvocations=1`, `InstallInvocations=0` and no
  install-attempt marker. DebugView was then stopped; no DBGV component remains.
- The installed driver is therefore still `oem105.inf`, version
  `0.2026.1028.1`, loaded SYS SHA-256
  `09BCC6BCD7A3BE9DC4EFD4B12C66E125B3F9C4455D97AA35C10CDB356EF69AC6`.
  Before/after passive baselines both show device `OK`, problem code zero, a
  running service and five interfaces at observed BDF `5:1.0`. No Batch 20
  R0/R1 matrix or GO was dispatched.
- Software again enumerated only the x64 NVMe disk. Physical disconnection of
  the productive x86 disk remains unconfirmed and independently blocks GO.
  Keep XStream and all acquisition clients closed while `oem105.inf` is active.

## Batch 18 offline MAM DMA restoration

- The legacy `CFDC2124 -> CFDC2138 -> IRQ/DPC -> completion` ABI is connected
  to the persistent WDM-v3 mapping and transaction owner. Descriptors contain
  Windows DMA logical addresses; the PFN-derived live path remains disabled.
- Normal completion requires a matching physical IRQ, DPC event delivery and
  successful INTEN cleanup before the per-call mapping is retired and another
  generation admitted. Uncertain post-GO results are quarantined.
- `LecWdmV3MamDma=true` is the development-only gate and defaults to `false`.
  Ordinary Debug and Release builds therefore remain no-launch.
- `lecdiag mam-dma-once I-AUTHORIZE-ONE-MAM-GO` prepares one future 16-byte,
  channel-`0x30`, config-`0x00000C00` experiment with no retry.
- Debug and Release x64 driver/`lecdiag` builds completed with zero warnings and
  errors. Focused results: transaction 176/176, default gate 16/16,
  synchronous WDM-v3/PnP 164/164, pre-GO contracts 11/11 and lecdiag command
  chain 19/19. The full Windows PowerShell 5.1 Dry runner passed; expanded
  stress passed DMA 50,000/50,000 and INTEN 10,000/10,000.
- This batch performed no device open, IOCTL, MMIO, GO, DMA, installation,
  PnP transition or XStream acquisition. Passive metadata reverified
  `oem104.inf`, version `0.2026.1026.1`, service Running, problem code zero and
  loaded SYS SHA-256 `32878635FCA12750A1B4489A542E0F71A22D002A445E824A07B5AD160F4F3E4E`.

## Batch 17 live no-launch qualification

- The signed Release x64 candidate is installed as `oem104.inf`, version
  `0.2026.1026.1`, with
  loaded SYS SHA-256
  `32878635FCA12750A1B4489A542E0F71A22D002A445E824A07B5AD160F4F3E4E`.
  The device is `OK`, problem code zero, the service is running and all five
  interfaces remain published. The `oem102.inf` and `oem103.inf` rollback
  packages remain retained.
- Production `CFDC2124` now retains only its locked MDL chain; legacy CPU-PFN
  descriptor construction is confined to the disabled unsafe compile branch.
  The safe `CFDC2138` path validates `DataBytes` and no longer depends on
  absent legacy `TotalDwords` metadata. Process-owned cross-handle ABI behavior
  is unchanged, preparation and unregister remain serialized by
  `TransferMutex`, and hardware launch remains unconditionally disabled.
- Debug and Release x64 built with zero warnings and errors. The package
  workflow passed 792/792 functional checks and 66,000/66,000 stress
  iterations. Focused MDL-only contracts passed 15/15; runtime qualification
  mocks passed 22/22; the elevated signing launcher passed 36/36 without key
  use before the single successful signing run.
- The repository-controlled exact-once ledger completed 9/9 R0 and 2/2 R1.
  Trace size was `0x110`, register-list size was `0x2CAE`, PCI identity was
  `1570:0005`, observed BDF was `5:1.0`, PCI command was `0x0006`, IRQ line was
  19, and both bounded START reads returned `0x00000002`. Device health remained
  unchanged after every stage. Matching `0xFFFFFFFF` reads are now rejected as
  an untrustworthy all-ones bus response rather than accepted as success.
- One captured PnP restart passed. The trace contains 48 `PNP_STATUS` records
  and proves five interface withdrawals/publications, one IRQ disconnect and
  reconnect, three BAR unmaps/remaps, REMOVE, Unload and successful START.
  Forwarded lower-stack query statuses of `0xC00000BB` remain visible; final
  device state is healthy and D0.
- The repository-controlled capture launcher now uses its qualified live stdout
  collector for readiness. The single authorized run reached readiness from an
  attributable StorNVMe kernel record while the raw file was still unflushed,
  proving that the Batch 16 buffering failure has been removed from the active
  path. The capture completed once, with no retry or PnP transition.
- Exactly one `CFDC2124` registered a 4-KiB destination and exactly one
  `CFDC2138` reached the production WDM-v3 path. Kernel evidence records one SG
  segment, two encoded descriptors, an unconditional launch denial,
  `released=1` and final `STATUS_NOT_SUPPORTED` with zero IRP information. No
  GO, acquisition, DMA-control register access or physical DMA occurred.
- The live `lecdiag` build misclassified the expected result because the failed
  Win32 call left its byte-count variable at the preceding registration value.
  It therefore stopped safely without explicit `CFDC2128`. The kernel trace is
  authoritative for the driver result; CLOSE then ran, and source inspection
  shows that the final owner handle releases this inactive registration. The
  byte-count reset and a stale-value mock are fixed offline; focused no-launch,
  command-chain, source and elevated-launcher tests pass 4/4, 17/17, 70/70 and
  34/34 respectively.
- Physical DMA bus-idle, post-GO retirement, real DMA and acquisition remain
  unproved. Repeating no-launch would not close that gap. A future GO-capable
  test requires a separately reviewed physical bus-idle/abort proof method and
  separate signing, installation and hardware authorization gates.

## Batch 12 legacy acquisition integration

- During Batch 12, the installed runtime remained `oem102.inf`, version
  `0.2026.1022.1`, with loaded SYS SHA-256
  `D4CFA707E4458D98B1CA91F4C6ADC1603E073752D3E18B77F457B1F2E294FC4A`.
  Batch 12 itself performed no device open, IOCTL, MMIO, acquisition, DMA,
  PnP, installation, signing, Verifier, power transition or reboot operation.
- The exact one-channel METHOD_BUFFERED `CFDC2124`/`CFDC2138` MAM path is the
  first production integration point. It preserves the 15-byte request ABI,
  binds the registered locked MDL chain to its PID and FileObject, maps it
  through synchronous WDM-v3 `GetScatterGatherListEx`, validates DMA-logical
  addresses, builds the common-buffer descriptor chain and then reaches the
  unconditional `LecDmaTxLaunchDisabled` gate. It performs no acquisition or
  DMA-control MMIO and releases only the never-launched mapping.
- START now creates the per-PDO adapter/common-buffer owner before publishing
  IOCTL admission. QUERY_STOP/QUERY_REMOVE, STOP, REMOVE, surprise removal and
  asynchronous device D0/Dx completions close or restore DMA admission through
  the same parent. RemoveLock, active-IOCTL rundown, `TransferMutex` and the
  publication reference keep the IRP, MDL, FileObject and adapter ownership
  valid through preparation.
- Original-x86 and FPGA/PCI evidence still provides no physical DMA-idle
  predicate. IRQ/DPC, `IIMCL=0`, `MTTCTL=0`, INTEN masking, timeout, reset,
  STOP, REMOVE and power-down do not prove final descriptor fetch or PCI write
  retirement. Post-GO uncertainty remains irreversible `UnknownActive`.
- Debug and Release x64 build with SDK/WDK 10.0.28000.0 and MSVC 14.41.34120,
  zero warnings and zero errors. Debug SYS SHA-256 is
  `53BA585AFB165C6818ABBDDB9BA82C4DB6E09827A60403AB8CD4AD4B9FE13EF9`;
  Release is
  `4961A8F664ED9AC0FF172E2B35952A8841C8DC166AEC2BE45E644E6EEF30A0D1`.
- The complete Dry suite passes. Focused synchronous SG/PnP integration is
  157/157, source contracts 69/69, publication 38/38 and continuation 17/17.
  Expanded stress passed DMA 50,000/50,000 and INTEN 10,000/10,000; an
  additional DMA run passed 250,000/250,000 observations.

## Batch 11 WDM-v3 software transaction

- The installed Batch 9 baseline remains unchanged: `oem102.inf`, version
  `0.2026.1022.1`, service running, problem code zero and loaded SYS SHA-256
  `D4CFA707E4458D98B1CA91F4C6ADC1603E073752D3E18B77F457B1F2E294FC4A`.
  Batch 11 performed no device open, IOCTL, MMIO, acquisition, DMA, PnP,
  installation, signing, Verifier or reboot operation.
- A compiled hardware-independent WDM-v3 transaction now models validation,
  file/process ownership, adapter/buffer admission, mapping, logical-address
  descriptor construction, publication, generation-safe completion,
  cancellation, timeout, retirement, POWER/PnP closure and diagnostics.
- A separate explicit no-launch WDM-v3 owner now executes the complete
  `GetDmaTransferInfo` / channel allocation / `MapTransferEx` / descriptor
  encoding / flush / free sequence against fake DDIs. Partial mappings and
  malformed or out-of-range SG lists fail before GO; cleanup uncertainty
  retains ownership and quarantines the adapter context.
- The production hardware-launch commit always fails with
  `LecDmaTxLaunchDisabled`; the possible-GO transition exists only under a host
  test define that is absent from the driver project. Legacy PFN launch gates
  remain closed.
- The staged PnP parent tracks D0/Dx separately from PnP state. QUERY and
  power-down close new mapping admission; failed resume stays closed, and only
  successful Started+D0 completion reopens no-launch preparation.
- Debug and Release x64 build with SDK/WDK 10.0.28000.0 and MSVC 14.41.34120,
  zero warnings and zero errors. Debug SYS SHA-256 is
  `9D1868FE48C44185096E8B0CF38D9C77BF017EDB4047B240D561E6AC2B08BDC5`;
  Release is
  `F3B07D710E41C38EF474996978A9F037CC84C312C79383185B4959731E816274`.
- Current focused counts are transaction 134/134, explicit WDM-v3 mapping
  74/74, synchronous SG/PnP/POWER 153/153, source contracts 69/69 and
  continuation 17/17. The complete Dry
  suite passes; default stress is DMA 5,000/5,000 plus INTEN 1,000/1,000 and
  expanded stress is DMA 50,000/50,000 plus INTEN 10,000/10,000.
- Physical bus idle remains unproved. No IRQ, DPC, mask, STOP, REMOVE or power
  event authorizes release after a possible GO. Such ownership remains
  `UnknownActive` and quarantined.
- The installed Codex CLI now supports exact noninteractive session resume.
  The one-shot mechanism pins UUID, CLI identity, prompt hash, worktree and
  authority, disables its task before launch and preserves failure evidence.
  It is mock-qualified only; no task was registered or session resumed.

## Batch 10 offline DMA safety

- The installed Batch 9 baseline remains unchanged. Batch 10 did not open a
  device, issue an IOCTL, load or install a driver, change PnP state, sign,
  reboot, acquire data or launch DMA.
- Independent x86, x64 and FPGA reviews found no physical bus-idle proof. IRQ
  completion, `IIMCL=0`, `MTTCTL=0`, INTEN masking and software rundown do not
  prove descriptor retirement, drained PCI transactions or safe mapping
  release. POWER remains a pass-through path and is an acquisition blocker.
- The development tree now blocks both legacy PFN-based MAM and MTT launches
  by default before DMA MMIO. It also rejects misaligned legacy descriptor
  storage/device addresses. The installed driver is not replaced by this code.
- [DMA architecture](dma-architecture.md) now separates verified source,
  disassembly, FPGA and hardware facts from hypotheses and defines the WDM-v3
  integration gates.
- The Batch 10 URI-only continuation limitation was superseded by the supported
  exact-session CLI path described in [Codex continuation](codex-continuation.md).

## Batch 9 runtime qualification

- The current Windows 10 Pro x64 build 19045 test environment boots from the
  only visible physical disk: GPT NVMe `HFM256GDHTNG-8510B`, serial
  `ACE4_2E00_9590_A2AA.`, unique ID `eui.ACE42E009590A2AA`. The owner states
  that production x86 resides on a physically separate disk with an independent
  bootloader; that disk was not visible from x64 and was not modified. The x64
  installation is explicitly expendable for this development phase.
- CrashControl is now `CrashDumpEnabled=2`, `AutoReboot=0`; the system-managed
  page file was preserved and allocated 8,192 MiB after the authorized reboot.
  Current-boot test signing remained enabled, Secure Boot remained disabled,
  and about 9.63 GiB remained free. No crash dump was produced.
- Exactly one non-DMA Driver Verifier boot targeted only
  `LecS65AcqDrv.sys` with mask `0x0002093B`: Special Pool, IRQL checking, pool
  tracking, I/O verification, deadlock detection, security checks,
  miscellaneous checks and DDI compliance. DMA verification and fault
  injection were absent. Runtime counters reached 4,609,185 successful of
  4,609,185 attempted allocations with zero failures; no bugcheck or target
  Verifier violation occurred. One-boot state cleared and both persistent and
  runtime Verifier state are now inactive.
- The frozen unsigned Batch 7 package was promoted without rebuilding and
  signed once with local test certificate
  `4296FA2E355613DF0D5CE6F24D0898E00B706472`. Signed candidate hashes are INF
  `C7F7D496A302FB53ACEC940A77F8A17F781F822EB5A34CEA11A4708B6385C3B6`,
  CAT `19E9358FB1346C8C40FE96D239E2000D0270559C54C04E6D3855CA710AB60B4B`,
  SYS `D4CFA707E4458D98B1CA91F4C6ADC1603E073752D3E18B77F457B1F2E294FC4A`,
  PDB `5F36EF5F238F65F17EBD22B4456523817B8A7549984304FFD317A39428A174D7`
  and manifest
  `C8283DF89C4EC3E9517A90B72F35A5BF48E102B0B3BF66D3C12455BE86A1201F`.
  Authenticode, local chain, catalog membership and SYS/PDB identity pass;
  Microsoft kernel-policy verification fails as expected for a local test
  certificate.
- The single installation published `oem102.inf`, version
  `0.2026.1022.1`. The loaded SYS matches the signed hash, the device remains
  problem-free, the service runs and all five interfaces are active. The
  installation capture completed but the old launcher falsely timed out while
  serializing about 100 MiB of already-persisted capture output. It was fixed
  to keep large streams in exclusive evidence files and return only a compact
  job result; elevated Windows PowerShell 5.1 mocks pass 31/31.
- The rebuilt and pinned x64 diagnostic executable has SHA-256
  `0567A21992E95FFBB8E08B24ED10DA1CB4339682CB6DD31CD42F740F99E955D2`.
  The new driver passed the bounded hardware matrix: R0 9/9 and R1 2/2.
  Expected trace size is `0x110`, register-list size is `0x2CAE`, PCI is
  `1570:0005`, observed BDF is 5:1.0, and both bounded START reads returned
  `0x00000002`.
- One captured PnP restart then completed without retry: one DebugView capture,
  zero install invocations and one PnPUtil restart. Forty-two `PNP_STATUS:`
  records show successful teardown and START, IRQ connection and five interface
  enables. Lower-stack query paths returned the known `0xC00000BB`; local
  START and final status were successful. Post-restart baseline passes, no
  target error event occurred, and DebugView/`Dbgv.sys` left no running
  component.
- Focused unchanged-source DMA qualification passes: process/file lifetime
  23/23, combined lifetime 19/19, mapping ownership 17/17, completion 39/39,
  deterministic interleavings 2/2, default DMA stress 5,000/5,000, INTEN
  49/49 plus 1,000/1,000, PnP publication 38/38 and source contracts 64/64.
  No real DMA or acquisition was executed. Physical DMA retirement, safe abort
  and final PCI-access ordering remain unproved; WDM-v3 DMA remains dormant.

## Build and software regression

- Development merge commit `cb5010a4712f25de7c56d23d0d7502683542058c`
  retains the Phase 2B-qualified driver/include trees plus the Phase 1, Phase
  2A and Phase 2B evidence.
- A clean isolated Windows worktree at Phase 2B commit
  `aba7ba35ab75cb3b1e20935806eb86376a790726` was validated on 2026-10-17
  with SDK/WDK 10.0.28000.0 and MSVC tools 14.41.34120. Its driver/include
  trees are identical to `cb5010a`. Debug x64 and Release x64 each built with
  0 warnings and 0 errors. The Debug SYS is
  104,960 bytes with SHA-256
  `803E3A0FA0040F644410030126F01780C503C10619B260B891143BFE46D57602`;
  the Release SYS is 76,288 bytes with SHA-256
  `B858D8E1F8228617138626AF6FBF3099D41E4D0C8F80ED56048886C58E16C0FE`.
  x64 `lecdiag.exe` and `lecwatch.exe` also built successfully.
- Both Debug and Release SYS files report AMD64 machine `0x8664`, native
  subsystem, entry point `DriverEntry`, and imports limited to `ntoskrnl.exe`
  and `HAL.dll`. `DriverEntry` is the PE entry point and is not required to be
  an export.
- The merge from the previously qualified `9c97e49c` tree changes only
  documentation and the offline five-interface source contract. `driver/` and
  `include/` are unchanged, so the public IOCTL ABI and runtime implementation
  did not change. The exact five-interface set, absence of live WDM v3 entry,
  irreversible `UnknownActive` handling, device-wide INTEN ownership and
  surprise-removal hardware gates all pass their merged-head contracts.
- The hardware-independent Dry regression covers source/ABI contracts, DMA
  descriptor layout, mapping ownership, the quarantined asynchronous SG bridge,
  the inactive synchronous v3 no-launch stage, the live PnP publication
  lifetime anchor, actual IRP/remove-lock forwarding helpers and live DMA
  completion-evidence transitions. See
  [regression testing](regression-testing.md) for the current counts.
- The package-workflow offline check on 2026-10-17 used
  `scripts/test-driver.ps1 -Mode Dry -SkipBuild`. Result: source/ABI and
  package-workflow contracts 52/52,
  layout 13/13, ownership 17/17,
  asynchronous SG 27/27, synchronous v3/PnP lifetime 149/149 and live PnP
  publication 38/38 plus IRP/remove-lock 8/8 and DMA completion 39/39;
  plus deterministic interleavings 2/2 and native INTEN checks 49/49;
  overall 394/394 PASS, with 5,000/5,000 DMA stress and 1,000/1,000 INTEN
  RMW stress iterations passing. Source contracts prevent recurrence of the
  Release manifest mismatch and require the exact five-interface compatibility
  set. An expanded run passed 50,000/50,000 DMA
  race iterations and 10,000/10,000 INTEN RMW iterations. The default and
  expanded runs therefore reproduce the established 66,000/66,000 stress
  comparison. Native C tests use `/W4 /WX`; these are software-only tests and
  do not execute kernel acquisition/rundown or prove physical DMA completion.
- Cross-worktree comparison confirms that current linker outputs are not
  bit-reproducible: PE timestamps, CodeView GUIDs and embedded absolute PDB
  paths differ even when the driver source and toolchain are unchanged. A
  runtime package must therefore be built once, hash-frozen and promoted as an
  immutable set; a later rebuild is a different artifact unless deterministic
  linking is separately implemented and qualified.
- Phase 2C now has one frozen, locally test-signed Release x64 candidate from
  clean workflow commit `5cc0d792` and the exact reviewed `cb5010a` driver and
  include trees. The elevated 64-bit Windows PowerShell 5.1 launcher completed
  once without retry, using SDK/WDK 10.0.28000.0, MSVC 14.41.34120,
  `DriverVer=10/17/2026,0.2026.1017.1` and approved certificate thumbprint
  `4296FA2E355613DF0D5CE6F24D0898E00B706472`. Both configurations and tools
  built, 394/394 functional checks and 66,000/66,000 stress iterations passed,
  and InfVerif, Inf2Cat, SYS/CAT Authenticode, local chain, catalog membership
  and signed SYS/PDB identity all verify. Frozen hashes are INF
  `C2355D1E6E78C7ECEE6D3A2BE23F64441C08667FDBF94569FBD49D6083670783`,
  CAT `C904CCDA2A7591435F8CFB79C6728D4A44229676CBA31E21EB1353264173C091`,
  signed SYS
  `F760E77BF4DF973379207F2130362E6E16A05FF17C3F4B81441CC0802B02F25D`,
  matching PDB
  `25B08D57D53C8584CF1076639599A03D112126A66131F7637218210E69B31774`
  and manifest
  `CB58D910A02EA02E982D986C6761EB844DE7D0A63CF36FFE2D0CE5268BF17CA9`.
  A hash-identical private backup contains all 53 candidate/evidence files.
  The single authorized first installation completed on 2026-10-18 with
  PnPUtil exit zero and published the candidate as `oem17.inf`. Passive checks
  find device `OK`, problem code zero, version `0.2026.1017.1`, a running
  service and the approved loaded-SYS hash. Independent Driver Store hashes
  match the frozen INF/CAT/SYS, and all five legacy interface classes each
  expose exactly one path for the target PCI function.
  See the
  canonical
  [package contract](driver-package-creation.md) and
  [installation preparation](phase-2c-installation-preparation.md).
- The frozen instrumented Release x64 package has
  `DriverVer=10/18/2026,0.2026.1018.1`, `PnpStatusDiagnostics=true`, signed SYS
  SHA-256
  `8E88F8A1CD60212FCCCB0CA9D894D76C6109A118E965041D02703BFAA8DB2D2A`
  and matching PDB SHA-256
  `980161BC328FFB5214B2FA76C03B59ADA22473446DA0AE3C77F970FE0B5202A3`.
  Its offline qualification passed 397/397 functional checks and
  66,000/66,000 stress iterations. The versioned Windows PowerShell 5.1
  launcher passed 18/18 elevated mock scenarios and source contracts 54/54.
- Kernel Runtime Qualification Batch 1 ran `InstallWithCapture` exactly once
  on 2026-10-19. Launcher, DebugView and PnPUtil exited zero; PnPUtil published
  `oem101.inf`. The active version is `0.2026.1018.1`, the device is `OK` with
  problem code zero, `LecS65AcqDrv` is running, the loaded SYS matches the
  frozen hash above, and each of the five legacy interface classes exposes
  exactly one target path. Driver Store INF/CAT/SYS hashes also match the
  frozen package. No DebugView process or temporary `DBGV` component remained.
- The 73,498-byte kernel log has SHA-256
  `D14DAC42D6CEBED65313DE8A265E10B80D52CB57A33C0F79A888F625257948A4`
  and contains 32 `PNP_STATUS:` records. New-driver lower START, local START,
  `IoConnectInterrupt`, all five interface-enable calls and final START all
  report success. Event 411 (`0x15` / `0xC00000BB`) occurred after the old
  driver completed REMOVE/unload and about 27 ms before the replacement
  driver's `DriverEntry`/AddDevice began. It is therefore a verified
  installation/PnP intermediate state rather than a status returned by the new
  driver's START, interrupt connection or interface publication. The exact
  Windows component that supplied the event status remains indeterminate.
  No target Code Integrity, SCM or System error occurred. See the
  [capture report](phase-2c-kernel-trace-capture.md) and
  [runtime qualification plan](kernel-runtime-qualification.md).
- Offline post-install contracts pass: source/ABI 54/54, PnP/remove-lock
  10/10, interface publication 38/38, DMA completion 39/39, interleavings 2/2,
  DMA stress 5,000/5,000, INTEN functional 49/49, INTEN stress 1,000/1,000 and
  DMA ownership 17/17. No reproducible source defect was found, so no driver
  source or signed package change was made. Device handles, IOCTLs, later PnP
  transitions, Verifier, reboot, XStream, acquisition and DMA remain separate
  gates. See the [IOCTL safety classification](ioctl-runtime-safety.md).
- Kernel Runtime Qualification Batch 2 established four passing R0 commands:
  build `1002`, debug stats version `1`, BAR lengths
  `0x200 / 0x40000 / 0x200`, and trace version `3`. Batch 2B then attempted the
  fifth command once. The corrected runner preserved the empty argument, but
  `lecdiag` rejected zero hex digits before `DeviceIoControl` and exited 2.
  Commands 6–9 and both R1 reads were not run. The exact interval contained no
  System, Kernel-PnP or Code Integrity event; the device, service, loaded SYS
  and five interfaces remained unchanged. `lecdiag` now accepts explicit
  zero-length raw input offline; rebuilt x64 SHA-256 is
  `ADD4A869C05DD85A55DD9308927D2AE946907F26C0D0054E46A54738441FB7BA`.
  Source/safety contracts pass 59/59 and the event/interface lifetime audit
  model passes 19/19. No driver source or installed image changed.
- Kernel Runtime Qualification Batch 2C proved the complete PowerShell 5.1 to
  native argument parser to IOCTL-buffer path with a mock Win32 boundary:
  all nine R0 command forms, both R1 command forms and five malformed-input
  cases passed 16/16 without opening the real device. The live gate then
  stopped before opening any device handle. A reboot outside this test had
  left `oem101.inf` selected but the device at problem code 52, the service
  stopped, all five interfaces disabled and the PCI location changed from the
  authorized 4:1.0 baseline to 5:1.0. Code Integrity event 3004 rejected the
  otherwise hash-identical signed SYS and Kernel-PnP event 219 recorded the
  failed load. R0-5 through R0-9 and both R1 reads were therefore **NOT RUN**.
  No retry, repair, PnP action or hardware request occurred. A subsequent
  elevated read-only audit established that the active EFI/BCD loader entry
  has no `testsigning` element. The unchanged locally test-signed image was
  rejected with `0xC0000428`; Secure Boot, VBS, HVCI and WDAC are not active
  blockers. The same stable device instance was enumerated at 5:1.0, so BDF is
  mutable topology evidence rather than device identity. See
  [Code 52 signing recovery](code52-signing-recovery.md).
- The passive Code 52 collector completed with evidence-manifest SHA-256
  `9544E8EDA2ED225404C112E6E4FBBF7DEAFF2A6960E1823422184E987A8464D8`.
  On 2026-10-21 the separately authorized single
  `bcdedit /set {current} testsigning on` change and one restart completed.
  Post-boot readback shows `testsigning Yes` on the same HFM EFI/BCD path. The
  stable device instance is `OK` at observed BDF 5:1.0, `oem101.inf` version
  `0.2026.1018.1` and its SYS hash are unchanged, `LecS65AcqDrv` is running,
  and all five interfaces are enabled. No new LeCroy Code Integrity, Kernel-PnP
  219 or SCM error occurred. R0-5 through R0-9 and R1 remain NOT RUN and need
  new explicit authorization.
- `scripts/test-runtime-baseline.ps1` gates future batches on the exact full
  hardware/instance identity and treats PCI location changes as separately
  acknowledged evidence. Its six Windows PowerShell 5.1 mock cases pass 6/6;
  the post-recovery real passive gate also passes. Interface enumeration now
  handles missing PnP properties and localized PnPUtil output fail-closed.
- The current offline Dry run passes 469/469 functional/model checks plus
  5,000/5,000 DMA and 1,000/1,000 INTEN stress iterations. This includes
  62/62 source/safety contracts and the new 22/22 process/file-object DMA
  lifetime model. No driver source changed, so no driver rebuild, signing or
  expanded stress rerun was warranted.
- Kernel Runtime Qualification Batch 2D revalidated the exact command chain
  16/16 with unchanged `lecdiag.exe` and process-runner identities. The single
  elevated live invocation then stopped in its passive preflight at
  `2026-10-21T16:45:04Z`: Windows reported VBS status `0` and security-service
  sentinel `{0}`, but the one-shot wrapper incorrectly treated every nonempty
  array as an active service. The device-command phase had not started and no
  attempt marker existed, so R0-5 through R0-9 and both R1 commands remain
  **NOT RUN**. No retry was made. Private evidence-manifest SHA-256 is
  `A41492D7CD65C20DE4CE0C72C3D40D643BC22EE8D30E9CD2BF8C7DAB9D1DF9FB`.
  A later passive snapshot passed with the unchanged device, service, SYS and
  five interfaces; no target event occurred in the test window. Its JSON
  SHA-256 is `08C05F481BBED834B8CEF857661267EA2F96FB3C343F39A1E748D155243422DA`
  and the supplemental evidence-manifest SHA-256 is
  `D459BA05A31B90EFF665D320EFA7A4C336593CC09A994F9AF15607DD2CB7BC90`.
- The Batch 2D offline follow-up again passes source/safety 62/62,
  process/file-object DMA lifetime 22/22, combined event/interface/DMA lifetime
  19/19, PnP IRP lifetime 10/10, PnP publication 38/38, DMA ownership 17/17,
  DMA completion 39/39, completion interleavings 2/2, DMA stress 5,000/5,000,
  INTEN functional 49/49 and INTEN stress 1,000/1,000. Source review still
  finds the per-close process cleanup gap, but the proposed per-process
  reference model is not yet safe enough to promote into the live driver.
  Interface activation and FDO-global event replacement remain intentional
  compatibility policies rather than verified defects; no driver source or
  public ABI changed.
- The next authorized R0/R1 completion attempt added a reusable, side-effect-free
  Device Guard predicate. Ten focused cases pass under both PowerShell 7 and
  Windows PowerShell 5.1, covering zero sentinels, empty/null/absent data,
  configured-only state, active HVCI/CI policy, unknown values and contradictory
  reports. The real host evaluates `Inactive` and allowed while preserving the
  raw CIM values. The single elevated live invocation still stopped before its
  first `lecdiag` call: Windows PowerShell 5.1 decoded the temporary UTF-8
  wrapper's non-ASCII previous-location literal as `GerÃ¤t`, so the otherwise
  passing stable-identity baseline required explicit location acknowledgement.
  There are zero device-command attempt markers; R0-5 through R0-9 and both R1
  reads remain **NOT RUN**, with no retry. A subsequent passive baseline passed
  with unchanged problem-zero device, running service, SYS hash, BDF 5:1.0 and
  five interfaces, and no target event appeared. Initial private manifest
  SHA-256 is `8995F1FFE864ADCE58244AD5A8710CD71852B4FA1EE6E79AA3E6116671E8AA99`;
  post-stop baseline SHA-256 is
  `55967F8633D61E66D8B89C91A883A6B831C0ED1D8C25C214FE03A5DF2B4D6780`;
  supplemental manifest SHA-256 is
  `AB9D0181B675FADEDB1B546498CAD4904AC1A0A3AE17044B98FD70E94000A48C`.
- Runtime Qualification Batch 2F replaced temporary wrappers with
  `scripts/invoke-runtime-ioctl-qualification.ps1`. Its exact Windows
  PowerShell 5.1 production flow passes 19/19 focused mock cases. The corrected
  passive preflight passed with zero device-command markers. In the one
  authorized runtime chain, R0-5 and R0-6 passed once. R0-7 also returned exit
  0 and the canonical four-byte value `0x00000110`, but the harness correctly
  stopped because it had copied the stale plan expectation `0x1A08`. R0-8,
  R0-9 and both R1 reads were not run. Source and canonical ABI evidence prove
  that `0x110` is the current trace-control descriptor size; the harness and
  mock are corrected offline. Post-stop passive state is unchanged: problem
  zero, `oem101.inf` version `0.2026.1018.1`, running service, expected SYS
  hash, five interfaces and no target event. A new explicit authorization is
  required for the remaining runtime commands.
- Runtime Qualification Batch 3 completed the low-risk runtime matrix without
  repeating R0-1 through R0-7. The permanent harness added an exact
  `Batch3Remaining` allowlist and passes 21/21 focused Windows PowerShell 5.1
  cases. R0-8 returned the canonical register-list size `0x2CAE`; R0-9
  completed the exact four-byte zero-delay request; the bounded PCI query
  returned `1570:0005` at observed BDF 5:1.0; and the dedicated and generic
  START reads both returned `0x00000002`. All four processes exited zero with
  no stderr, timeout, retry, health change or target event. The safe ABI
  runtime baseline is now 9/9 R0 plus 2/2 R1 PASS. The installed package,
  service, loaded SYS and five interfaces remain unchanged.
- The legacy ABI consistency audit now publishes canonical `0x110`, `0x10A`,
  43 and `0x2CAE` size constants, compiles driver/tool size assertions and
  binds the mock values through a source contract. Focused source contracts
  pass 63/63 and the lecdiag command chain passes 16/16.
- PR #26 is the runtime-evidence base; PR #27 and PR #28 are sibling stacks on
  that base. Merge PR #26 first, then integrate PR #27's driver change, then
  replay PR #28 and Batch 5 tooling/documentation. A direct local merge of the
  current PR #27 and PR #28 heads has real documentation conflicts in
  `docs/regression-testing.md` and `docs/status.md`; no shared branch was
  rebased, force-pushed or merged.
- Runtime Qualification Batch 5 added live stdout observability to the bounded
  process runner and separates collector health, capture initialization, raw
  file flush and confirmed kernel-message reception. Elevated Windows
  PowerShell 5.1 mocks pass 21/21 and source contracts pass 64/64. The single
  authorized real attempt captured 100,002 timestamped StorNVMe kernel records,
  but the first implementation accepted only unprefixed markers, so readiness
  failed closed. `PnpRestartInvocations=0`; no PnP transition or Event 411
  occurred. The timestamped-record predicate is corrected offline. Any real
  restart now requires a new explicit authorization.
- PR #26 has no repository-level merge conflict: its base commit is an ancestor
  of the head, the head is a strict descendant of the base, and a local
  `git merge-tree --write-tree` succeeds. The reported non-mergeable state is
  therefore not branch topology; GitHub's public page currently fails to load
  merge/check details, so a stale mergeability calculation or unmet hosted
  check/protection requirement remains the external explanation.

## DMA/PnP staging

- The active acquisition path still uses PFN-derived DMA addresses; its
  software completion attribution and rundown are now generation-checked.
  Adapter-mapped staging is not reachable from acquisition, IOCTL
  or live PnP paths. Live PnP reaches only the software lifetime-publication
  layer; it cannot start the adapter stage or create mappings.
- The synchronous v3 stage uses `GetScatterGatherListEx` with
  `DMA_SYNCHRONOUS_CALLBACK` and no execution callback. It has no launch API.
- No-launch mappings now have centralized adapter/PDO ownership, unique transfer
  contexts, explicit `FreeAdapterObject(DeallocateObject)` cleanup, STOP/drain
  rundown, token serialization, MDL/map-register validation and WR6k descriptor
  capacity derived from the actual common-buffer length. The owner has an
  explicit construct/init/stop/destroy lifecycle, so failed repeated init does
  not overwrite live mappings or reinitialize an active lock.
- An inactive `LECS65_DMA_PNP_STAGE` now owns one adapter context, one sync
  owner, parent-call rundown, START generations, STOP/SURPRISE/REMOVE states,
  ordered IRQ/DPC/timer software-quiescence flags and an authoritative atomic
  unknown-active latch. It is allocated only through a one-time factory;
  destruction requires empty stopped/removed state plus external unpublication
  and caller rundown. Blocked GetEx completion is retained after quarantine;
  notification after an irreversible no-launch release commit is reported as
  late and prevents all remaining cleanup.
  It prevents multiple contexts within one parent. AddDevice now publishes one
  separately allocated wrapper and parent per FDO/PDO, with its own PDO
  reference and two-level remove-lock/internal-user rundown. Clean REMOVE
  destroys it after unpublication; unknown-active legacy transfer ownership is
  rehomed into the wrapper so the parent, PDO, pinned MDLs and descriptors can
  remain retained beyond FDO deletion. This is restart-only containment, not
  production recovery.
- Duplicate publication and legacy-transfer retention are now rejected by
  explicit ownership state. Unknown-active handling closes admission before
  parent notification, and transfer ownership commits to the independent
  retained list before that notification can fail. Production IRP forwarding
  is software-tested for synchronous/pending/error/power completion and exact
  remove-lock release.
- Live legacy DMA completion now records explicit 64-bit generations and
  `NeverLaunched`, transient `Arming`, `DeviceActive`, `CompletionObserved`,
  `IdleProved`, `UnknownActive` and `Quarantined` evidence states. IIMCL/GO and
  post-GO active publication run under ISR exclusion. A pre-GO ISR poisons the
  transfer rather than satisfying it; a fast post-GO IRQ is processed after
  publication. The ISR cannot infer idle, an old recorded generation cannot
  signal a later transfer, a stale consumer cannot clear current evidence, and
  a DPC holds the completion lock while touching the selected event. A queued
  MAM request rechecks terminal DMA failure after serialization and before
  MMIO.
- Successful legacy acquisition behavior remains unchanged: a matching
  physical IRQ produces `CompletionObserved`, not `IdleProved`. Later release
  of its PFN-based resources therefore still depends on an unverified hardware
  IRQ-to-final-memory-access ordering premise. WDM mapping release remains
  forbidden on that evidence alone.
- Launched cleanup now fails closed on interrupt-mask failure before
  deselection; duplicate IRQs cannot republish consumed completion evidence.
  Busy transfer selection cannot reset the current tracker. See the
  [normal-success audit](dma-lifetime-and-timeout.md#normal-success-cleanup-audit-and-implementation-boundary)
  for compatibility limits and future live-WDM prerequisites.
- The final PR #10 integration review found one additional gap: surprise
  removal's unavailable latch did not gate ISR or HWInt DPC MMIO. It is now a
  resident interlocked LONG predicate checked before both hardware branches.
  Native tests cover latch/writer ordering and irreversible admission closure;
  source guards cover the ISR/DPC call sites. The predicate cannot cancel work
  already past its check, and does not replace disconnect/flush/drain or prove
  absent-device safety for all other raw MMIO.
  Deterministic native tests demonstrate that an already
  in-flight marker publisher/consumer can return TRUE after uncertainty wins;
  that result is not release authority. Serialized owner and event lifetime
  locking remain prerequisites. Integrated kernel scheduling remains
  unqualified. Device-wide INTEN control now serializes full writes, RMW,
  physical reads and admission closure, including already admitted writers.
  Generic controls must preserve acquisition bit 0; only acquisition may
  enable/clear it. Quarantine permits only the existing owner clear-bit-0
  and PnP zero-mask exceptions. Surprise-unavailable blocks even those and
  physical reads. Native helper tests use MMIO/lock doubles; hardware mask
  acceptance and initial/reset shadow agreement remain unverified. See the
  [INTEN access inventory](dma-lifetime-and-timeout.md#device-wide-inten-ownership).
- PR #10 is merged into the development branch at `69ad853`. All added source
  files are present exactly once in the kernel project, Debug and Release use
  the same x64 WDK toolset and manifest policy, and no live PnP, acquisition or
  IOCTL caller can enter the staged WDM v3 mapping path. The source-backed
  lifetime matrix, legacy DEVICE_BUSY compatibility classification and
  remaining decision gates are in [DMA lifetime](dma-lifetime-and-timeout.md).
  Research PR #9 at `6bff97f` remains separate; no research merge or live WDM
  activation occurred. The merged source is offline-qualified, not deployment
  qualified. Follow the [kernel-runtime qualification plan](kernel-runtime-qualification.md)
  only under its independently authorized gates.
- ISR serialization does not prove that a physically pending untagged source
  originated after GO; hardware IRQ provenance and final PCI transaction
  ordering remain unverified.
- Unknown-active hardware DMA remains quarantined. No software test establishes
  physical WR6k bus-idle, safe removal of an active mapping or complete real PnP
  teardown.
- Batch 13 offline preparation adds a machine-readable side-effect allowlist,
  exact-source contracts and a one-shot `CFDC2124`/`CFDC2138`/`CFDC2128`
  diagnostic. The reviewed Batch 12 driver/include trees remain unchanged;
  the default production branch contains no reachable MMIO or GO operation in
  the selected no-launch sequence. The one authorized package attempt built
  both configurations and passed the complete Dry and expanded stress suites,
  then failed closed before staging or signing because the workflow expected
  the obsolete crash-dump result `13/13` instead of the current `14/14`.
  The predicate and its compatibility contract are corrected offline. No
  Batch 13 package exists, the signing authorization is consumed, and the
  installed `oem102.inf` baseline remains unchanged. Runtime qualification is
  not claimed.

## Hardware status

- Runtime Qualification Batch 6 completed one authorized captured PnP restart
  with no retry. The launcher invoked DebugView once and PnPUtil once; it did
  not install a package. The restart completed with exit code zero. The trace
  records a complete REMOVE/unload/re-enumeration/START sequence, five
  successful interface disables and enables, IRQ disconnect/reconnect, and
  successful final REMOVE and START statuses. The installed `oem101.inf`
  package, version `0.2026.1018.1`, loaded SYS hash
  `8E88F8A1CD60212FCCCB0CA9D894D76C6109A118E965041D02703BFAA8DB2D2A`,
  service, problem-free device state and five interfaces remained unchanged.
- Five observed `STATUS_NOT_SUPPORTED` completions are directly attributed to
  the lower stack for query-only PnP requests. No local START,
  interrupt-connection, interface-publication or final returned status failed.
  Event 411 did not recur. This corroborates the earlier Event 411 as an
  installation intermediate, but does not identify its internal Windows
  producer. No physical DMA-idle proof was obtained.
- The launcher path passes 31/31 elevated Windows PowerShell 5.1 mocks and
  64/64 source contracts. The exact reviewed DMA-fixed driver tree is now the
  installed Batch 9 candidate; its bounded non-DMA runtime result is summarized
  at the top of this document.
- The established real-PCI safe ABI baseline remains 9/9 PASS and the last
  established hardware regression milestone remains 11/11 PASS.
