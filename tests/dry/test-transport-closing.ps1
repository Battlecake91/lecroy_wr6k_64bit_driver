<#
.SYNOPSIS
  Build and run the hardware-independent test of board messages while the device closes.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
& (Join-Path $PSScriptRoot "build-extracted-test.ps1") -Name "test-transport-closing" -Functions @(
    "LecGetBar1Register", "LecTransportPoll", "LecTransportWaitTxIdle", "LecTransportSend", "LecTransportReceive")
