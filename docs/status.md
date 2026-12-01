# Current prototype development status

## Owner-accepted functional reference

The owner reports that after physically restoring 2 GiB RAM, oem100.inf
works as before. This is a practical functional PASS, not a feature-by-feature
test matrix or DMA safety qualification. Preserve this configuration and
the exact archived package. Version 0.2026.930.54, historical SYS SHA-256:
4EB0BA4165F38D7FB9C539A2A0ACA060647D47BBBF3293DA99A7CFB5F583B687.
The archived hashes were previously verified; independent installed-image
hash and PnP verification remain pending. A controlled same-oem100 2-vs-8 GiB
comparison is not documented. The historical CPU-PFN rejection above 4 GiB
is a strong source-backed explanation, not a demonstrated latest allocation.

## Active workstream

The owner accepted source pin 2f21a53d92ca283c42e322f2fc661c67a986e855
on 2026-12-01 despite residual source-to-binary uncertainty. Active branch:
feature/oem100-ram-dma32. Original September reference 27fcb8c5 and the
restore/experimental branches remain intact. Only the bounded >4 GiB
DMA correction and offline validation are authorized; installation and
hardware tests require separate owner approval.

| Milestone | Current status |
| --- | --- |
| M0 source basis | PASS: branch created at accepted pin, mandatory docs copied before code |
| M1 architecture | Explicit v3 map/flush selected; normal retirement compatibility premise explicitly accepted for candidate 1 |
| M2 implementation | Mapped MAM/MTT runtime integrated with physical completion and rundown; normal retirement gate defaults off |
| M3 offline validation | 94 mapping, 17 layout, 39 completion, 2 interleavings and 5000 race iterations PASS; WDK compile/link PASS at fff6801, both policy modes, 0 warnings / 0 errors |
| M4 practical 2 GiB | Not authorized or performed |
| M5 practical 8 GiB | Not authorized or performed |

CI run: https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46717396790
All five host/source jobs successful. WDK compile review at fff6801:
https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46717396846
Both policy modes compiled and linked at fff6801, 0 warnings and 0 errors.
Candidate 1 unsigned pre-release published (test-only); no signed package, installation,
RAM, BCD or hardware action.

Current technical decisions, test identities and blockers:
[RAM/DMA compatibility](oem100-ram-dma-compatibility.md).
Candidate 1 preparation authorized; source frozen at fff6801, unsigned CI
artifact verified from successful run 46752263459; local existing-certificate
preparation and baseline readback pending. Installation and
2 GiB functional test require separate owner approval. See canonical DMA
compatibility document for the precise premise and risks.

Public test-only pre-release: https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/releases/tag/test-oem100-ram-dma32-0.2026.1201.1
