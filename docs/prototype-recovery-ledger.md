# September prototype recovery and evidence transfer ledger

Status: 2026-11-29. This is a recovery plan and evidence index, not an
approved patch list or a claim that current experimental code is production
ready. Apply [the mandatory development contract](prototype-development-contract.md).
The detailed source and runtime evidence remains in the linked canonical docs.

## 1. Functional reference and scope

- `769e9cb19768be19097de27deb2794d5eba4ebf9` (September 28):
  README records the first real waveforms (3,134 successful CFDC2138
  calls) and subsequent practical amplitude/frequency, vertical scale,
  coupling, bandwidth, timebase, trigger and 2-channel/10-GS/s regression.
- `0f7a122b958ff1f247dc06b85fa22ead5592647d` records the September 30
  signed CFDC2194 idle test; `27fcb8c50ed7fb6a8dedc82800ffe382da17f689`
  records the later owner-confirmed XStream practical PASS. GitHub comparison
  confirms six intervening commits with no driver/include file changes.
  The latter is the preferred source reference candidate, subject to
  confirming the actual installed binary/source identity from archived
  evidence. See [CFDC2194 investigation](cfdc2194-status-latch-investigation.md).
  AP015 identification, reconnect and jaw indication had already worked.
- Later CFDC2400 zero-mask ABI tests passed but the combined subsequent
  functional milestone remained open. Do not select October code merely
  because it was newer or passed passive ABI checks.
- The experimental reference `355a79d4f95f9b03f28d98d141fbf8a28126cfa9`
  is 947 commits ahead of the September 28 reference. Preserve this
  branch/evidence but do not bulk-merge it into the recovered prototype.
- Batch 37: 22,627 reported successful DMA transactions, yet channel
  settings unavailable, suspect waveform and owner-reported relay clicks
  on every acquisition. No more live tests of that candidate. The cause
  of relay switching is unknown. [Current evidence](status.md).

## 2. What the intervening work actually established

Classification: REQUIRED = necessary correctness/safety property, not
automatic approval of the current implementation; CANDIDATE = inspect and
selectively reuse only if applicable; DEFER = not a recovery prerequisite;
EVIDENCE = knowledge or tooling, not a driver patch. Runtime observations
apply only to the measured build and configuration.

