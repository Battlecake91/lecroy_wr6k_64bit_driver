<#
.SYNOPSIS
  Build and run the hardware-independent test of transfer ownership and interrupt masking.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
& (Join-Path $PSScriptRoot "build-extracted-test.ps1") -Name "test-transfer-ownership" -SourceFile "Acquisition.c" -Functions @(
    "LecFreeMdlChain", "LecFreeTransfer", "LecBuildSourceMdlChain", "LecPinTransfer", "LecUnpinTransfer",
    "LecRegisterTransfer", "LecFindTransferOwned", "LecUnregisterTransfer", "LecReleaseTransfersForFile",
    "LecReleaseAllTransfers", "LecMaskInterruptsSynchronized", "LecMaskHardwareInterrupts", "LecDisconnectInterrupt")
