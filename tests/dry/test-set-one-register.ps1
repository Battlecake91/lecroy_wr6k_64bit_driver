<#
.SYNOPSIS
  Build and run the hardware-independent test of SetOneRegister (0x0022303C).
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$outDir = Join-Path $PSScriptRoot "build\test-set-one-register"
New-Item -Path $outDir -ItemType Directory -Force | Out-Null

# The test uses the driver's own register table, not a copy.
$source = [IO.File]::ReadAllText((Join-Path $repo "driver\Ioctl.c")).Replace("`r`n", "`n")
$table = [regex]::Matches($source, "(?ms)^typedef struct _LECS65_LEGACY_REGISTER_LIST_ENTRY \{.*?^\};\n")
if ($table.Count -ne 1) { throw "Expected one legacy register table, found $($table.Count)." }
[IO.File]::WriteAllText((Join-Path $outDir "table.inc"), $table[0].Value, [Text.Encoding]::ASCII)

& (Join-Path $PSScriptRoot "build-extracted-test.ps1") -Name "test-set-one-register" -Functions @(
    "LecIsProtectedLegacyRegister", "LecSetLegacyRegister")
