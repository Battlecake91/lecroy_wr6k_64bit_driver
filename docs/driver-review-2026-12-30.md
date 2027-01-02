# Driver and test review (2026-12-30)

Source review of the active branch `feature/oem100-ram-dma32` at `5b8280c`,
compared with `main` `8158c71` and `analysis/pci-dma-evidence-20261006`
`6bff97f`. Line numbers refer to `5b8280c` unless another revision is named.

The installed candidate 1 (`fff6801`) differs from `5b8280c` in `driver/` only
by diagnostic trace lines, so every driver finding also applies to it.

"Source" means the defect was confirmed by reading the code. "Reproduced" means
it was run. On the scope only the cause of R1 and the access part of R3 were
confirmed. The reviewed branches were not changed. Fixes named below are on the
branch `feature/common-buffer-pool-20261230`.

## Active branch

| ID | Severity | Location | Defect and consequence | Check | Status |
| --- | --- | --- | --- | --- | --- |
| R1 | High | `DmaSyncStage.c:426` | A 3,334,144-byte MAM request fails with `STATUS_INSUFFICIENT_RESOURCES` before GO on the 8 GiB system. Acquisition does not work. | XStream log, source and measurement: 512 map registers available, 814 or 815 needed | Fixed in `7cdfff8` with a driver-owned buffer pool. Verified on the scope with transfers up to 8,001,536 bytes. See [RAM/DMA compatibility](oem100-ram-dma-compatibility.md). |
| R2 | High | `DmaRuntime.c:31`, `Acquisition.c:38` | A quarantined transfer keeps the XStream user pages locked. When the process exits, Windows documents bug check 0x76. | Source plus Microsoft contract | Fixed in `7cdfff8`: no user page is given to the board or kept locked. Offline tests only, no DMA fault was forced on the scope. |
| R3 | High | `Driver.c:124`, `Ioctl.c:3813` | The device has no SDDL and the INF no `Security` entry. `0xCFDC21C4` writes any aligned register in any BAR, including GO, ONEWIRE and GPIODAT, without the transfer mutex. Any process that can open the device can start DMA or reach the deliberately omitted Dallas and FPGA pins. | Source. On 2026-12-30 a standard user account at medium integrity opened the device for reading and writing on the scope. No register was written. | Fixed in `fbb3469` and `354a847`, verified on the scope. Programs of the logged-on user can still send the commands that XStream uses. |
| R4 | Medium | `DmaRuntime.c:238`, `Ioctl.c:3633` | INTST bit 0 is not sampled before GO. A completion bit that is already latched when INTEN bit 0 is enabled arrives during `Arming` and turns a transfer that never started into a permanent quarantine. | Source. With XStream closed the PCI status word was `0x0208`, which has the interrupt-status bit set. Whether this card implements that bit as PCI 2.3 defines it is unknown, and INTST was not read. | Fixed in `012e0a9`. Idle INTST on the scope was `0x00000020`: bit 0 clear, bit 5 latched but not enabled, which explains the PCI status bit. The stale case itself was only tested offline. |
| R5 | Medium | `Acquisition.c:520` | An ISR read that contains both an ERRS event and the DMA completion marks the transfer unknown. The IOCTL runs into its 5 s timeout and admission closes until the driver is reloaded. The September driver completed such a transfer. | Source | Fixed in `7e5271e` after an owner decision for the original behaviour: the client gets the data and the error is reported separately. Tested offline with the real ISR. The case did not occur in a captured XStream session. |
| R6 | Medium | `DmaRuntime.c:262` | If the synchronized GO callback refuses, ownership is already marked "possible GO". The transfer is quarantined although GO was not written. | Source | Open. Deliberately conservative. |
| R7 | Medium | `Ioctl.c:3813` | A raw INTEN write bypasses `InterruptEnableShadow`. The ISR then declines an interrupt that the device asserts, or DMA completion stays masked and times out. | Source | Fixed in `fbb3469`: the raw register write is refused. |
| R8 | Medium | `Acquisition.c:778` | STOP, SURPRISE_REMOVAL and REMOVE disconnect the interrupt without writing INTEN = 0. A still asserted level interrupt has no owner. The analysis branch masks on STOP and on REMOVE while started. | Source | Fixed in `b183332`: INTEN = 0 is written under the interrupt lock before the handler is disconnected, except for a board that is gone or powered down. Verified on the scope: XStream had left INTEN at `0x0E`, and the driver cleared it on a device restart. |
| R9 | Medium | `Ioctl.c:3986`, `Ioctl.c:2624` | `0x00222C00` and the family-2 timer accept any 32-bit millisecond value. STOP and REMOVE wait for active IOCTLs, so one request can block them for up to 49 days. For `0x00222C00` the original multiplies in 32 bits (`0x15599`) and cannot wait longer than about 215 s. | Source plus original ASM | Fixed in `012e0a9`: both waits are limited to 214748 ms and end early when admission closes. The limit was verified on the scope, the early end only offline. |
| R10 | Medium | `Driver.c:314`, `Acquisition.c:279` | Transfers are released only in CLOSE and by the current PID. Closing one of several handles releases all transfers of the process. A handle duplicated into another process can leave pages locked after the owner exits. | Source. The first part was reproduced on the scope with 0.2026.1230.7. Pages that stay locked at process exit can stop Windows with PROCESS_HAS_LOCKED_PAGES; this was not provoked. | Fixed in `b183332`: a transfer belongs to the handle that registered it, and caller pages are locked only while a request uses them. Verified on the scope, including an owner that exits while another process holds a duplicate handle. |
| R11 | Low | `Acquisition.c:193` | `LecRegisterTransfer` reads the transfer after releasing the mutex. A second thread that unregisters the token in that gap causes a read of freed pool. | Source | Fixed in `b183332`. Tested offline with a second thread that releases the token first. |
| R12 | High | CFDC2110 gate and `0xCFDD219F` in `Ioctl.c` | XStream needs three requests in roll mode that the driver rejected: CFDC2110 family 0 opcode `0x91`, family 1 opcode `0xA0` and the sample readout `0xCFDD219F`. Acquisition then stops until XStream restarts. Family-2 opcode `0x03` is also rejected, six times in the log of 2026-11-29. | Reproduced on the scope at 1 s/div with a driver trace | Roll mode is fixed and verified on the scope: the two CFDC2110 commands in `2ae5773`, `0xCFDD219F` in `54dbae0`. The family-2 opcode `0x03` is open. It did not occur in the runs of 2026-12-30. |
| R13 | Medium | `scripts/build-test-install.ps1:216` | The script deletes the bound package with `/uninstall /force`. Run on the scope it can remove the rollback or evidence package. `docs/build-test-install.md` still recommends it. | Source | Fixed in `0ad3ffc`: the script installs on top, never deletes a package, and stops if the new package is not newer. Tested offline. Its build still has DMA gated, so it stays unsuitable for the scope. |
| R14 | Low | `LecS65AcqDrv.vcxproj:62` | `BufferSecurityCheck` is off, so the driver has no `/GS` stack protection. | Source | Fixed in `448903a` |
| R15 | Low | `AGENTS.md:58` | It lists `SetOneRegister` as present. This branch has no `0x0022303C` case. | Source | Solved by the merge: the merged line has the case. |
| R16 | Medium | `LecIoctlCfDc2110` in `Ioctl.c` | The response buffer has at least 8 bytes, but the register reads `0xA1` and `0xA2` write 12. A caller that asks for a shorter output causes a 4-byte pool overrun. | Reproduced with the extracted driver code on the host | Fixed in `2ae5773`: at least 12 bytes. |
| R17 | Medium | `Device.c` `LecS65Power` | The driver does not handle sleep (S3). It requests no device power IRP, so Windows sends it none, and it keeps accepting requests after the board lost power. The original drives the device power state and initializes the board again on resume. | Source. | Fixed in `aacc607`, `59d2532`, `9e89027`, `09af194` and `7f76b4d`, installed as 0.2026.1231.5. S3 passed on hardware with XStream measuring and with XStream closed. Hibernation is switched off on the instrument. See [sleep](oem100-ram-dma-compatibility.md#sleep-support-and-first-sleep-test-2026-12-31). |
| R18 | High | `LecSetLegacyRegister` in `Ioctl.c`, `main` and the merged line | `SetOneRegister` writes any of the 43 listed registers, including the DMA address and GO registers, ONEWIRE and GPIODAT. Any logged-on user can open the device, so this reopens what R3 and R7 closed. | Source, found while merging | Fixed in `b92ea8e`: 28 entries are refused. Tested offline. Installed as 0.2027.101.2, normal operation unchanged; the refusal itself was not tried on the scope. |

## Other branches

| ID | Severity | Location | Defect and consequence | Status |
| --- | --- | --- | --- | --- |
| B1 | High | `main` `Acquisition.c:712` | A synthetic CFDC2400 bit 0 wakes the DMA waiter without a hardware completion. The caller can release memory that the device still writes. | Fixed on `feature` and `analysis`, open on `main` |
| B2 | Medium | `main` `Ioctl.c:4274`, `analysis` `Ioctl.c:4409` | CFDC2190 changes INTEN without the transfer mutex and can undo the completion enable of a running transfer. | Fixed on `feature` |
| B3 | Medium | `analysis`, `DmaUnknownActive` | The quarantine flag exists only in the device extension. A device restart clears it. | `feature` also keeps a driver-global flag |
| B4 | Low | `main`, `analysis` `SetOneRegister` | Length, index and BAR offset are checked before MMIO. The register type is not, so read-only entries are writable. MAMDAT and MAMSEQ shadows become stale. | Fixed on the merged line in `b92ea8e`, see R18 |

The WDM scatter/gather stage on `analysis` has no live caller. Only state
bookkeeping is reachable, as its no-launch contract requires.

## Test tooling

| ID | Severity | Location | Defect and consequence | Check | Status |
| --- | --- | --- | --- | --- | --- |
| T1 | Medium | `scripts/test-driver.ps1` on `main`, `analysis`, `phase2c-runtime-batch33` and `prototype-first-contract` | `ExpectedFrequencyHz`, `ExpectedAmplitudeVpp` and `ExpectedProbeName` never reach the XStream suite. Those checks are skipped and the runner still prints PASS. Runs through this script since 2026-09-30 did not test expected values, including the commands in `docs/regression-testing.md:75`. | Reproduced with a stub suite | Fixed locally on `fix/test-driver-expected-params-20261230`, all three values arrive, source contracts 10/10. Not merged. |
| T2 | Medium | `tests/xstream/test-xstream-e2e.ps1` | The return value of `Acquire` is discarded. Waveform checks accept any finite sample, including one from an earlier acquisition. The suite can pass while acquisition fails as in R1. | Source | New suite `test-xstream-native.vbs` compares the data of consecutive acquisitions. It failed correctly after the roll-mode error. Not merged. |
| T3 | Medium | `feature/oem100-ram-dma32` | The branch has no `test-driver.ps1`, hardware batch or XStream suite. | File list | Open. `lecdiag.c` is identical to `main`, so the `main` batch can be used. |
| T4 | Medium | `tests/xstream/test-xstream-e2e.ps1` | PowerShell cannot resolve child objects of the XStream model. `Item('Acquisition')` returns null or E_FAIL in 32-bit and 64-bit PowerShell. The suite always stops at its readiness check. | Reproduced on the scope while VBScript worked on the same XStream process | Replaced locally by `test-xstream-native.vbs`. Not merged. |

## Coverage and gaps

Reviewed: driver sources, INF, project settings, build, packaging and install
scripts, the hardware and XStream suites, and payload redaction in `lecdiag` and
`lecwatch`. Both tools omit Dallas payloads from saved traces. The kernel debug
output and the live trace ring still contain them.

Not reviewed in full: `lecwatch` UI code, `xstream-ioctl-trace` hooks, the trace
comparison scripts and `ExportSelected.java`. No fresh Ghidra run and no static
analyzer run was made. Driver Verifier was run later, on 2027-01-02, without a violation. The earlier phase2c batches were
checked only where named above.
