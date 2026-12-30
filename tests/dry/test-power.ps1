<#
.SYNOPSIS
  Build and run the hardware-independent test of the power handler.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
& (Join-Path $PSScriptRoot "build-extracted-test.ps1") -Name "test-power" -SourceFile "Device.c" -Functions @(
    "LecIsPowerDown", "LecS65Power")
