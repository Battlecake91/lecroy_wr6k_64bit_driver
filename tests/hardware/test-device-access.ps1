<#
.SYNOPSIS
  Show who can open the acquisition device and which requests a handle permits.
.DESCRIPTION
  Run it once per account, for example as the logged-on user, as LOCAL SERVICE
  through a scheduled task, and elevated. Close XStream first.

  The raw register write uses the unaligned offset 1. Every driver version
  rejects that offset before it touches a register, so nothing is written.
  An older driver answers 998, a driver with the refusal answers 5.
#>
[CmdletBinding()]
param([string]$OutFile)

$ErrorActionPreference = "Stop"
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class LecDevice {
    [DllImport("cfgmgr32.dll", CharSet = CharSet.Unicode)]
    static extern int CM_Get_Device_Interface_List_SizeW(out uint length, ref Guid guid, string id, uint flags);
    [DllImport("cfgmgr32.dll", CharSet = CharSet.Unicode)]
    static extern int CM_Get_Device_Interface_ListW(ref Guid guid, string id, char[] buffer, uint length, uint flags);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr CreateFileW(string name, uint access, uint share, IntPtr sa, uint creation, uint flags, IntPtr template);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool DeviceIoControl(IntPtr h, uint code, byte[] input, int inputLength, byte[] output, int outputLength, out int returned, IntPtr overlapped);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);

    public static string Path(string guid) {
        Guid g = new Guid(guid); uint n;
        if (CM_Get_Device_Interface_List_SizeW(out n, ref g, null, 0) != 0 || n < 2) return null;
        char[] b = new char[n];
        if (CM_Get_Device_Interface_ListW(ref g, null, b, n, 0) != 0) return null;
        return new string(b).Split('\0')[0];
    }
    public static string Try(string name, uint access) {
        IntPtr h = CreateFileW(name, access, 3, IntPtr.Zero, 3, 0, IntPtr.Zero);
        if (h == new IntPtr(-1)) return "open=" + Marshal.GetLastWin32Error();
        string r = "open=0 build=" + Send(h, 0xCFDC21C8, new byte[0], 4)
            + " rawwrite=" + Send(h, 0xCFDC21C4, new byte[] { 1, 0, 0, 0, 0, 0, 0, 0 }, 0);
        CloseHandle(h); return r;
    }
    static int Send(IntPtr h, uint code, byte[] input, int outputLength) {
        int n; return DeviceIoControl(h, code, input, input.Length, new byte[Math.Max(outputLength, 1)], outputLength, out n, IntPtr.Zero)
            ? 0 : Marshal.GetLastWin32Error();
    }
}
"@

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$interactive = @($identity.Groups | Where-Object Value -eq "S-1-5-4").Count -gt 0
$admin = ([Security.Principal.WindowsPrincipal]$identity).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$path = [LecDevice]::Path("958695A4-693A-435E-8297-66F805D8E46A")
$lines = @("sid=$($identity.User.Value) interactive=$interactive elevated=$admin interface=$([bool]$path)")
if ($path) {
    $names = [ordered]@{
        "interface"        = $path
        "interface-subname" = "$path\x"
        "device-name"      = "\\?\GLOBALROOT\Device\ALADDINAcqDriver0"
    }
    foreach ($name in $names.Keys) {
        foreach ($access in @(@("read-write", 3221225472), @("read-only", 2147483648), @("none", 0))) {
            $lines += "{0,-18} {1,-10} {2}" -f $name, $access[0], [LecDevice]::Try($names[$name], [uint32]$access[1])
        }
    }
}
$lines += "END"
if ($OutFile) { $lines | Set-Content -Path $OutFile -Encoding ascii } else { $lines }
