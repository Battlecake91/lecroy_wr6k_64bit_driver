# Prototype recovery implementation status

## Latest owner result: historical baseline recovered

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

The sections below are historical recovery evidence, not current execution
instructions or an authorization to resume the failed recovery branch.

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

Current step: mapping and lifetime source integration staged; focused
host CI passed on 0ea8e039. Both exact-WDK builds passed without reported
warnings on f6be21b. QUERY/CANCEL parent coupling is now staged; the new
source still requires a build. Explicit DMA API qualification decision
is pending.
The default launch gate is closed; do not install.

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

## Patch 2: file-owner lifetime and DPC pointer ownership

September CLOSE used the current process and freed registrations even
when another file object owned by that process remained open. The
existing November file-context implementation is adapted to this tree.
CREATE associates its file object with the creator, retaining a process
object reference; CLOSE retires inactive registrations only on the last
associated file object, regardless of CLOSE's executing process.
REMOVE drains file associations after remove-lock rundown.
Registration requires the current process to match the file creator;
this prevents a duplicated handle from creating registrations with no
matching owner lifetime. Other token lookups retain September's process
namespace. Registration publication no longer dereferences the transfer
after dropping TransferMutex.

DmaCompletionLock serializes the DPC's CurrentTransfer dereference/event
signal with transfer pointer publication/clear. TransferMutex remains
the selection/retirement serialization boundary. Normal register writes,
IRQ acknowledgement and protocol responses are unchanged; this pointer
lock alone does NOT qualify stale completion interrupts.

Static source integration only; no build, installation or live action.
Open: exact duplicated-handle compatibility, CLEANUP vs CLOSE policy,
full completion generation/IRQ attribution, unknown-active retention,
INTEN/power/surprise removal coordination, safe mapping and cache
visibility. Do not install this intermediate source. Rollback reference:
cffc7a1ffa1da5ae28c472b6006bccb29479a78a.

## Patch 3: completion ownership and synchronized INTEN

Reuses DmaCompletion.c/.h, InterruptControl.c and the existing
Batch 37 select/arm/launch/deselect helpers. Integrates the completion
tracker into the September MAM and MTT paths without changing normal
configuration values, response shape or interrupt acknowledgement.
DMA bit ownership and shared INTEN updates use synchronized masked
operations; direct INTEN read/write uses that same owner. Failed MAM
transfer does not report completed bytes. The normal four-byte success
response and eight-byte MTT response are preserved. Hardware
unavailability and unknown-active admission are latched; in-flight
legacy control/MMIO exclusion and power transitions remain open.

Uncertain transfer retention is an intermediate source-only measure:
do not unlock/free its descriptor or source pages, even on REMOVE.
The existing WDM publication/adapter ownership group is still required;
there is no independent physical idle proof or production recovery.
No historical PFN DMA installation, launch or test is authorized.
The November completion tracker does not establish hardware identity
of a late interrupt or DMA cache/bounce-buffer visibility.

Static anchor checks only; no compilation or host tests yet.
Next: integrate the previously selected WDM mapping/publication group,
replace PFN registration/launch dependencies, review MTT bounds and
cache visibility, and complete PnP/power and lock-order audit.
Rollback reference: 55f58f2d4d2383fb334ab884773faa046f392e05.

## Patch 4a: source and offline-test imports

Imported the selected Batch 37 mapping/publication dependency group by
exact Git blob identity, including DmaExperimentGate as a structural/test
policy dependency. Imported applicable host C test sources and mocks.
These sources are not yet listed in the project or connected to runtime;
no alternate mapping backends imported. Default launch gate stays closed.
Tests are not yet executed. Next: wire the mapping boundary, remove PFN
construction, and integrate publication with START/STOP/REMOVE. No live
or installation authorization.

## Patch 4b: WDM mapping boundary (offline / launch closed)

Replaces registration-time PFN descriptor allocation with MDL-only
registration and the existing WDM synchronous mapping/publication
dependency group. The existing September MAM setup and MTT operation
bodies, with patch 3 completion guards, are extracted as callbacks to
LecDmaPnpExecuteLegacyTransfer. The only SGTA source is the common-buffer
logical address; original data extent, DWORD count and success response
shape are retained. No alternative DMA path or PFN fallback remains.
Default DmaTransaction launch gate remains closed, so this source is
not a working acquisition driver yet and must not be installed.
The existing qualified 0x400/0x80 WDM MTT shape remains the only
admitted shape pending evidence for 0x180 and bounds; this is an open
compatibility gap, not a new specification.

AddDevice/START/STOP/SURPRISE/REMOVE wire the existing publication
owner. Unknown-active transfers are retained by publication before
FDO removal. A failed map may retain resources despite no token; flag
that condition and prevent another owner clearing a busy transaction.
No guessed flush or change in DMA direction. The documented
GetScatterGatherListEx/FreeAdapterObject synchronous release pairing
does not establish complete cache/bounce-buffer copyback semantics;
see recovery ledger section 6. This remains a qualification blocker.

Static source integration only. No live test, launch, sign or install.
Power/query transition coupling, in-flight MMIO surprise exclusion,
failure paths and offline builds/tests require further review.

## Offline validation entry point

Imported existing host-test wrappers and provided one hardware-independent
runner: tests/dry/run-prototype-recovery-offline.ps1. HostOnly runs the C
mock/unit tests; the default also builds Debug and Release using the
existing exact WDK 10.0.28000.0. Neither path signs, installs, opens the
PCI device or changes boot settings. Only the default closed launch gate
is built. Test results remain pending.

## Host validation result and next build gate

GitHub Actions run [46330421483](https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46330421483)
completed successfully on `0ea8e0391ad3f97bb1062c2ebb8efd010c7c452b` (Windows Server 2022,
2026-11-30). All seven imported host-test script groups passed. Reported
counts include descriptor layout 13/13, DMA completion 39/39,
interleavings 2/2, concurrent completion stress 5000/5000, first-MAM gate
21/21, synchronous SG/PnP 165/165, publication lifetime 38/38 and PnP IRP
lifetime 10/10. The transaction/default-gate and interrupt-control tests
also completed successfully as part of those groups. These are mock/host
results for individual components; they do not exercise the integrated
kernel dispatch, real DMA or oscilloscope behavior.

The existing driver project pins WDK 10.0.28000.0 and toolset v143. The
host CI does not contain a verified equivalent WDK environment. Use the
prepared offline runner with -BuildOnly on the existing Windows build
host to obtain exact-toolchain Debug/Release build results and SYS hashes
without repeating the host tests. No signing, installation, driver load,
registry, boot configuration or hardware access. Build result pending.
The driver sources remain identical to the successful host-test commit;
only runner/docs are changed here. Keep all live launch/admission gates
closed. Remaining qualification blockers: data visibility, historical
MTT 0x180 and hardware bounds, power/query and surprise-removal rundown,
and exact September package provenance.

## Exact WDK build checkpoint (owner output, 2026-11-30)

Source `09524e4a3915a89c2ec3f2133b0d5377641978a5`, WDK 10.0.28000.0, MSBuild
17.14.60+43b635718. All 15 C translation units compiled in both
configurations. Debug linked successfully, with two LNK4075 warnings
(incremental linking and Edit and Continue ignored). Unsigned Debug SYS
SHA-256: `875131FA79BDD6027CC482CECC912AB52B664E6525CD11A340F9CFCDA67BEA92`.
Release failed at link with LNK1295 (/MANIFEST incompatible with /DRIVER).
No Release SYS is qualified.

