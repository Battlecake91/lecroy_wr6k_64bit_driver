<#
.SYNOPSIS
  Build and run the hardware-independent CFDC2138/CFDD219F acquisition test.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
& (Join-Path $PSScriptRoot "build-extracted-test.ps1") -Name "test-mam-acquire" -Functions @(
    "LecResolveRegister", "LecReadU32", "LecWriteU32", "LecRunMamTransferLocked",
    "LecExecuteLegacyMttTransferLocked",
    "LecIoctlAcquireBufferedOneChannel", "LecIoctlAcquireNeitherOneChannel")
