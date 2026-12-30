<#
.SYNOPSIS
  Build and run the hardware-independent test of the interrupt service routine and its DPC.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
$env:CL = "/DLECS65_DMA_COMPLETION_HOST_TEST"
try {
    & (Join-Path $PSScriptRoot "build-extracted-test.ps1") -Name "test-interrupt-service" -SourceFile "Acquisition.c" -Functions @(
        "LecInterruptService", "LecInterruptDpc")
}
finally { Remove-Item Env:CL }
