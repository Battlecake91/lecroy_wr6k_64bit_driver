<#
.SYNOPSIS
  Build and run the hardware-independent test of the client-chosen wait times.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
& (Join-Path $PSScriptRoot "build-extracted-test.ps1") -Name "test-legacy-wait" -Functions @(
    "LecLegacyDelay", "LecLegacyTimerWait", "LecLegacyTimerArmOrExtend")
