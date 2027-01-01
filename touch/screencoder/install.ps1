# Installs the sctouch package. -Uninstall goes back to the Windows mouse driver.
# Run elevated. Build first with build.ps1.
param([switch]$Uninstall)
$ErrorActionPreference = 'Stop'

function Get-ScDriver {
    Get-WindowsDriver -Online | Where-Object { $_.OriginalFileName -like '*\sctouch.inf' }
}

if ($Uninstall) {
    foreach ($d in Get-ScDriver) {
        pnputil /delete-driver $d.Driver /uninstall
    }
} else {
    pnputil /add-driver (Join-Path $PSScriptRoot 'build\package\sctouch.inf') /install
}
if ($LASTEXITCODE -eq 3010) { Write-Warning 'Restart required.' }
elseif ($LASTEXITCODE) { throw "pnputil failed ($LASTEXITCODE)" }
pnputil /scan-devices | Out-Null
Start-Sleep -Seconds 3
Get-PnpDevice -PresentOnly | Where-Object InstanceId -match 'VID_047A|VID_F055|VHF' |
    Format-Table Status, Class, FriendlyName, InstanceId -AutoSize
