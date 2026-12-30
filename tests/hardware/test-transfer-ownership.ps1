<#
.SYNOPSIS
  Check on the real driver which handle owns a registered transfer.
.DESCRIPTION
  Close XStream first. The test registers and unregisters buffers only. It starts
  no acquisition and touches no register.

  1. Two handles of one process register a buffer each. Closing one handle must
     release its own buffer and keep the other.
  2. A second process registers buffers, passes a duplicate of its handle to this
     process and exits without cleanup. With a driver that keeps pages locked
     between requests, Windows can stop with PROCESS_HAS_LOCKED_PAGES. This part
     therefore runs only with -OwnerExit and only after part 1 has passed.
#>
[CmdletBinding()]
param([switch]$OwnerExit, [int]$ChildOf = 0)

$ErrorActionPreference = "Stop"
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class LecOwner {
    [DllImport("cfgmgr32.dll", CharSet = CharSet.Unicode)] static extern int CM_Get_Device_Interface_List_SizeW(out uint length, ref Guid guid, string id, uint flags);
    [DllImport("cfgmgr32.dll", CharSet = CharSet.Unicode)] static extern int CM_Get_Device_Interface_ListW(ref Guid guid, string id, char[] buffer, uint length, uint flags);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr CreateFileW(string name, uint access, uint share, IntPtr sa, uint creation, uint flags, IntPtr template);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool DeviceIoControl(IntPtr h, uint code, uint[] input, int inputLength, uint[] output, int outputLength, out int returned, IntPtr overlapped);
    [DllImport("kernel32.dll", SetLastError = true)] public static extern bool CloseHandle(IntPtr h);
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr VirtualAlloc(IntPtr address, UIntPtr size, uint type, uint protect);
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32.dll")] static extern IntPtr GetCurrentProcess();
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool DuplicateHandle(IntPtr source, IntPtr handle, IntPtr target, out IntPtr copy, uint access, bool inherit, uint options);

    public static IntPtr Open() {
        Guid g = new Guid("7ac34be9-f766-4f15-9e88-854ba5e2146e"); uint n;
        if (CM_Get_Device_Interface_List_SizeW(out n, ref g, null, 0) != 0 || n < 2) throw new Exception("device interface not found");
        char[] b = new char[n];
        if (CM_Get_Device_Interface_ListW(ref g, null, b, n, 0) != 0) throw new Exception("device interface not found");
        IntPtr h = CreateFileW(new string(b).Split('\0')[0], 0xC0000000, 3, IntPtr.Zero, 3, 0, IntPtr.Zero);
        if (h == new IntPtr(-1)) throw new Exception("open failed: " + Marshal.GetLastWin32Error());
        return h;
    }
    /* The request carries a 32-bit address. */
    public static uint Buffer(uint bytes) {
        for (long at = 0x20000000; at < 0x70000000; at += 0x01000000) {
            IntPtr p = VirtualAlloc(new IntPtr(at), new UIntPtr(bytes), 0x3000, 4);
            if (p != IntPtr.Zero) return (uint)p.ToInt64();
        }
        throw new Exception("no buffer below 4 GiB");
    }
    public static int Register(IntPtr h, uint address, uint bytes, out uint token) {
        uint[] o = new uint[1]; int r; token = 0;
        if (!DeviceIoControl(h, 0xCFDC2124, new uint[] { address, bytes, 0 }, 12, o, 4, out r, IntPtr.Zero)) return Marshal.GetLastWin32Error();
        token = o[0]; return 0;
    }
    public static int Unregister(IntPtr h, uint token) {
        int r; return DeviceIoControl(h, 0xCFDC2128, new uint[] { token }, 4, null, 0, out r, IntPtr.Zero) ? 0 : Marshal.GetLastWin32Error();
    }
    public static long Give(IntPtr h, int pid) {
        IntPtr target = OpenProcess(0x40, false, pid), copy;
        if (target == IntPtr.Zero || !DuplicateHandle(GetCurrentProcess(), h, target, out copy, 0, false, 2)) throw new Exception("duplicate failed: " + Marshal.GetLastWin32Error());
        CloseHandle(target); return copy.ToInt64();
    }
}
"@

if ($ChildOf -ne 0) {
    $h = [LecOwner]::Open()
    foreach ($i in 1..8) {
        $token = [uint32]0
        $e = [LecOwner]::Register($h, [LecOwner]::Buffer(0x100004), 0x100004, [ref]$token)
        if ($e -ne 0) { throw "register failed: $e" }
    }
    "HANDLE $([LecOwner]::Give($h, $ChildOf)) TOKEN $token"
    # Exit without unregistering and without closing the handle.
    [Environment]::Exit(0)
}

if (Get-Process lecroyxstreamdso -ErrorAction SilentlyContinue) { throw "Close XStream first." }
$script:failed = 0
function Test-Result([bool]$Ok, [string]$Text) {
    if ($Ok) { "[PASS] $Text" } else { $script:failed++; "[FAIL] $Text" }
}

$notFound = 1168
$a = [LecOwner]::Open(); $b = [LecOwner]::Open()
$one = [uint32]0; $two = [uint32]0; $three = [uint32]0
$e1 = [LecOwner]::Register($a, [LecOwner]::Buffer(0x10004), 0x10004, [ref]$one)
$e2 = [LecOwner]::Register($b, [LecOwner]::Buffer(0x10004), 0x10004, [ref]$two)
Test-Result ($e1 -eq 0 -and $e2 -eq 0 -and $one -ne $two) "two handles register a buffer each: errors $e1/$e2 tokens $one/$two"
$e = [LecOwner]::Register($a, [uint32]0x1000, 0x10004, [ref]$three)
Test-Result ($e -ne 0) "an address without memory is refused: error $e"
[void][LecOwner]::CloseHandle($b)
$e = [LecOwner]::Unregister($a, $two)
Test-Result ($e -eq $notFound) "closing a handle releases its own buffer: error $e"
$e = [LecOwner]::Unregister($a, $one)
Test-Result ($e -eq 0) "closing a handle keeps the buffer of the other handle: error $e"
$e = [LecOwner]::Unregister($a, $one)
Test-Result ($e -eq $notFound) "a token can be released once: error $e"
[void][LecOwner]::CloseHandle($a)

if (-not $OwnerExit) { "[SKIP] owner exits while a duplicate stays open: needs -OwnerExit" }
elseif ($script:failed -ne 0) { "[SKIP] owner exits while a duplicate stays open: part 1 failed, this driver may keep pages locked" }
else {
    $out = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath -ChildOf $PID
    $m = [regex]::Match("$out", 'HANDLE (\d+) TOKEN (\d+)')
    Test-Result $m.Success "owner process registered 8 buffers, passed its handle and exited: $out"
    if ($m.Success) {
        $copy = [IntPtr][int64]$m.Groups[1].Value
        $e = [LecOwner]::Unregister($copy, [uint32]$m.Groups[2].Value)
        Test-Result ($e -eq $notFound) "another process cannot release the transfer: error $e"
        $e1 = [LecOwner]::Register($copy, [LecOwner]::Buffer(0x10004), 0x10004, [ref]$three)
        $e2 = [LecOwner]::Unregister($copy, $three)
        Test-Result ($e1 -eq 0 -and $e2 -eq 0) "the duplicate still works for this process: errors $e1/$e2"
        Test-Result ([LecOwner]::CloseHandle($copy)) "duplicate closed"
    }
}
"RESULT failed=$($script:failed)"
exit [int]($script:failed -ne 0)
