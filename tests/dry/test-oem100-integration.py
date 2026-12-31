"""Source-level compatibility checks; not a kernel execution or hardware test."""
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
BASE = "2f21a53d92ca283c42e322f2fc661c67a986e855"


def original(path):
    return subprocess.check_output(["git", "show", f"{BASE}:{path}"], cwd=ROOT, text=True)


def current(path):
    return (ROOT / path).read_text(encoding="utf-8")


def section(source, start, end):
    return source[source.index(start):source.index(end, source.index(start) + len(start))]


def mmio(source):
    source = re.sub(r"/\*.*?\*/|//[^\n]*", "", source, flags=re.S)
    tokens = re.findall(r"(?:WRITE_REGISTER_ULONG|READ_REGISTER_ULONG)\s*\([^;]+?\)", source)
    return [re.sub(r"\s+", "", t) for t in tokens]


old_ioctl = original("driver/Ioctl.c")
new_ioctl = current("driver/Ioctl.c")
runtime = current("driver/DmaRuntime.c")
# CFDC2138 and CFDD219F share LecRunMamTransferLocked. Its section reaches to
# RegisterRead, so register access added in either wrapper is detected as well.
for name, new_name, end, go, value, old_value in [
    ("LecExecuteLegacyMttTransferLocked(", "LecExecuteLegacyMttTransferLocked(", "\nstatic\nBOOLEAN", "mttrgo", "(ULONG)LaunchUnits", "(ULONG)LaunchUnits"),
    ("LecIoctlAcquireBufferedOneChannel(", "LecRunMamTransferLocked(", "\nstatic\nNTSTATUS\nLecIoctlRegisterRead", "mamRgo", "LaunchCount", "launchCount"),
]:
    before = section(old_ioctl, name, end)
    after = section(new_ioctl, new_name, end)
    launch = f"LecDmaLaunchTransfer(DevExt, iimcl, {go}, {value})"
    assert after.count(launch) == 1, name
    # Expand only the wrapper's unchanged pair of original writes.
    expanded = after.replace(launch, f"WRITE_REGISTER_ULONG(iimcl, 1UL); WRITE_REGISTER_ULONG({go}, {old_value})")
    expanded = expanded.replace("Transfer->", "transfer->") if name != new_name else expanded
    assert mmio(before) == mmio(expanded), (name, mmio(before), mmio(expanded))
    assert after.index("LecDmaPrepareTransfer") < after.index("WRITE_REGISTER_ULONG"), name
    assert after.index("LecDmaFinishTransfer") > after.index("LecDmaLaunchTransfer"), name
    for abi in ("currentMask | 0x01UL", "cleanupMask & ~0x01UL", "-50000000LL"):
        assert abi in before and abi in after, (name, abi)
    print(f"PASS: {name} MMIO and original interrupt masks/wait preserved")

old_acq = original("driver/Acquisition.c")
new_acq = current("driver/Acquisition.c")
old_isr = section(old_acq, "LecInterruptService(", "\nVOID\nLecInterruptDpc(")
new_isr = section(new_acq, "LecInterruptService(", "\nVOID\nLecInterruptDpc(")
assert mmio(old_isr) == mmio(new_isr), "ISR MMIO sequence changed"
assert new_isr.index("WRITE_REGISTER_ULONG(intst, status)") < new_isr.index("LecDmaCompletionObservePhysicalIrq")
assert "LecDmaCompletionConsumeSignal" in new_acq
assert "MmGetMdlPfnArray" not in new_acq and "LecBuildDescriptorTable" not in new_acq
assert "WRITE_REGISTER_ULONG(go->CompletionControl, 1UL)" in runtime
assert "WRITE_REGISTER_ULONG(go->GoRegister, go->GoValue)" in runtime
assert "KeSynchronizeExecution" in runtime
assert "LecDmaCompletionFinishCleanup" in runtime and "LecDmaRetainRuntime" in runtime
# The board may only receive driver-owned common-buffer addresses.
for forbidden in ("MapTransferEx", "GetScatterGatherList", "MmGetPhysicalAddress", "LecSgSync"):
    assert forbidden not in runtime and forbidden not in new_acq and forbidden not in new_ioctl, forbidden
assert "DmaSyncStage.c" not in current("driver/LecS65AcqDrv.vcxproj")
assert "<BufferSecurityCheck>true<" in current("driver/LecS65AcqDrv.vcxproj")
assert "<EntryPointSymbol>GsDriverEntry<" in current("driver/LecS65AcqDrv.vcxproj")
finish = section(runtime, "\nLecDmaFinishTransfer(", "\n}\n")
assert finish.index("LecDmaCompletionFinishCleanup") < finish.index("LecDmaCopyTransfer(runtime, Transfer, FALSE)")
assert "#define LECS65_ENABLE_OEM100_NORMAL_RETIREMENT 0" in current("driver/LecS65Drv.h")
assert "LecDmaRuntimeStop(devExt);\n        LecReleaseAllTransfers(devExt);" in current("driver/Device.c")
print("PASS: physical IRQ publication, no PFN fallback, synchronized GO and retirement gate")

dev = current("driver/Device.c")
assert dev.index("status = LecDmaRuntimeStart(devExt)") < dev.index("status = LecHandleStartDevice(", dev.index("LecS65Pnp("))
assert dev.index("LecDmaRuntimeSurprise(devExt);") < dev.index("LecCloseIoAdmission(devExt, FALSE);", dev.index("case IRP_MN_SURPRISE_REMOVAL:"))
surprise = section(runtime, "\nLecDmaRuntimeSurprise(", "\n}\n")
assert "g_DmaQuarantined, 1" in surprise and "DmaUnknownActive, 1" in surprise
print("PASS: early ownership rejection and surprise quarantine")