The September project inherited GenerateManifest in Release. Restore
only the configuration properties already present in the November
reference project: GenerateManifest=false in Release, LinkIncremental=false
at configuration level for both, and DebugInformationFormat=ProgramDatabase
in Debug. No C/header changes or launch-gate modifications. Retest both
configurations; results of the corrected build are pending. No signing,
installation or hardware action.

## Corrected exact-WDK build result (owner output, 2026-11-30)

Source `f6be21b4582f7bbcd06963db831ac1c95729f56e`, WDK 10.0.28000.0, MSBuild
17.14.60+43b635718. Debug and Release x64 both compiled and linked all
15 translation units without reported warnings or errors. The manifest
failure and both previous linker warnings are resolved.

Unsigned SYS SHA-256:
- Debug: `A5645DFFAE1DDD4217DFC57351C9779621029769EAF06897F6A9EDCC2CB3425B`
- Release: `FA9FE4FAA60A0220F7FA46B3D0D08B21C618CC3AA09F5197418F7BBEA6BB9459`

The owner output reports OFFLINE BUILDS: PASS (NOT FOR INSTALLATION).
These are closed-launch-gate binaries, not functional acceptance evidence.
No hardware run or installation is authorized. The C/header source is
unchanged from the passing host CI.

### Remaining DMA API qualification

Microsoft's Version 3 DMA Operations Interface and FlushAdapterBuffersEx
references explicitly distinguish cache invalidation after device-to-memory
DMA from freeing map registers. The synchronous GetScatterGatherListEx
reference specifies FreeAdapterObject for release but does not explicitly
state that this release performs cache invalidation/copyback; the flush
routine requires a valid previously allocated MapRegisterBase, which the
GetEx interface does not return separately. Do not guess that parameter,
assume a free implies flush, or apply the v1/v2 PutScatterGatherList API to
an Ex mapping. This is an unresolved API contract, not proof of a waveform
regression. If this cannot be resolved on the existing path, obtain owner
review of a narrowly scoped reuse of the already existing explicit
MapTransferEx/FlushAdapterBuffersEx implementation; do not introduce a
third DMA architecture or silently replace the approved mapping path.

References:
- https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/version-3-of-the-dma-operations-interface
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pflush_adapter_buffers_ex
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pget_scatter_gather_list_ex

MTT 0x180 evidence, surprise-removal/power coordination and the historical
installed-binary identity remain unresolved as previously recorded.

## Patch 5: PnP query/cancel coupling and qualification findings

Specific defect: the recovery QUERY/CANCEL branches closed only FDO IOCTL
admission, not the WDM parent gate, and reopened admission on lower-stack
status alone. Adapt the November reference's existing publication
reference and BeginQuery/CancelQuery calls to the recovery Device.c.
After drain, close parent admission before forwarding QUERY; only reopen
when the parent snapshot is Started+D0, admission open, no pending query
and no unknown-active state. CANCEL after a rejected local QUERY retains
lower-stack status and does not cancel an absent parent query. Failed
parent acquisition is fail-closed. PnP outside these cases and the entire
normal acquisition path are unchanged. The parent primitives have existing
host tests, but the modified live dispatch is not directly covered by them.
No build or installation of this patch yet. Rollback: `0dd19bbfe87aae2e28cacc04e8cff279dfb75af8`.
Power transition synchronization and in-flight surprise removal still
require separate review; this is not a suspend/resume implementation.

MTT evidence: Batch 37 docs/ioctl-map.md lines 3536–3588 summarize two
complete original traces (279 and 286 calls), all opcode 0x51, 1024-byte
registrations, one launch value 0x0180 in each trace, successful responses.
The recovered 0x160DC checks (launch_value << 3) >= transfer_data_bytes;
0x171DE uses independent IIMTC and MTTRGO values. The exact FPGA launch
unit is not known from host code (same document lines 2502–2516). Thus
0x0180 is an evidenced compatibility requirement, not proof that the
board will remain within the mapped extent under all conditions. Retain
current 0x80 gate pending extent/termination review; no synthetic replay,
request rewriting to 0x80 or arbitrary length expansion. Raw traces have
not been reopened in this review; evidence is the checked-in summary.

### Recorded alternative: explicit WDM map/flush boundary (deferred by owner)

The selected GetEx path has no documented MapRegisterBase output; its
FreeAdapterObject documentation covers resource release, not the required
post-device-to-memory cache/data visibility guarantee. The Microsoft
FlushAdapterBuffersEx contract requires the original map-register handle.
CPU cache coherence on x64 alone cannot establish absence of bounce or
adapter buffering. No source evidence identifies this as the relay or
waveform regression cause.

The already existing, excluded DmaV3Transfer.c/.h in Batch 37 implements
GetDmaTransferInfo, AllocateAdapterChannelEx, MapTransferEx, explicit
FlushAdapterBuffersEx and FreeAdapterObject using the real handle.
It is a NO-LAUNCH implementation only; it cannot simply be enabled as a
live replacement. Proposed bounded correction, for owner approval:
reuse the explicit DDI allocation/mapping/flush implementation inside
one existing persistent WDM owner, replacing only the GetEx/retirement
boundary; retain DmaPnpPublication, DmaPnpStage ownership/rundown,
DmaTransaction, DmaLayout, DmaCompletion and the September IOCTL, setup,
IRQ and response semantics. Do not ship two competing mapping paths.
Review actual DDI IRQL and lock contracts, failure/partial-map cleanup,
map-register budget, persistent ownership and cancellation, and the
normal-completion versus independent-idle distinction. Retire only after
qualified normal completion and successful flush; retain on uncertain
GO or failed flush. Do not assume the existing no-launch release helper
is valid after GO. Add mock tests of ordering and failed-flush retention;
rebuild both configurations with gates closed. A board-idle/normal
completion contract is still required; no software state or flush call
can prove it independently. Do not broaden admission or perform live
validation without fresh owner authorization. No architecture change
is made by this patch.

## Functional restoration priority (owner clarification, 2026-11-30)

First establish a functioning real oscilloscope baseline; defer the proposed
mapping-backend replacement and nonessential changes. Freeze source at
`8e60f841590edca0c822aa16a527c0d13b6cc14f` for candidate review. No C/header/project changes in this
priority record. The launch gate is still closed, and a physical test
requires explicit scope-specific authorization and preflight.

Microsoft documents synchronous GetScatterGatherListEx plus
FreeAdapterObject as a supported allocation/release pair for bus-master
DMA. This is evidence for retaining the selected path, not proof of
post-transfer data visibility or physical idle. FlushAdapterBuffersEx
remarks still require correct transferred-data visibility and describe an
original map-register handle. Review this ambiguity as a narrowly bounded
qualification issue; do not implement the proposed alternative merely
because it exists. Preserve safe mapping, exact mapped extent, normal
completion/retirement and uncertain-active retention. The historical 0x180
variant is an evidenced compatibility risk, not authority to expand the
hardware transfer bounds. Resume and forced removal tests are deferred.

First milestone: normal cold-start XStream startup, known single-channel
signal waveform, stable repeated acquisition and expected control/relay
behavior. Record PASS/FAIL/NOT TESTED on the actual candidate; stop on
unexpected relays, waveform corruption, errors or uncertain DMA. Only
then extend the functional matrix and consider optional modifications.
The actual run parameters and safe finite admission must be reviewed
before producing an installable candidate. No active test is authorized
by this clarification; no gate was opened.

References: Microsoft GetScatterGatherListEx, FreeAdapterObject and
FlushAdapterBuffersEx DDI documentation already linked above; the
FreeAdapterObject reference is
https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pfree_adapter_object.

Host CI on the frozen source: [46332517788](https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46332517788) PASS. This does not validate integrated PnP or real acquisition.

## First functional candidate preparation (owner approved, 2026-11-30)

