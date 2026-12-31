<#
.SYNOPSIS
  Build and run the hardware-independent test of sleep, resume and shutdown.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
& (Join-Path $PSScriptRoot "build-extracted-test.ps1") -Name "test-power" -SourceFile "Power.c" -Functions @(
    "Driver.c:LecCloseIoAdmission", "Driver.c:LecOpenIoAdmission", "Driver.c:LecEnterIoctl", "Driver.c:LecLeaveIoctl", "Driver.c:LecS65Cleanup",
    "LecPowerDown", "LecPowerUpDelay", "LecPowerUp", "LecPowerUpWorker", "LecDevicePoweredUp", "LecDevicePowerDone",
    "LecRequestDevicePower", "LecPowerUpRetryWorker", "LecSystemWorking", "LecForwardPowerUp", "LecSetPower", "LecS65Power")
