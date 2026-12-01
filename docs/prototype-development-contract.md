# Prototype-first development contract

## Current owner-accepted functional reference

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

## Historical owner-mandated September restoration freeze (2026-11-30)

The preceding current-reference section supersedes the package selection
and unmet functional gate in this historical section. Other constraints remain.

This decision supersedes all earlier recovery implementation plans, including
the ban on restoring the historical package for baseline verification.
The owner explicitly requires restoring the existing September package
(oem99.inf, 0.2026.930.23) unchanged and testing it himself before any
further driver source modification. The original source reference is
27fcb8c50ed7fb6a8dedc82800ffe382da17f689. No code change, refactoring,
DMA substitution, build, re-signing or CI milestone may stand in for this
restoration. Only the owner's explicit practical functional confirmation
establishes the baseline. Even after confirmation, each subsequent patch
requires a concrete scope and owner authorization; do not combine changes
before the owner has accepted the preceding functional state.

The historical PFN-based DMA implementation is not production-safety
qualified. The owner has authorized restoration of the previously used
package for a bounded ordinary functional check, not arbitrary experiments,
security-setting changes or production qualification. Keep the existing
packages and backups. Record the restored INF/version, signer and SYS hash;
source-to-binary cryptographic provenance remains unverified. If startup
or operation fails, stop and preserve evidence; do not silently substitute
another candidate. No driver implementation work until owner PASS.

Owner decision, 2026-11-29. Mandatory for every implementation chat, local
agent and branch. This contract takes precedence over older implementation
plans, milestone checklists and handoffs. Only the owner may explicitly
approve a change of direction, scope or these rules. Existing safety
constraints remain in force.

## Non-negotiable rules

1. The last functionally verified September x64 prototype is the source
   base, not the November experimental driver. Freeze its exact driver/include
   tree and retain an immutable reference. Do not merge the experimental
   branch wholesale or use it as the restoration base.
2. Preserve working behavior: acquisition, sample contents, timing,
   channel settings, coupling, bandwidth, trigger, multichannel operation,
   probe handling, IRQ/event semantics and normal relay behavior.
   Do not replace working subsystems merely for elegance, coverage or
   certification preparation.
3. Every patch must identify a specific defect or necessary requirement,
   evidence, affected symbols, the smallest justified change, potential
   functional impact, focused test and rollback reference. A hypothesis
   is not a proven root cause. No speculative MMIO or command replay.
4. A necessary safety correction is not optional. Preserve safe DMA
   mapping, page and object lifetime, uncertain-active quarantine,
   admission and teardown constraints. Do not reactivate unsafe PFN-based
   DMA or install a historical binary just to reproduce the baseline.
   If a safety requirement conflicts with preserving function, stop,
   explain the exact conflict and propose a bounded solution for owner review.
5. Architecture changes, new workstreams, additional features, broadened
   hardware admission and changes to this contract require explicit owner
   approval. No implicit approval through a generic continuation request.
6. Regression first: stop the affected live test if a new functional
   regression appears. Preserve evidence; isolate or revert the responsible
   patch in source without weakening safety. Return to the last accepted
   state, not a newer unqualified state. No blind retries.
7. At most two unsuccessful correction attempts for the same issue before
   switching to evidence-based root-cause analysis. Never reset the counter
   by renaming batches or chats. Report blocker, alternatives and required
   owner decision if the evidence cannot distinguish them.
8. Dry tests, ABI tests, DMA completion counts and successful GUI startup
   are distinct evidence levels. None substitutes for known-signal waveform
   fidelity and practical control behavior. Do not advance a feature's
   qualification level without evidence. Do not market historical results
   as current runtime capability.
9. Keep owner interaction economical. Use existing traces and source first.
   Combine related reviewed changes into a coherent milestone, then perform
   one authorized functional regression; no repetitive install/sign/build
   cycles for unrelated tiny changes. Reuse frozen tools and packages where
   justified. Do not skip a required safety check. Stop on unexpected relays,
   uncontrolled acquisition or other abnormal physical behavior.
