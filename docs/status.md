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
| M1 architecture | Explicit v3 map/flush selected; hardware completion premise and lifetime integration open |
| M2 implementation | Descriptor encoder and explicit v3 adapter/mapping owner staged; active kernel path unchanged |
| M3 offline validation | 106 distinct host cases PASS: 89 mapping (MSVC), 17 layout (Linux/MSVC); no WDK build |
| M4 practical 2 GiB | Not authorized or performed |
| M5 practical 8 GiB | Not authorized or performed |

CI run: https://github.com/Battlecake91/lecroy_wr6k_64bit_driver/actions/runs/46706002669
All three jobs successful. This is not a WDK kernel driver build or a functional
qualification. No new SYS/package exists. No hardware configuration,
installation, RAM, BCD or hardware action performed.

Current technical decisions, test identities and blockers:
[RAM/DMA compatibility](oem100-ram-dma-compatibility.md).
The next integration is the minimal file/process/PnP lifetime and physical completion ownership boundary. It must preserve the baseline control and event behavior
while establishing a defensible physical completion and ownership boundary;
no automatic release on the shared software pending event.
