<#
.SYNOPSIS
  Build and run the hardware-independent test of the register sequence after sleep.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
& (Join-Path $PSScriptRoot "build-extracted-test.ps1") -Name "test-resume" -Functions @(
    "LecResolveRegister", "LecCommitLegacyInterruptMask", "LecAcknowledgeInterruptSources", "LecClearInterruptSources",
    "LecResetLegacyInterruptState", "LecRewriteIndexedShadow", "LecRestoreHardwareState", "LecIoctlSetThreeEvents", "LecPauseLegacyClient", "LecSignalLegacyResume",
    "Device.c:LecReleaseClientEvents", "Device.c:LecLegacyBuzzerPulse", "Device.c:LecStartBoard", "Device.c:LecRunLegacyStartupProbe")