The owner approved preparation of the first bounded functional candidate.
No backend replacement, protocol change or optional feature work. The
existing November shared MAM/MTT admission callback is reused in the
recovery wrapper. The same per-FDO maximum of 100000 admissions is retained,
not increased; it is a ceiling, not a requested transfer count. The
standard Debug/Release builds still have GO disabled. Explicit
LecRecoveryCandidate=true is a separate output tree; enabled builds require
a positive finite ceiling no greater than that prior bound. No reset or
separate MTT allowance. The offline runner -BuildOnly -Candidate compiles
one Debug candidate, prints its hash, and does not sign/install/load it.
At the final GO boundary, serialize admission closure and surprise
invalidation using the existing InterruptControlLock -> ISR order.
This closes the specific late-GO race, not all in-flight MMIO races.
Normal MAM/MTT setup, data extent, descriptor encoding, IRQ acknowledgement
and response format are unchanged. Existing GetEx backend retained; no
new flush or guessed map-register handle. MTT 0x180 remains unsupported
pending its safe extent/termination review.

Candidate build and hardware qualification are distinct. No installation
or device test is authorized by this commit. Before a live run: establish
normal completion/retirement and data-visibility basis for the exact
selected DMA DDI path; verify cold-start device/driver/preflight status,
review test scope and known signal, preserve rollback and capture evidence.
Do not infer physical idle from a software counter. Resume and forced
removal are out of scope. No active hardware commands have been issued.
Rollback: `7e261c9727d00e0966748f4294685cd72aa369c9`. Existing host CI covers the reused finite gate, not
its new kernel integration; candidate WDK build result below.

## Functional candidate build checkpoint (owner output, 2026-11-30)

Exact source: `66ef99a3c2c88d35801d641bec88b2e8418dfa0e`, WDK 10.0.28000.0, MSBuild
17.14.60+43b635718. The opt-in bounded Debug x64 candidate compiled all
15 translation units and linked without reported warnings/errors.
Unsigned SYS SHA-256:
`A7EA86D1654AC124FF40E49591B2918128F4B8B6FFC815129A86CFA42C749B48`.
The owner output explicitly ends OFFLINE BUILDS: PASS (NOT FOR INSTALLATION).
Host CI [46333688081](https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46333688081) also passed.
No new code changes; freeze the compiled candidate.

Next checkpoint is read-only verification of current installed package,
service, SYS identity, candidate hash, XStream process state, boot and
Verifier settings, before any separate installation authorization. The
current candidate output path differs from the old September packaging
scripts' expected x64/Debug path; do not use those scripts to rebuild or
install this candidate implicitly. Preserve the existing package for
rollback. The GetEx data visibility/normal retirement contract remains
open; a build or finite launch budget does not establish that contract.
No install, active device request, launch or setting change in this record.

## Read-only preflight (owner output, 2026-11-30)

Candidate source 66ef99a3c2c88d35801d641bec88b2e8418dfa0e and unsigned
SYS SHA-256 A7EA86D1654AC124FF40E49591B2918128F4B8B6FFC815129A86CFA42C749B48
match the recorded build. Installed S65 package oem113.inf, version
0.2026.1129.4, service LecS65AcqDrv Running/OK; on-disk SYS SHA-256
E674683582D202D2362AC28F5B79400A95FEE449EA98FCD4EC07958B6A0ADB76 matches
Batch 37. No XStream-named process returned. Existing testsigning Yes;
Verifier querysettings flags 0x00000000, no configured drivers. No changes
made. This passes the requested read-only checks, not DMA idle proof or
full installation/physical qualification. Rollback package export and
verification still pending; Batch 37 is an operational rollback package,
not a functionally accepted baseline.

GetScatterGatherListEx/FreeAdapterObject documentation was rechecked:
the synchronous bus-master allocation/release pairing is explicitly
supported. FlushAdapterBuffersEx documentation separately describes
required data visibility and a previously allocated map-register handle.
Version-3 interface documentation states KeFlushIoBuffers is a no-op on
x86/x64; this does not resolve adapter buffering. Do not claim a proven
flush defect or a proven safe retirement on this basis. The existing
candidate remains frozen, no installation or physical launch yet.

## Package preparation checkpoint (2026-11-30)

The owner reported the rollback export directory, but not the actual
export success and file hashes. Verify the exported INF/CAT/SYS and exact
SYS hash against the recorded Batch 37 on-disk image before treating it
as a usable rollback. Batch 37 is not a source or functional baseline.
Prepare an isolated unsigned copy of the already built recovery SYS and
source INF, without rebuilding or invoking the old install scripts.
Signing, version selection and installation remain separate authorization
boundaries. Do not copy certificates or change trust/boot settings.