10. ChatGPT owns source work; local Codex is for necessary local execution
    and narrowly scoped diagnosis. No competing writers, unattended changes,
    automatic merges or bypassing tool restrictions. All live actions require
    fresh scope-specific owner approval and the existing hardware preflight.
11. Every handoff names the immutable reference, active branch, last accepted
    state, outstanding regression, permitted task and stop criteria. Before
    any new source branch starts, copy this contract and its AGENTS.md
    enforcement rule into it. Never carry forward a superseded execution
    authorization or use an old handoff as authority to change direction.

## Owner priority clarification (2026-11-30)

Restore practical oscilloscope operation first. Freeze the September-based
integrated functional paths; do not replace existing implementations or
add speculative improvements before a real known-signal functional baseline
has been established. Mock tests and builds are prerequisites, not the
milestone. Limit further work before the first functional regression to
concrete blockers to safe startup/acquisition, required safety corrections
and preparation of one owner-authorized physical test. Do not make the
explicit map/flush backend replacement, resume support, or unrelated
refactoring a new development workstream. This clarification does not
waive DMA ownership, data visibility, quarantine or live authorization
requirements. Separate a documented API uncertainty from a demonstrated
runtime regression and do not silently claim either is resolved.

## Required patch record

- Baseline commit/tree and current accepted commit/tree.
- Defect, supporting source/trace references and confidence level.
- Exact affected files/symbols; preserved interfaces and behavior.
- Proposed minimal correction and its safety dependencies.
- Acceptance tests (offline and owner-approved physical where necessary).
- Rollback/recovery path; result and unresolved limitations.

## Acceptance matrix (milestone-level, not per tiny patch)

Compare to the September reference under documented matching settings and
known stimulus. Keep results PASS / FAIL / NOT TESTED, with evidence and
revision. Record source-derived requirements separately from measured values.

| Area | Acceptance |
| --- | --- |
| Startup | XStream initializes normally, no fatal dialogs or abnormal relay cycling |
| Waveform | Known input amplitude, frequency, shape and time alignment match expectations; no stale, discontinuous or corrupt sample regions |
| Controls | Channel enable, V/div, offset, coupling, bandwidth and timebase changes take effect and persist |
| Trigger | Single, Auto and normal trigger modes behave as expected; no unintended reconfiguration per acquisition |
| Acquisition | Repeated updates, relevant sample depths and tested two-channel/10-GS/s operation; compare rate at matching settings, tracing overhead accounted for |
| Relays | Only expected switching for actual front-end changes, not repeated switching during unchanged acquisition |
| ProBus | AP015 identification, reconnect, jaw indication and previously tested behavior |
| Driver | Correct ABI, status/lengths, IRQ/event ordering, DMA mapping/lifetime, failure propagation and teardown contracts |
| Diagnostics | Bounded capture, preserved private evidence, truthful classification; instrumentation must not substitute for normal-operation acceptance |

Test values and tolerances must be specified before a live test, from the
reference/known stimulus and scope settings. Unmeasured historical values
are not invented. No unsafe replay of legacy commands or forced fault
injection on the working scope. Physical tests are not authorized by this
document.

## Current execution order

Use [the recovery evidence and transfer ledger](prototype-recovery-ledger.md).
First pin the exact last owner-confirmed functional tree and private evidence.
Then compare the later branch to it offline, classify changes, and review the
minimal safe integration plan before any driver implementation. Only the
owner may approve a new architecture. The experimental branch remains
archived as evidence, not as the source for a wholesale merge.


## Active owner authorization (2026-12-01)

The owner accepts `2f21a53d92ca283c42e322f2fc661c67a986e855` as the best-supported oem100 source baseline despite unresolved cryptographic provenance. Active source branch: `feature/oem100-ram-dma32`. The owner authorizes M1 review and the bounded >4 GiB DMA implementation and offline tests only; all functional preservation, DMA safety and stop criteria remain binding. No installation or hardware test without separate approval. This supersedes older pending source-selection and scope-approval statements, not safety gates. See `docs/oem100-ram-dma-compatibility.md` for current technical decisions.