| Finding | Evidence and limitations | Prototype integration disposition |
| --- | --- | --- |
| CPU PFN addresses are not Windows DMA adapter logical addresses | Source-confirmed mapping defect; 32-bit PCI range and SG descriptor constraints. See [DMA architecture](dma-architecture.md). | REQUIRED: preserve proven acquisition ABI/programming sequence while using valid adapter mappings, validated descriptor layout and lifetimes. Review existing WDM components; no bulk rewrite or PFN fallback. |
| DMA timeout/IRQ does not prove physical bus idle | Original x86 and FPGA reviews found no proof; software generations do not tag hardware interrupts. [Lifetime audit](dma-lifetime-and-timeout.md). | REQUIRED: no freeing potentially active mappings/pages or restarting uncertain transfers. Retain safe quarantine; production abort/recovery remains open. |
| Remove/STOP/IRQ/DPC/timer lifetimes | Source-confirmed outstanding I/O, CurrentTransfer lifetime, timer cancellation and IRQ-connect failure gaps in [gap audit](legacy-x86-x64-gap-audit.md); later software models pass, real abnormal cases not fully qualified. | REQUIRED: select minimal coherent remove-lock/admission, object reference, quiescence and failed-START cleanup changes without changing normal acquisition semantics. |
| File/process ownership, CLEANUP/CLOSE | Original dispatch and native gap audit; software ownership and quarantine work. | REQUIRED where needed for mapped DMA/object lifetime; compare exact historical and current paths before deciding patch. |
| INTEN shared state and event synchronization | Recovered register coherence and event replay semantics; INTEN stress 11,000 in latest builds. | CANDIDATE: narrowly integrate verified synchronization/ownership fixes, preserving normal IRQ masks, ack ordering, event delivery and timer semantics. |
| MAM/MTT WDM-v3 normal mapping path | Batch 37: 19,787 MAM and 2,840 MTT completions/retirements reported, including 167,936-byte transfers; no reported failure; waveform/control FAIL. | CANDIDATE implementation for required mapping fix; compare descriptor address/count/flags, offset, byte count, direction, ordering and lifetime against functional reference. Success counts alone do not prove data equivalence. |
| Pre-GO failure status overwritten by cleanup success | Batch 30 reproduced and corrected in software; [DMA architecture](dma-architecture.md). | REQUIRED if the selected mapping code contains this path: preserve actual operation error, fail closed on uncertain cleanup. |
| Cumulative DMA budget is not acquisition semantics | Batch 34/35/36 failed when limits 2/16/2048 exhausted; Batch 37 at 22,627/100,000 did not exhaust but still malfunctioned. | EVIDENCE: finite test guard is separate from functional behavior; do not import escalating budgets as normal operation or remove safety admission without review. |
| CFDC2110 family 2 opcode 0x03 framing | Six rejected requests in Batch 25; bounded 130-byte form and later short-form work. | CANDIDATE: verify whether the September reference already handled the observed request correctly; retain only proven compatible framing/length/timeout fixes. |
| JTAG 0x42 modes >=2 | Batch 37: modes 0/1 each 3 success; modes 2–5 each 48 status 4, matching original static behavior. | EVIDENCE: no correction to mode admission; compare defined fetch response, not undefined legacy bytes. |
| Dallas all-ones polling | Later startup hang/retries addressed by terminating exhausted all-ones poll. | CANDIDATE: check baseline path and failure-only fix; no Dallas write, license or EEPROM changes. |
| PCI suspend/resume | Device reported D0 but PCI decode/BARs were lost after resume; healthy cold boot restored them. | DEFER separate power-management workstream; preserve fail-closed checks; do not confuse with current normal-boot regression. |
| Register query/set ABI | 43 entries; setter index vs query offset, value offset confirmed; SetOneRegister source hardening. | EVIDENCE / DEFER new write feature; do not expand hardware-write scope during restoration. |
| Error status and IRQ semantics | September CFDC2194/2190 correction hardware-tested idle, practical owner PASS; nonzero ERRS behavior unqualified. | Preserve verified baseline, not reimplement; future nonzero validation separately scoped. |
| XStream native tracing | Complete native request/response capture and private evidence, missing-footer distinction; classification timeout at high volume. | EVIDENCE: reuse offline tooling independently of driver; no assumption that missing footer means kernel crash. |
| Capture/process tooling | Offline 150k lines / 15.75 MB passed; Batch 37 ~100 MB native completion stages reached, PowerShell sidecar absent; classifier 30 s timeout. | DEFER large-output finalization fix unless necessary for next test. Existing raw traces remain usable; do not block source restoration on unrelated tooling. |
| Software regressions / packaging | 80 source contracts, 856 functional/model tests, 66,000 stress iterations and frozen signing; real functionality still regressed. | CANDIDATE: retain tests relevant to selected patch and provenance; rebase tests to prototype contracts, not force prototype to match experimental architecture. |
| COM/launcher and passive ABI work | Host checks, exact package identity, no-launch / one-shot controls and 9/9 + 2/2 passive tests. | EVIDENCE: reuse useful safety/provenance tooling independently; COM observer failure is not proof of a driver defect. |
| Missing legacy features / certification | Dallas write, FPGA/GPIO writer, unobserved METHOD_NEITHER forms, HLK/WHQL not yet qualified. | DEFER. Not necessary to regain September function; no new feature work without owner approval. |

## 3. Recovery implementation order

1. Confirm the preferred September reference against exact driver/include
   trees, build/install provenance and saved private logs. No installation
   is needed. Preserve reference commit and evidence; if exact installed
   identity cannot be proven, explicitly record that uncertainty.
2. Derive a separate branch from the selected source reference, with the
   mandatory contract and current documentation rules present before any
   code changes. Do not revert or overwrite the experimental branch.
3. Compare historical reference vs current driver by function and ownership
   boundary, not by commit count. Produce a ledger of every relevant
   behavior delta with source references: keep baseline, necessary repair,
   reusable implementation, or defer. Priority comparison: MAM/MTT
   data layout and transfer direction, IRQ/ack and timer/event handling,
   CFDC2110 packed response framing, SPI/JTAG/front-end configuration
   and acquisition rearm/configuration ordering. Investigate repeated
   relay switching as a symptom, not a guessed cause.
4. Design the minimum coherent set of required memory/ownership fixes on
   the baseline. Reuse already reviewed components where evidence supports
   their equivalence; do not rewrite functioning protocol/controls.
   Show the patch plan, safety dependencies and acceptance matrix to
   the owner before implementation. Keep uncertain cases explicit.
5. Implement separable reviewed patches and focused offline tests. Use
   build and package tools independent of the experimental driver's
   structure; no unnecessary rebuild loops. Retain a reviewed recovery
   path and never install the unsafe historical binary.
6. One owner-approved milestone regression against known input and
   matching settings: startup, single/auto, channel controls, trigger,
   waveform fidelity, multichannel, relay behavior and AP015. A failure
   stops further live attempts and triggers delta isolation. Only a
   functionally accepted safe candidate becomes the next baseline.
7. Resume optional compatibility and certification work only after the
   owner explicitly approves the next scope.

## 4. Open evidence gaps

Exact installed September SYS/source identity; detailed historical
per-feature timings and tolerances; complete comparison of both driver
trees; physical DMA idle on abnormal completion; root cause of current
relay switching, unavailable channel changes and waveform anomaly.
This ledger does not claim that any particular newer implementation
is the cause of those regressions. No active hardware action is authorized.
