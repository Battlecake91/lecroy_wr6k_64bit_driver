<#
.SYNOPSIS
  Check that the installation script keeps the bound driver package.
.DESCRIPTION
  Loads the functions of scripts/build-test-install.ps1 and replaces pnputil and the
  device queries. Nothing is installed.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$scripts = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) "scripts"
$script:failed = 0; $script:checks = 0
function Test-Case([string]$Name, [bool]$Ok) {
    $script:checks++; if (-not $Ok) { $script:failed++ }
    "{0}: {1}" -f $(if ($Ok) { "PASS" } else { "FAIL" }), $Name
    if (-not $Ok -and (Test-Path Variable:script:r)) { "      $script:r; calls: $($script:calls -join '|')" }
}

# No script may pass a delete request to pnputil. A printed hint is not a command argument.
$deleting = foreach ($file in Get-ChildItem $scripts -Filter *.ps1) {
    $tokens = $null; $errors = $null
    $ast = [Management.Automation.Language.Parser]::ParseFile($file.FullName, [ref]$tokens, [ref]$errors)
    if ($errors.Count -ne 0) { throw "$($file.Name): $($errors[0])" }
    $ast.FindAll({ param($n) $n -is [Management.Automation.Language.CommandAst] }, $true) |
        Where-Object { @($_.CommandElements | Where-Object { $_.Extent.Text.Trim('"', "'") -eq '/delete-driver' }).Count -ne 0 } |
        ForEach-Object { "$($file.Name):$($_.Extent.StartLineNumber)" }
}
Test-Case "no script deletes a driver package $deleting" (@($deleting).Count -eq 0)

$tokens = $null; $errors = $null
$ast = [Management.Automation.Language.Parser]::ParseFile((Join-Path $scripts "build-test-install.ps1"), [ref]$tokens, [ref]$errors)
$ast.FindAll({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] }, $false) |
    ForEach-Object { . ([scriptblock]::Create($_.Extent.Text)) }

$dir = Join-Path $PSScriptRoot "build\test-install-script"
New-Item -ItemType Directory -Force $dir | Out-Null
$inf = Join-Path $dir "LecS65AcqDrv.inf"; $sys = Join-Path $dir "LecS65AcqDrv.sys"
$installed = Join-Path $dir "installed.sys"
[IO.File]::WriteAllText($sys, "new")

$script:calls = @(); $script:addResult = 0; $script:replaces = $true; $script:present = $true
$script:bound = "oem7.inf"; $script:boundDate = [datetime]"2026-12-30T00:00:00Z"; $script:boundVersion = "0.2026.1230.9"
function pnputil.exe {
    $script:calls += ($args -join ' ')
    $global:LASTEXITCODE = 0
    if ($args[0] -eq '/add-driver') {
        $global:LASTEXITCODE = $script:addResult
        if ($script:addResult -eq 0 -and $script:replaces) { [IO.File]::WriteAllText($installed, "new"); $script:bound = "oem8.inf" }
    }
}
function Get-LecDevice { if ($script:present) { [pscustomobject]@{ InstanceId = 'TEST' } } }
function Get-PnpDeviceProperty {
    param($InstanceId, $KeyName, $ErrorAction)
    $data = switch ($KeyName) {
        'DEVPKEY_Device_DriverInfPath' { $script:bound }
        'DEVPKEY_Device_DriverVersion' { $script:boundVersion }
        'DEVPKEY_Device_DriverDate' { $script:boundDate }
    }
    [pscustomobject]@{ Data = $data }
}
function Start-Sleep { }
function Invoke-Case([string]$DriverVer) {
    $script:calls = @(); $script:bound = "oem7.inf"
    [IO.File]::WriteAllText($installed, "old")
    [IO.File]::WriteAllText($inf, "[Version]`r`nDriverVer=$DriverVer`r`n")
    try { "returned " + (Install-DriverPackage -PackageInf $inf -PackageSys $sys -InstalledSys $installed 6>$null 3>$null) } catch { "threw " + $_.Exception.Message }
}

$add = "/add-driver $inf /install"
$r = Invoke-Case "12/30/2026,0.2026.1230.10"
Test-Case "a newer version is installed, nothing is deleted" ($r -eq "returned True" -and ($script:calls -join '|') -eq "$add|/scan-devices")
$r = Invoke-Case "12/31/2026,0.1.0.0"
Test-Case "a newer date counts before the version" ($r -eq "returned True" -and $script:calls.Count -eq 2)
$r = Invoke-Case "12/30/2026,0.2026.1230.9"
Test-Case "the same version stops before the installation" ($r -like "threw *nicht neuer*" -and $script:calls.Count -eq 0)
$r = Invoke-Case "09/25/2026,9.0.0.0"
Test-Case "an older date stops before the installation" ($r -like "threw *nicht neuer*" -and $script:calls.Count -eq 0)
$script:replaces = $false; $r = Invoke-Case "12/31/2026,1.0.0.0"
Test-Case "a driver that was not replaced is reported" ($r -like "threw *entspricht nicht*")
$script:replaces = $true; $script:addResult = 3010; $r = Invoke-Case "12/31/2026,1.0.0.0"
Test-Case "a pending restart is reported" ($r -eq "returned False" -and ($script:calls -join '|') -eq $add)
$script:addResult = 5; $r = Invoke-Case "12/31/2026,1.0.0.0"
Test-Case "a failed installation is reported" ($r -like "threw *Exitcode 5*" -and $script:calls.Count -eq 1)
$script:addResult = 0; $script:present = $false; $r = Invoke-Case "09/25/2026,0.1.0.0"
Test-Case "without a device the package is installed" ($r -eq "returned True" -and $script:calls.Count -eq 2)

"INSTALL SCRIPT: {0}/{1} passed; {2} failed." -f ($script:checks - $script:failed), $script:checks, $script:failed
if ($script:failed -ne 0) { exit 1 }