Historical normal completion evidence is documented in the experimental
reference [dma-lifetime-and-timeout.md](https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/blob/5fe3c025044cf42d5b8a042510d45dc5a430b2bd/docs/dma-lifetime-and-timeout.md#current-normal-completion-boundary):
Batch 23 one matching hardware completion, release and unregister, and
subsequent repeated historical acquisitions. This supports preserving the
matching normal-completion contract and retaining uncertain outcomes;
it does not prove physical PCI drain or adapter-buffer visibility. The
Microsoft GetScatterGatherListEx documentation supports its synchronous
bus-master release pair, but the post-transfer data visibility ambiguity
remains. No new implementation or active hardware authorization follows
from this review. The exact compiled candidate remains unchanged.

## Verified rollback and unsigned package (owner output, 2026-11-30)

Rollback export contains one INF, CAT and SYS. SHA-256:
- INF: D3BF7CF1487A53DF5F2673A98B86ED35A67E4D569BA204BB71810990D4AC7574
- CAT: 36033BCC6100BBA216FE3F66FE23601E98C637DBFB3B442DB7B26DC0CFA40B9F
- SYS: E674683582D202D2362AC28F5B79400A95FEE449EA98FCD4EC07958B6A0ADB76

SYS matches the installed Batch 37 image; BACKUP: PASS. This verifies
file presence and byte identity, not a tested rollback or signature chain.
The unsigned recovery staging directory contains exactly the copied
candidate INF and SYS, with reported SHA-256:
- INF: D03C43CAE73E82E2F99496D5A4FD7199996AE0E3020FC4077C2D0832D7F41E63
- SYS: A7EA86D1654AC124FF40E49591B2918128F4B8B6FFC815129A86CFA42C749B48

CANDIDATE: PASS; PACKAGE PREPARATION: PASS. No rebuild, signing,
installation, device access or hardware launch. Next package-only step:
identify the existing test certificate and review explicit DriverVer
and signing authorization. No private key export or trust change.
The DMA data-visibility qualification blocker remains unchanged.

## Signing prerequisites inventory (owner output, 2026-11-30)

Two currently valid LocalMachine/My code-signing certificates with private
key associations were reported: the September test certificate and the
October Phase2C test certificate. Select by exact thumbprint only after
matching the prior package signer and obtaining explicit key-use approval.
Certificate details remain in local evidence; no key or certificate export.
WDK 10.0.28000.0 x64 SignTool and x86 Inf2Cat are present. InfVerif was
not returned by the recursive inventory of that version's bin directory;
this does not establish absence from the entire host. Locate the tool
before package validation, or explicitly record a tooling blocker.
The staged INF retains DriverVer=09/25/2026,0.1.0.0. Proposed package
identity is 11/30/2026,0.2026.1130.1, pending owner approval and package
ranking verification. Do not edit the frozen source or overwrite the
unsigned staging copy. No signing or installation performed. Existing
DMA data-visibility qualification remains open.

## Signing identity verified (owner output, 2026-11-30)

The exported rollback SYS and CAT both report Valid Authenticode status
and the same existing October Phase2C test certificate. This identifies
the intended signer for the recovery package without a new certificate
or trust-store change. It is local test trust evidence, not production
kernel-policy certification. The x64 InfVerif 10.0.28000.0 is installed
under Windows Kits/10/Tools/10.0.28000.0/x64, rather than bin. The required
SignTool, Inf2Cat and InfVerif inventory is therefore complete. No package
bytes changed. Proposed DriverVer 11/30/2026,0.2026.1130.1 and explicit
private-key use authorization remain pending. Installation and real DMA
qualification are separate and remain pending.

## Owner signing authorization (2026-11-30)

Owner explicitly approved package-only signing of the existing 66ef99a
Debug candidate, using the previously verified October Phase2C test
certificate and DriverVer=11/30/2026,0.2026.1130.1. Use the existing unsigned
INF/SYS hashes as input identities and a new isolated output directory.
Reuse the reviewed package workflow's InfVerif /v, SHA256 SYS signing,
Inf2Cat /os:10_X64, CAT signing, final INF validation, Authenticode and
catalog-membership verification. No rebuild, certificate/trust changes,
installation, device restart or hardware access. Preserve the unsigned
source and rollback export. Signed package output and hashes are pending.
This approval is not installation or live DMA authorization. The open
DMA completion/data visibility qualification is unchanged.

## Signed recovery package result (owner output, 2026-11-30)

Package-only signing completed successfully for source
66ef99a3c2c88d35801d641bec88b2e8418dfa0e and approved DriverVer
11/30/2026,0.2026.1130.1. InfVerif passed before and after catalog
creation. Inf2Cat reported no errors or warnings. SYS and CAT signing,
SignTool /pa verification, SYS catalog membership and Authenticode
signer matching all passed. SYS hash remained unchanged after catalog
creation. No timestamp; local Phase2C test trust, not production signing.
Final whole-file SHA-256 (Get-FileHash, not Authenticode image digest):
- CAT: 89C0D4C05BC1422DB73C7B8D8B3605B6F65098A07D3D076D8D75C49DF4809153
- INF: 507904A99F6F826D1FAC278D5DB83682A1A746F942E863F144A360B79B3B4645
- SYS: 0D5F1BE0E20708F4EA3A2F1E559A0C1D5B90738DAB325C62F672D4F2A83EE5F2

SIGNED PACKAGE: PASS (NOT INSTALLED). No source changes, rebuild,
installation or hardware access. Preserve the signed package and prior
rollback package. The normal completion and DMA data visibility review
is still unresolved; successful packaging cannot close that blocker.
No physical launch is authorized by signing approval.

## Final DMA DDI review before functional installation (2026-11-30)

Rechecked Microsoft GetScatterGatherListEx, FreeAdapterObject,
FlushAdapterBuffersEx and Version 3 of the DMA Operations Interface.
The current synchronous no-callback GetEx/FreeAdapterObject pair is
explicitly documented. FreeAdapterObject's remarks specify resource
release but do not state a flush/copyback guarantee. FlushAdapterBuffersEx
explicitly describes post-transfer visibility, including SG Ex transfers,
and requires the original map-register handle. GetEx has no such output.
KeFlushIoBuffers is a no-op on x86/x64 in the v3 contract, so adding it
would not resolve adapter-buffer visibility.

New comparison: Microsoft's public KMDF implementation at
`b6191d9543441329154da32f7ab9bdd97228dd3c`, src/framework/kmdf/inc/private/fxdmatransactionscattergather.hpp
(lines 145–164 and 184–200, blob ffbdbe75aca759345eadb4903b0d98836bbc86f5)
uses GetScatterGatherListEx with a real execution callback and later
PutScatterGatherList. The matching .cpp TransferCompleted (lines 468–482,
blob 2960c31a0249dd0b32ea118f5b9cd3b5b44298ca) releases through that wrapper.
This supports a framework-specific callback path, not mixing Put with our
synchronous no-callback allocation. Microsoft Using Scatter/Gather DMA
explicitly documents buffer flushing by Put for the non-Ex contract.
References:
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pget_scatter_gather_list_ex
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pfree_adapter_object
- https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nc-wdm-pflush_adapter_buffers_ex
- https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/version-3-of-the-dma-operations-interface
- https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/using-scatter-gather-dma
- https://github.com/microsoft/Windows-Driver-Frameworks/blob/b6191d9543441329154da32f7ab9bdd97228dd3c/src/framework/kmdf/inc/private/fxdmatransactionscattergather.hpp#L145-L200

Disposition: no further generic packaging checks or duplicate document
searches. Prior normal-path hardware evidence supports matching IRQ/DPC
retirement in ordinary operation but does not independently establish
adapter-buffer visibility or all PCI retirement conditions. The signed
66ef99a package remains an immutable build checkpoint, not an authorized
live candidate. The owner previously deferred the explicit mapping/flush
replacement until functional recovery unless a necessary correction
arises. The review did not establish the needed visibility guarantee for
the current path. A narrow owner decision is now required: approve reuse
of the existing DmaV3Transfer mapping/flush boundary as the necessary
correction, or supply authoritative platform-specific evidence for the
current no-callback GetEx data-visibility contract. No speculative register
changes, gate expansion, implicit installation or other architecture work.
No code or signed package changes in this review.

## Owner-reported device recognition regression (2026-11-30)

Owner reports that XStream no longer recognizes the scope. Treat this as
an immediate functional regression and suspend further development and
optional DMA work. Actual installed package, on-disk SYS identity, PnP
status, service state and failure location at the time of this report
are not yet known. The last confirmed state was a signed but uninstalled
recovery candidate and the previously installed Batch 37 package. Do not
attribute the new symptom to a particular binary without evidence.
First obtain a read-only device/service/package snapshot and determine
whether recognition fails at PCI/PnP, driver startup or XStream. No new
build, package modification, installation or hardware command is
performed or authorized by this report.

## Recognition regression: installed identity confirmed (2026-11-30)

Owner's read-only snapshot confirms the PCI S65 device is present with
PnP OK/CM_PROB_NONE, oem113.inf version 0.2026.1129.4, LecS65AcqDrv
Running/OK exit code 0, and on-disk SYS SHA-256
E674683582D202D2362AC28F5B79400A95FEE449EA98FCD4EC07958B6A0ADB76.
This is the old Batch 37 package, not the signed September-based recovery
candidate. The filtered System events contain only XStream power scheme
notifications, not a reported PnP or service startup failure. XStream
recognition failure remains owner-reported; its precise cause is unknown.
The recovery candidate has not been installed or physically tested.
A stale/exhausted or closed DMA admission state on the old driver is a
possible explanation, not established by this snapshot. No new code,
package installation or device command follows from this observation.

## Reboot observation (owner report, 2026-11-30)

After a Windows restart the owner reports that the old driver again
exhibits the original unwanted relay switching. The preceding snapshot
identified Batch 37; the reboot observation is not a new binary hash
measurement. Device recognition appears restored but is not independently
verified. Do not continue acquisition on this rejected functional baseline.
No further Batch 37 experiments. The signed September-based candidate
remains uninstalled in the last confirmed state. Prioritize a bounded
functional recovery path; retain the open DMA visibility/retirement
qualification and do not claim a live test has passed.

## Bounded DMA correction decision (2026-11-30)

Source recheck: DmaSyncStage.c LecSgSyncFreeStage (lines 126–134) uses
FreeAdapterObject; allocation (401–408) uses synchronous GetEx with no
callback. DmaAdapterStage.c requests v3 bus-master SG, 32-bit addresses.
DmaPnpStage.c normal completion (569–582) retires and releases the owner.
Microsoft's FlushAdapterBuffersEx documentation explicitly requires data
visibility after SG DMA and the previously allocated map-register handle.
FreeAdapterObject documents resource release, not explicit cache flush.
The existing experimental DmaV3Transfer.c/.h at 5fe3c025 contain an explicit
map-register owner but are no-launch-only and cannot simply be enabled.

Recommended narrow correction, awaiting owner scope approval: reuse the
explicit documented v3 allocation/map/flush API within the existing
DmaSyncStage ownership boundary; preserve PnP publication, descriptor
encoder, transaction/generation checks, IRQ semantics, abnormal quarantine,
existing finite admission ceiling and all legacy acquisition/MMIO sequences.
Keep the genuine map-register handle and transfer extent until matching
normal completion, require successful flush before releasing mapping and
reporting success; preserve/quarantine on uncertain completion or flush
failure. Do not treat flush as proof of hardware idle. No separate parallel
live backend, no MTT extent changes, no feature work. Review exact error
paths and ownership before compiling. One focused regression for mapping
and flush failure, one candidate build/signing cycle, then separately
approved known-signal physical acceptance; no unrelated dry-test work.
Signed 66ef99a remains immutable. No new code or hardware action performed
under generic continuation. No demonstrated cache defect or proof of
all PCI retirement conditions; no further duplicate DDI research planned.

## Explicit mapping/flush correction (owner approved, 2026-11-30)

Owner approved the narrow correction specified at 26ba28b1. Within the
existing DmaSyncStage owner, replace GetEx with GetDmaTransferInfo,
AllocateAdapterChannelEx and MapTransferEx; keep the actual returned map
register handle and mapped extent with the caller-owned nonpaged SG list.
Require FlushAdapterBuffersEx on every successful map before release.
A failed flush retains the stage, PDO, locked pages and adapter, latches
quarantine, closes admission through the existing parent and propagates
failure rather than reporting completion. Normal transaction retirement
now follows successful owner release. No changes to acquisition, FPGA,
register sequences, IOCTL, descriptor layout or admission ceiling. Update
existing host mock to exercise the exact DDIs and flush-failure retention.
Source review and CI pending, no hardware action or installation. Prior
signed 66ef99a preserved; rollback source 26ba28b1. No claim of independent
physical PCI drain proof or waveform qualification.

First CI [46425457368](https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46425457368)
failed at host compilation only: C4018 signed/unsigned comparison in the
new list-buffer extent guard (DmaSyncStage.c:64), treated as error by /WX.
Corrected the offset type to ULONG; added an explicit once-only flush
assertion to existing no-launch release case. No hardware run.

Corrected source `dcba13202c268b01c572900015a241ab78a8fc12`: host CI
[46425705540](https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46425705540) PASS.
SG SYNC V3 167/167, including flush-once and failed-flush retention/status;
PnP publication 38/38 and PnP IRP lifetime 10/10. The full existing host
suite completed. No WDK kernel build or physical evidence yet. Next:
compile the bounded Debug candidate on the existing WDK host, preserve the
prior signed 66ef99a package and prepare only the new candidate package.
Do not repeat verified rollback/certificate inventory unless it changes.
No device access or installation authorization in this result.

## Explicit mapping candidate WDK build (owner output, 2026-11-30)

Exact build commit `54d6433ea95d17dbb639c2a413c57dbebd3198e3` (documentation-only child of dcba1320).
MSBuild 17.14.60+43b635718, pinned WDK 10.0.28000.0, bounded Debug x64
candidate. All 15 translation units compiled and linked without reported
warnings/errors. Unsigned SYS SHA-256:
`B0904B751C64AA3A8E81160C3BFE2626A74BADCC5449435D8AF839C2B3FCEC82`.
OFFLINE BUILDS: PASS (NOT FOR INSTALLATION). Preserve the previous signed
66ef99a package and verified rollback. Propose new package identity
11/30/2026,0.2026.1130.2 with the same existing local test signer; previous
key-use approval named the old candidate and version, so obtain explicit
approval for this new package. No repeated inventory or rebuild required.
No device access. Normal matching completion remains the historical
compatibility boundary, not independent proof of physical PCI drain.
Physical function and safe installation remain unqualified.

Owner explicitly approved package-only signing of the corrected candidate
built at 54d6433e, version 0.2026.1130.2, using the existing Phase2C local
test certificate (thumbprint 4296FA2E355613DF0D5CE6F24D0898E00B706472).
Reuse the verified unchanged INF template and existing WDK tools. Sign
in a new directory, verify catalog membership and signer, record final
whole-file hashes. Preserve the old signed candidate and rollback. This
approval does not authorize installation or hardware execution.

## Explicit mapping candidate signed package (owner output, 2026-11-30)

Package-only signing and verification PASS for build source 54d6433e,
DriverVer=11/30/2026,0.2026.1130.2. InfVerif before/after catalog creation,
Inf2Cat (no errors/warnings), SYS/CAT SignTool /pa, SYS catalog membership,
Authenticode signer identity and unchanged signed SYS after catalog
creation all passed. Existing Phase2C test signer, no timestamp.
Final whole-file SHA-256 (Get-FileHash):
- CAT: AF3B0FF457BA4863F756DEED0A704A0E8BCAB9F5FCD165D85AE2DE51AC2AEBB3
- INF: 97DA8B8F3C688073F1A872F2A140C0D702705040DFD2482FABE684C41223F4D9
- SYS: 874BD24D609EACC9E7EDF611702521ACCAB27EE32E6B7914A3497E638CDAC314

SIGNED PACKAGE: PASS (NOT INSTALLED). Package preparation is complete.
No further optional source changes or repetitive packaging checks.
Next milestone is separately authorized bounded physical acceptance.
The explicit map/flush DDI contract is implemented; independent physical
PCI drain proof is not established by signing, builds or host tests.
Retain the previous packages. The rejected Batch 37 is not a functional
fallback. No install or hardware execution authorization in signing approval.

## First bounded physical recovery acceptance (owner approval, 2026-11-30)

Owner explicitly approved installation and a limited real functional test
of signed 54d6433e package, version 0.2026.1130.2 (exact final hashes above).
Scope: one normal PnPUtil installation, Windows restart, read-only identity
and PnP/service verification, then one short ordinary XStream session with
known signal and basic channel controls. No arbitrary register writes,
synthetic IOCTL replay, Verifier enablement, gate expansion or forced PnP
transitions. Start from a fresh boot with XStream closed and no intervening
acquisition on rejected Batch 37. Verify package hashes, existing test
signing and Verifier inactivity, expected previous device/package and
service state; record native PnPUtil result. No automatic retry or rollback.
After restart confirm selected INF/version, installed SYS hash and device
status before opening XStream. Record known stimulus amplitude/frequency,
probe attenuation and displayed waveform/settings; stop on unexpected
relay cycling, failed recognition, error, corruption or instability. The
finite admission ceiling is unchanged. Normal matching completion is a
historically observed compatibility boundary, not independent proof of
all PCI writes drained. The test is not a production safety qualification.
Approval is limited to this session and does not authorize further tests
or package changes. No installation or hardware result has been observed
at the time of this entry.

## First installation identity check failed (owner output, 2026-11-30)

Post-installation verification reports PCI device OK/CM_PROB_NONE,
oem113.inf version 0.2026.1129.4, service Running/OK, System32 SYS hash
E674683582D202D2362AC28F5B79400A95FEE449EA98FCD4EC07958B6A0ADB76.
The selected package and on-disk binary remain Batch 37. Recovery version
0.2026.1130.2 has not been verified installed. The preceding PnPUtil
installation output is not supplied; whether installation was attempted,
blocked by preflight, staged only, or rejected by ranking is unknown.
Inspect Driver Store, device driver candidates and SetupAPI installation
records before any further installation action. Do not retry blindly,
remove existing packages, open XStream or change source. No physical
qualification result for the recovery binary.

## Driver Store diagnosis (owner output, 2026-11-30)

DISM inventory and PnPUtil matching driver list contain neither recovery
version 0.2026.1130.1 nor 0.2026.1130.2. Batch 37 oem113.inf remains best
ranked/installed (00FF0000); older matching packages share that rank.
The supplied filtered SetupAPI excerpt shows the successful November 29
Batch 37 installation and November 30 backup exports, not a recovery
package import. The exact original installation invocation/result is
still missing. The evidence establishes absence from the store, not a
ranking rejection or a specific preflight failure. Isolate package
registration with a normal PnPUtil /add-driver without /install, preserve
raw output, and capture BCD/Verifier readbacks without changing settings.
Do not delete packages, force selection, start XStream or repeat a live
installation until the staging result and preflight are understood.
No code or binary changes.

## Recovery package staged successfully (owner output, 2026-11-30)

PnPUtil /add-driver without /install succeeded, exit code 0, published
name oem114.inf. DISM confirms version 0.2026.1130.2, dated November 30.
Current BCD reports testsigning Yes. Driver Verifier settings show flags
0x00000000 and no selected drivers; live /query explicitly reports no
drivers currently verified. No changes to security settings. Staging is
not device binding. The initial failed identity check is not attributable
to ranking or candidate execution; the original installation output is
still absent. Proceed with the already owner-authorized normal PnPUtil
installation of this exact signed package, XStream closed, no forced
selection or package removal. Verify binding and SYS identity after restart
before any bounded GUI acceptance. No source or binary changes.

## Device binding returned 259 (owner output, 2026-11-30)

Normal PnPUtil /add-driver /install recognized the already staged oem114.inf,
reported the device driver up to date, and returned 259. Microsoft documents
ERROR_NO_MORE_ITEMS as no matching device or a better/newer selected driver:
https://learn.microsoft.com/en-us/windows-hardware/drivers/devtest/pnputil-return-values
The post-command device identity was not printed because the script stopped.
Read the actual selected INF/version, both driver nodes and their ranks,
and the latest SetupAPI install section; compare the two INF model and
DriverVer directives. No further install retry or forced driver selection
before the cause is established. No security setting or source changes.

## Recovery device binding confirmed (owner output, 2026-11-30)

CIM and PnPUtil now report oem114.inf, version 0.2026.1130.2, selected
and installed; rank 00FF0000 equals the old oem113.inf rank, which is
outranked by the newer date/version. SetupAPI records installation of
best driver oem114.inf at 16:54:23, file queue success, device configuration
and verified PnP restart at 16:54:24, Core Device Install exit 0. A second
install invocation at 16:55:57 found oem114.inf already selected/installed,
explaining the reported 259 (no update necessary). No ranking rejection.
No further installation is needed. The supplied INF comparison shows the
DriverVer change and an extra blank line on the old side. Still require
one Windows restart as previously authorized and the existing read-only
postboot identity check (SYS SHA-256, PnP, service) before the bounded
XStream functional acceptance. Device binding is not waveform evidence.
No source or binary changes; no additional hardware transition requested
beyond the previously authorized Windows restart and limited test.

## Post-restart recovery identity confirmed (owner output, 2026-11-30)

PCI LeCroy S65 reports OK / CM_PROB_NONE; selected oem114.inf version
0.2026.1130.2; LecS65AcqDrv Running / OK. System32 driver whole-file SHA-256
874BD24D609EACC9E7EDF611702521ACCAB27EE32E6B7914A3497E638CDAC314 matches
exactly the signed 54d6433e recovery candidate. Installation identity PASS.
Proceed with the previously authorized short ordinary XStream acceptance
only. Device recognition, known-signal correctness, channel controls and
relay behavior are still unverified; stop on regression. No further
installation, source changes or optional qualification before this test.

## First real recovery acceptance FAILED (owner screenshot, 2026-11-30)

Confirmed installed candidate oem114.inf 0.2026.1130.2 (build 54d6433e).
XStream fatal error at 17:19:21, source CAAcqDescBuilder::Init, summary
"FAILED to Initialize Memory! NumSeg: 300", description "Timebase Descriptor".
Local minidump LecMiniDump151.dmp reported by XStream. No successful waveform
or channel/relay qualification. This is a startup regression; stop live
acceptance, do not restart instrument for repeated trials or modify source
on speculation. Root cause not established: memory registration, mapping,
ABI and earlier initialization failures must be distinguished. Compare
September functional source and current candidate at the actual failing
call path, using existing private logs/dump if needed. No public raw dump,
no further feature work. First priority is recovery of previously working
startup, not additional dry-test milestones.

## Owner-directed exact September restoration (2026-11-30)

After failed 0.2026.1130.2 startup, owner expressly orders restoration of
the unchanged September driver before any further code changes, with
functional acceptance exclusively by owner. Historical canonical evidence
at 27fcb8c5, docs/cfdc2194-status-latch-investigation.md, identifies
installed oem99.inf, version 0.2026.930.23, build query 1002, and owner's
September 30 practical no-malfunction report. November 30 Driver Store
inventory confirms oem99.inf survives. Exact historical SYS SHA-256 and
source-to-binary provenance not established. Restore the existing package
using the normal device-specific manual driver selection workflow, no
package deletion or rebuild, no security-setting changes. Keep failed
recovery branch frozen, preserve packages. Source restoration branch
restore/september-20260930 uses exact historical source tree with docs-only
freeze rules. Owner PASS pending. Known historical PFN-based mapping is
not a production safety guarantee.

Owner requested command-only restoration instead of Device Manager steps.
Use Microsoft's documented UpdateDriverForPlugAndPlayDevicesW with
INSTALLFLAG_FORCE (1) for the exact existing PCI hardware ID and exported
oem99.inf version 0.2026.930.23. This deliberately selects the older
package without deleting others or altering signature policy. Check
identity before restart, then compare installed version and whole-file
SYS hash to the exported package after restart. No source changes. The
historical DMA limitations remain; functional acceptance is exclusively
by the owner. Reference:
https://learn.microsoft.com/en-us/windows/win32/api/newdev/nf-newdev-updatedriverforplugandplaydevicesw

## Restored historical package also fails startup (owner output, 2026-11-30)

Owner confirms selected oem99.inf, 0.2026.930.23. Exported September
package and System32 SYS whole-file SHA-256 both equal
24FD50347927FAD214007B6D52D4C32104CAB517E4BBA8937DEC3CC099F916A5.
This establishes exact restoration of the surviving Driver Store package,
not independently archived September source-to-binary provenance.
XStream screenshot at 21:02:29 reports CAAcqDescBuilder::Init,
FAILED to Initialize Memory! NumSeg: 40, Timebase Descriptor,
LecMiniDump152.dmp. Earlier recovery candidate had the same failure
site with NumSeg 300 (dump 151). Owner functional FAIL; freeze remains.
Preserve both dumps locally. Investigate changed host/application state
and actual failing memory initialization path using passive evidence.
The differing segment count does not prove a specific cause. No code,
configuration or security changes, repeated startup or new package build.

Read-only source review of original Acquisition.c (27fcb8c5, lines
149–245) confirms descriptor table and user source page physical addresses
above 4 GiB are rejected with STATUS_NOT_SUPPORTED and distinct trace
messages. Ioctl.c CFDC2124 registration logs actual status and byte count.
This is a possible September-specific failure path, not established by
the fatal dialog and not necessarily the same cause as the new candidate.
Do not change RAM/BCD settings based on this hypothesis. Inspect existing
local logs and both minidumps without restarting XStream; retain private
artifacts locally. No new code or system configuration changes.

Owner log inventory confirms both crash dumps survive (151: 898530 bytes;
152: 957427 bytes). HWError.mauiLog (8883900 bytes), system.mauiLog
(101112 bytes), BootTime.txt and other MAUI logs were updated at the
September startup failure. Initial text filter excluded .mauiLog files;
its empty output therefore does not rule out relevant errors. Next read
existing log format, recent error records and boot timing; do not launch
XStream, modify settings, or publish private dumps or raw logs. No new
root cause established. Owner-only acceptance freeze remains in force.

## Owner recollection of oem108.inf checked (2026-11-30)

Owner recalls that oem108.inf may have been the functional baseline.
Historical records on 5fe3c025 (docs/kernel-runtime-qualification.md and
docs/handoffs/batch-29-xstream-rpc-capture.md) identify it as 0.2026.1030.2,
installed November 4, source/workflow manifest 414f18e6c4f8072b05e7d60d8ef2a5c1218ada42,
SYS SHA-256 2F0F53A707C6B658FF28FAFC4A8904E7EEB5F7B2E9D2BC414A2382A859C68653.
November 5 passive R0 9/9 and R1 2/2 did not run XStream. November 6
XStream COM Acquisition lookup failed with 0x800706BA; retained kernel
trace shows one completed MAM transfer of 3072 bytes and 33 subsequent
requests denied before GO by the FDO-local limit of one. Old status
propagation incorrectly reported success for those denials. This package
is not an established sustained acquisition baseline. A separately
owner-observed successful manual session has not been located; do not
claim the recollection is disproved for every possible session, but do
not silently promote this package or reinstall it. Remain on restored
September package with owner-only functional gate. No source changes.

## Owner-directed alternative historical package restoration

Owner explicitly requests restoration of existing oem108.inf, version
0.2026.1030.2, despite the documented single-MAM-admission limitation.
Use the unchanged historical package, verify its exported INF/CAT/SYS
against the archived manifest hashes, and select it through the documented
Windows driver installation API for the exact PCI hardware ID. Preserve
all existing packages, signature policy and September source tree.
No code change, build, re-signing or admission-limit change. Reboot after
successful selection and verify installed identity. This is a rollback
selection, not a functional PASS or authorization for extended acquisition.
The owner-only functional baseline gate remains closed.

October rollback attempt: owner reports export PASS and all three archived
INF/CAT/SYS SHA-256 checks PASS. UpdateDriverForPlugAndPlayDevicesW returned
success (the script reached the subsequent CIM check), but CIM still
reported oem99.inf 0.2026.930.23. The script threw before recording the
API rebootRequired output or invoking Restart-Computer. Thus immediate
binding is not confirmed, and a pending reboot is possible, not proven.
Complete the already intended Windows restart once with XStream closed;
verify selected INF/version, System32 SYS hash, device and service state.
Do not repeat the API call or delete packages before postboot evidence.
No code changes; owner-only functional gate remains closed.

October rollback post-restart identity PASS (owner output): oem108.inf,
0.2026.1030.2, System32 SYS SHA-256
2F0F53A707C6B658FF28FAFC4A8904E7EEB5F7B2E9D2BC414A2382A859C68653,
PCI status OK / CM_PROB_NONE. The on-disk binary matches the archived
historical package exactly. No further installation required. No functional
acceptance yet; the known one-MAM-admission limitation remains. Await
owner's observation of ordinary startup; no extended acquisition test,
source changes, or new build. Owner-only functional gate stays closed.

## Restored October package startup FAILED; original x86 comparison

Owner screenshot at 2026-11-30 21:55:36 reports CAAcqDescBuilder::Init,
FAILED to Initialize Memory! NumSeg: 40, Timebase Descriptor, dump 154,
with the restored exact oem108.inf package. Same reported failure site and
segment count as restored oem99.inf, while recovery candidate had 300.
Neither historical x64 package currently passes startup. This does not
establish a common root cause or hardware damage. Owner plans to boot the
original 32-bit system to compare ordinary instrument operation. Recommend
full shutdown/power-off before switching systems, no firmware or EEPROM
changes, no further x64 package changes. Compare against known x86 behavior
and settings. Owner-only functional acceptance freeze remains in force.

## Original x86 comparison: owner report

Owner reports that 32-bit Windows still works after switching to the
original system. The precise scope of XStream startup, waveform accuracy,
controls and relay behavior has not yet been individually reported. Do not
infer a complete hardware acceptance matrix from this short report.
If ordinary x86 acquisition is confirmed working, a permanent shared
acquisition hardware failure becomes less likely; compare the x86 and
x64 host/application configuration and existing x64 startup failure evidence.
The three failed x64 packages have the same reported failure site but a
common root cause remains unproven. No driver implementation changes,
configuration resets or further installation. Owner-only functional gate
remains closed for x64.

## Local Codex historical evidence report (owner supplied)

Codex independently identifies oem99.inf 0.2026.930.23 as the strongest
recorded owner-positive x64 baseline, with no later documented practical
PASS. Its local repository search found a September Debug package with
the same DriverVer but SYS SHA-256
4EB0BA4165F38D7FB9C539A2A0ACA060647D47BBBF3293DA99A7CFB5F583B687,
INF C271BBA926667BEB378FDE39AA226CEAA4680AF5A21519A5F26E3A814E7C0E16,
CAT DD2941EA62DB3CAD0F0FB447DE5C8B390A142C46895EB9A7FA0035462BB8CF18.
The exported oem99 SYS hash is instead
24FD50347927FAD214007B6D52D4C32104CAB517E4BBA8937DEC3CC099F916A5.
This establishes differing whole-file identity, not different executable
code: compare PE section hashes, signatures and historical provenance
read-only before selecting any candidate. oem100 remains unqualified.
Codex did not inspect the actual XStream logs/dumps due to workspace
scope, nor establish host configuration changes. Do not circumvent that
scope; owner can inspect files directly or explicitly grant permitted
read access. No installs, source modifications or new builds. Owner-only
functional freeze remains in force.

## Correction to Codex package identification

The second owner-supplied Codex report corrects the first report: the
archived x64/Debug/package INF actually declares DriverVer
09/29/2026,0.2026.930.54, corresponding to oem100.inf, not oem99.inf
0.2026.930.23. The two whole-file SYS hashes therefore represent different
package versions, not an established same-version discrepancy. Archived
package B SYS size 67448 bytes; valid historical test signer thumbprint
DBB8F215BE00ACA1D6F7D258773DBE8748387D90. Package A was not accessible to
Codex; no PE comparison was performed. Owner may explicitly provide copies
of the two packages and selected existing XStream logs/dumps in a permitted
local workspace, keeping evidence private and outside tracked repository
files. No installation or source change. Owner-only gate remains closed.

## Local A/B package and XStream evidence (owner-supplied Codex report)

Package A oem99.inf 0.2026.930.23: SYS 66424 bytes, SHA-256
24FD50347927FAD214007B6D52D4C32104CAB517E4BBA8937DEC3CC099F916A5;
INF 7D3FEFE46B9377183FE7786FC1BCB778FE57F8056A8DB53E2E6E02103FB98204;
CAT 26D538FAD4FAC1184846E1BF70DB821A60ACCD9BC52E902E03A74489382B751F.
SYS timestamp 2026-09-30 00:23:31 local. Package B oem100.inf
0.2026.930.54: SYS 67448 bytes, previously recorded hashes confirmed,
SYS timestamp 00:54:39 local. INF comparison shows DriverVer difference.
No PE section comparison, matched PDB, or cryptographic original-build
provenance established. Historical owner-positive report remains strongest
for A. system.mauiLog includes NumSeg 40 and 300, Segment/Timebase
Descriptor failures and Data Transfer Failed entries (3072/21504 bytes);
ordering and actual failing status not established. Dumps 151/152/154
exist but no debugger stack or exception analysis was performed. No
conclusion of common underlying cause. Next read-only work: extract
chronological log context and compare PE sections with built-in PowerShell;
check current host memory/BCD against any actual historical record. The
reviewed November kernel qualification docs report approximately 8 GiB
RAM, not proof of September memory configuration. No RAM/BCD changes,
new XStream launch, code, build or driver installation. Owner-only gate
remains closed.

## PE comparison and earlier MAUI failure evidence (2026-11-30)

Owner PowerShell output confirms both PE machines 0x8664, entry RVA 0x1000,
SizeOfImage 0x15000. A/B .text virtual sizes 48422/48806 and raw sizes
48640/49152; raw SHA-256 respectively
6B65817F51E0EBFB525D176ADB0B97E7268C3C95F747D5F7EA490A6E9ED503F9 and
E4FBA13C18B9340C97325E372F971C63FC10D9A443C7A7B831F47C4104675EEF.
.rdata, .pdata, INIT, .reloc also differ; .data and .msvcjmc raw hashes
match. These are distinct executable images, not merely different signatures;
semantic differences and source-to-binary mapping remain unproven.
MAUI system log contains an October 1 18:01:27.861 local timestamp at
text-extraction line 68, preceded by ArmBoard previous acquisition not
stopped and followed by SystemDSO started and NumSeg 40 Timebase Descriptor
failure/dump129. Exact failure timestamp and active INF not yet known;
plain text extraction of binary MAUI records is not a date decoder.
Repeated mismatch reports 650069/610074 with 21504-byte requests precede
NumSeg 40 failures/dumps132-142; dump154 also follows mismatch reports
200072/200065 with 21504-byte requests. Dump145/146/148 have transfer
failure reports before Segment Descriptor failures. These are application
reported counts, not proven DMA byte counts, status or hardware corruption.
Some descriptor failures lack preceding transfer errors in retained context.
Current RAM: two 4 GiB DDR3-1600 DIMMs, 8260684 KiB visible, 4205668 KiB
free. BCD current entry shows testsigning Yes, no explicit truncatememory
or removememory. September configuration remains unknown. No causal proof
of above-4-GiB registration rejection. Next correlate retained dump file
metadata with historical SetupAPI install sections; no installation, boot
configuration change, live test or source changes. Owner functional gate
remains closed.

## SetupAPI and dump inventory chronology correction (2026-11-30)

Owner-supplied filtered SetupAPI history and dump file metadata establish
successful installation selections (local time): oem99.inf 2026-09-30
00:23:34.706, oem100.inf 2026-09-30 00:54:41.181, oem17.inf version
0.2026.1017.1 on 2026-10-18 16:38:08.657, oem101 on October 19,
oem102 October 23, oem103 October 24, oem104 October 26, oem105/106
October 29, oem107 October 30 09:13:44.687, oem108 November 4 23:24:57.651.
No intervening acquisition driver installation selection appears between
September 30 and October 18 in the supplied filtered records. This does
not independently prove continuously loaded binary or instrument use.
Dumps124-128 were created September 30 23:55:16-31, after oem100 selection;
actual error content not inspected. Dump129 was created October 30
10:07:52 (last write 10:07:53), NOT October 1. The preceding October 1
MAUI timestamp was a separate record; the earlier temporal inference is
superseded. No retained dump dated October 1-29 in supplied inventory.
Dump129 correlates with the first documented oem107 XStream trial; dumps
131-142 November 6 22:40:47-22:41:03 correlate with oem108 trial and known
single-admission/status propagation issue. No-dump intervals are not
functional PASS. Phase 1 baseline records oem100 installed/running in
October and matches archived package B hash; historical successful START
record missing. Positive September owner report refers to oem99, not
cryptographically tied to the exact binary at manual-test instant.
oem100 is the latest September package and remains a distinct candidate
not yet restored in this recovery. Preserve both packages; propose any
further restoration only for explicit owner decision, no code changes,
new build, or automatic testing. Owner-only gate remains closed.

## Owner-directed oem100 rollback: initial PnPUtil attempt

Owner authorized restoring the unchanged oem100.inf package. Codex reports
all three historical package hashes match, PnPUtil reports already present
as oem100.inf and exits 1. Post-attempt binding remains oem108.inf
0.2026.1030.2 with matching historical SYS hash; device OK, service running.
No reboot, deletion, build, source or security configuration change.
Restoration remains incomplete. Use the same documented standard Windows
UpdateDriverForPlugAndPlayDevicesW INSTALLFLAG_FORCE selection mechanism
as the successful oem108 rollback, subject to normal permissions and exact
hardware ID/package validation. Reboot after API success even if immediate
CIM metadata still shows previous package; verify exact identity postboot.
No automated XStream test. Owner-only functional gate remains closed.

## oem100 rollback: insufficient Windows privileges

Codex reports all three target package hashes match, exactly one matching
PCI device OK/CM_PROB_NONE, XStream closed. Standard Windows forced driver
selection API returned FALSE, Win32 error 5 (access denied), rebootRequired
FALSE. Active package remains oem108.inf 0.2026.1030.2. No reboot, package
deletion, source/build/security/system configuration changes or XStream
launch. Owner may authorize the ordinary Windows administrator operation
through normal UAC and applicable tool permissions. Do not circumvent
sandbox or approval restrictions. Restoration incomplete; functional gate
remains closed.

## oem100 rollback: CLI unavailable

Owner reports codex command is not recognized in PowerShell and running
Codex as administrator did not resolve the problem. CLI availability and
actual Codex process privileges are not established. No new installation
result. Proposed owner-executed ordinary elevated PowerShell invocation
of the same Windows package-selection API, with exact package hashes,
single matching present device and closed XStream prechecks, followed by
manual reboot only on API success and postboot identity verification.
No change to signing, security policy, tool permissions or driver source.
Functional gate remains closed.

## Owner discovery: historical RAM configuration differs from current host

Owner reports that the confirmed working historical x64 driver configurations
used only 2 GiB installed RAM; RAM was subsequently increased to 8 GiB.
This fills a previously missing environmental variable and materially
strengthens the physical-address-width hypothesis. Current 8 GiB inventory
was independently reported in the earlier PowerShell output. Historical
source LecBuildDescriptorTable explicitly rejects physical descriptor table
pages and transfer buffer address ranges above 4 GiB. A 2 GiB host normally
avoids such allocations, unlike the current 8 GiB host. The owner report does
not yet establish an exact failure threshold at 2 GiB, a signed-address bug,
the actual failing allocation/NTSTATUS, or the causal mechanism for every
later package. Record physical addresses, DMA logical addresses, and virtual
addresses as distinct concepts. Do not equate 32-bit Windows with a guarantee
of every DMA address being below 4 GiB.

Priority is now to restore the known-good historical RAM configuration and
exact historical package, subject to owner approval and ordinary safe hardware
handling, and obtain an owner practical PASS before any source development.
Do not change BCD, signing, or firmware on speculation. No additional driver
installation or source/build changes performed by this documentation update.
A later RAM-capacity comparison requires explicit owner approval; eventual
32-bit DMA-compatible mapping is a development topic only after functional
baseline recovery. Current oem100 rollback completion and current x64 functional
result have not yet been reported. Owner-only gate remains closed.
