<#
.SYNOPSIS
  Build and run the hardware-independent CFDC2110 roll-mode command test.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
& (Join-Path $PSScriptRoot "build-extracted-test.ps1") -Name "test-cfdc2110-roll" -Functions @(
    "LecGetBar1Register", "LecResolveRegister", "LecReadU16", "LecReadU32",
    "LecWriteU16", "LecWriteU32", "LecWriteRollDivider", "LecReadRollCounter",
    "LecIsStructurallySupportedCfDc2110", "LecIoctlCfDc2110")
