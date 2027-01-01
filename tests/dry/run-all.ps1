<#
.SYNOPSIS
  Run every offline PowerShell test in this folder.
.DESCRIPTION
  Each test-*.ps1 runs in its own process. A failing test does not stop the others.
  The exit code is 1 if a test fails or if no test is found. Nothing is installed and
  no device is opened. test-oem100-integration.py is separate because it needs Python
  and the reference commit.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$tests = @(Get-ChildItem $PSScriptRoot -Filter "test-*.ps1" | Sort-Object Name)
if ($tests.Count -eq 0) { throw "No offline tests found." }

$failed = @()
foreach ($test in $tests) {
    "=== $($test.BaseName)"
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $test.FullName
    if ($LASTEXITCODE -ne 0) { $failed += $test.BaseName }
}

"=== $($tests.Count - $failed.Count) of $($tests.Count) offline tests passed"
if ($failed.Count -ne 0) { "FAILED: $($failed -join ', ')"; exit 1 }
