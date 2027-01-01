<#
.SYNOPSIS
  Check the device access policy in the driver source and the INF.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$driver = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) "driver"
function Read-Source([string]$Name) { [IO.File]::ReadAllText((Join-Path $driver $Name)).Replace("`r`n", "`n") }
$header = Read-Source "LecS65Drv.h"
$main = Read-Source "Driver.c"
$ioctl = Read-Source "Ioctl.c"
$device = Read-Source "Device.c"
$inf = Read-Source "LecS65AcqDrv.inf"
$script:failed = 0; $script:checks = 0
function Test-Policy([string]$Name, [bool]$Ok) {
    $script:checks++; if (-not $Ok) { $script:failed++ }
    "{0}: {1}" -f $(if ($Ok) { "PASS" } else { "FAIL" }), $Name
}

$sourceSddl = [regex]::Match($header, '#define LECS65_DEVICE_SDDL \\\n\s+L"([^"]+)"').Groups[1].Value
$infSddl = [regex]::Match($inf, '(?m)^HKR,,Security,,"([^"]+)"$').Groups[1].Value
Test-Policy "source and INF use the same security descriptor" ($sourceSddl -ne "" -and $sourceSddl -ceq $infSddl)

$descriptor = New-Object Security.AccessControl.RawSecurityDescriptor $sourceSddl
$aces = @($descriptor.DiscretionaryAcl)
$protected = ($descriptor.ControlFlags -band [Security.AccessControl.ControlFlags]::DiscretionaryAclProtected) -ne 0
Test-Policy "descriptor is protected and has three allow entries" ($protected -and $aces.Count -eq 3 -and
    @($aces | Where-Object { $_.AceQualifier -ne "AccessAllowed" }).Count -eq 0)
$masks = @{}; foreach ($ace in $aces) { $masks[$ace.SecurityIdentifier.Value] = [uint32]("0x{0:X8}" -f $ace.AccessMask) }
Test-Policy "only SYSTEM, administrators and the interactive user are listed" (
    (($masks.Keys | Sort-Object) -join ",") -eq "S-1-5-18,S-1-5-32-544,S-1-5-4")
Test-Policy "SYSTEM and administrators have full access" (
    $masks["S-1-5-18"] -eq 0x10000000 -and $masks["S-1-5-32-544"] -eq 0x10000000)
Test-Policy "the interactive user has read and write access only" ($masks["S-1-5-4"] -eq [uint32]3221225472)

Test-Policy "the device is created with the descriptor and a secure open" (
    $main -match 'IoCreateDeviceSecure\([^;]*FILE_DEVICE_SECURE_OPEN[^;]*&deviceSddl' -and $main -notmatch '\bIoCreateDevice\(')
$sections = [regex]::Match($inf, '(?ms)^\[LecS65_Install\.NT\.HW\]\nAddReg=(\w+)\n').Groups[1].Value
Test-Policy "the INF applies the policy to the device" ($sections -ne "" -and
    $inf -match "(?ms)^\[$sections\]\nHKR,,DeviceCharacteristics,0x10001,0x0100\nHKR,,Security,,")

Test-Policy "the integrity label is set before the device accepts requests" (
    $device -match 'LecProtectFromLowIntegrity\(devExt->Self\);\s*LecOpenIoAdmission\(devExt\);\s*LecEnableInterfaces\(devExt\);' -and
    $device -match 'SYSTEM_MANDATORY_LABEL_NO_WRITE_UP,\s*\{\s*SID_REVISION,\s*1,\s*SECURITY_MANDATORY_LABEL_AUTHORITY,\s*\{ SECURITY_MANDATORY_MEDIUM_RID \}')

$start = $ioctl.IndexOf("`nLecS65DeviceControl(")
$dispatcher = $ioctl.Substring($start)
$check = $dispatcher.IndexOf("IoValidateDeviceIoControlAccess(")
Test-Policy "read and write access is checked once, before any request runs" ($check -gt 0 -and
    $check -lt $dispatcher.IndexOf("switch (code)") -and
    $dispatcher -match 'IoValidateDeviceIoControlAccess\(\s*Irp,\s*FILE_READ_ACCESS \| FILE_WRITE_ACCESS\);\s*if \(!NT_SUCCESS\(status\)\) \{[^}]*goto Complete;')
$write = [regex]::Match($dispatcher, '(?s)case LECS65_IOCTL_REGISTER_WRITE:(.*?)break;').Groups[1].Value
Test-Policy "the raw register write is refused and touches nothing" (
    $write -match 'status = STATUS_ACCESS_DENIED;' -and $write -notmatch 'WRITE_REGISTER|LecIoctl|systemBuffer')

"ACCESS POLICY: {0}/{1} passed; {2} failed." -f ($script:checks - $script:failed), $script:checks, $script:failed
if ($script:failed -ne 0) { exit 1 }
