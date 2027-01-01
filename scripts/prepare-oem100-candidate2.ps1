# Local preparation only. Reads the installed baseline; signs copies with
# the existing exact test certificate. No PnP/BCD/trust-store changes.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$UnsignedDir,
    [Parameter(Mandatory)][ValidatePattern('^[0-9a-fA-F]{64}$')][string]$ManifestSha256,
    [string]$BaselineArchive = "$env:USERPROFILE\Lecroy-candidate1-prepared\rollback-oem100",
    [string]$OutputDir = "$env:USERPROFILE\Lecroy-candidate2-prepared"
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$thumb = 'DBB8F215BE00ACA1D6F7D258773DBE8748387D90'
$baseline = [ordered]@{
    'LecS65AcqDrv.sys' = '4EB0BA4165F38D7FB9C539A2A0ACA060647D47BBBF3293DA99A7CFB5F583B687'
    'LecS65AcqDrv.inf' = 'C271BBA926667BEB378FDE39AA226CEAA4680AF5A21519A5F26E3A814E7C0E16'
    'LecS65AcqDrv.cat' = 'DD2941EA62DB3CAD0F0FB447DE5C8B390A142C46895EB9A7FA0035462BB8CF18'
}
function Assert-Hash([string]$Path, [string]$Expected) {
    $actual = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
    if ($actual -ne $Expected) { throw "SHA256 mismatch: $Path ($actual)" }
}
function Invoke-Checked([string]$Exe, [string[]]$Arguments) {
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Exe failed: $LASTEXITCODE" }
}
function Find-KitTool([string]$Name, [string]$Architecture) {
    $bin = Join-Path ([Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) 'Windows Kits\10\bin'
    $tool = Get-ChildItem -LiteralPath $bin -Directory |
        Where-Object { $_.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
        Sort-Object { [version]$_.Name } -Descending |
        ForEach-Object { Join-Path $_.FullName "$Architecture\$Name" } |
        Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } |
        Select-Object -First 1
    if (-not $tool) { throw "Missing installed WDK tool: $Name" }
    return $tool
}
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Elevated PowerShell required to read baseline package and access the existing machine signing key.'
}
$UnsignedDir = (Resolve-Path -LiteralPath $UnsignedDir).Path
$BaselineArchive = (Resolve-Path -LiteralPath $BaselineArchive).Path
$OutputDir = [IO.Path]::GetFullPath($OutputDir)
if (Test-Path -LiteralPath $OutputDir) { throw 'Output exists; preserve evidence and choose a new empty output path.' }
$manifestPath = Join-Path $UnsignedDir 'candidate-manifest.json'
Assert-Hash $manifestPath $ManifestSha256
$m = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
if ($m.schema -ne 1 -or $m.candidate -ne 'oem100-candidate2' -or
    $m.driver_source -ne '0fe524ceab41c5adfa8d1adad05d9528e41acea4' -or
    $m.driver_version -ne '0.2026.1202.2' -or $m.normal_retirement -ne 1) {
    throw 'Unexpected candidate manifest.'
}
foreach ($name in @('LecS65AcqDrv.sys','LecS65AcqDrv.inf')) {
    $entry = $m.files.PSObject.Properties[$name]
    if (-not $entry -or $entry.Value -notmatch '^[0-9a-fA-F]{64}$') { throw "Invalid manifest entry: $name" }
    Assert-Hash (Join-Path $UnsignedDir $name) $entry.Value
}
# Passive Windows metadata; no IOCTL to the acquisition board.
$previous = Join-Path $env:USERPROFILE 'Lecroy-candidate1-prepared\candidate1-signed'
Assert-Hash (Join-Path $previous 'LecS65AcqDrv.sys') '048B76AD012E0E9F4F4410B7FB76BA0ABE5FC618015767210FEA09078D5DA1A6'
Assert-Hash (Join-Path $previous 'LecS65AcqDrv.inf') '112151E12272A4C2ABA9E9CF60930AE9C9277715CD7CFA6F9BA4B9336C017C6C'
Assert-Hash (Join-Path $previous 'LecS65AcqDrv.cat') '53226B08025DBA7C2DF1239143153A80C413723382BA08954EDA828FDDEC2C62'
$ram = [uint64]((Get-CimInstance Win32_PhysicalMemory | Measure-Object Capacity -Sum).Sum)
if ($ram -ne 8589934592) { throw "Expected installed 8 GiB RAM; found $ram bytes." }
$devices = @(Get-PnpDevice -PresentOnly | Where-Object InstanceId -like 'PCI\VEN_1570&DEV_0005*')
if ($devices.Count -ne 1 -or $devices[0].Status -ne 'OK') { throw 'Expected exactly one healthy LeCroy PCI device.' }
$device = $devices[0]
$drivers = @(Get-CimInstance Win32_PnPSignedDriver | Where-Object DeviceID -eq $device.InstanceId)
if ($drivers.Count -ne 1 -or $drivers[0].InfName -ne 'oem115.inf' -or
    $drivers[0].DriverVersion -ne '0.2026.1201.1') { throw 'Installed PnP package is not candidate 1.' }
$installedSys = Join-Path $env:SystemRoot 'System32\drivers\LecS65AcqDrv.sys'
Assert-Hash $installedSys '048B76AD012E0E9F4F4410B7FB76BA0ABE5FC618015767210FEA09078D5DA1A6'
Assert-Hash (Join-Path $env:SystemRoot 'INF\oem100.inf') $baseline['LecS65AcqDrv.inf']
$storeInfo = Get-WindowsDriver -Online -Driver oem100.inf
$storeInf = $storeInfo.OriginalFileName
if (-not $storeInf -or -not (Test-Path -LiteralPath $storeInf -PathType Leaf)) { throw 'Cannot resolve reference Driver Store INF.' }
$storeDir = Split-Path -Parent $storeInf
foreach ($name in $baseline.Keys) {
    $path = if ($name.EndsWith('.inf')) { $storeInf } else { Join-Path $storeDir $name }
    Assert-Hash $path $baseline[$name]
}
# Independently verify the private archive by content, not by guessed file names.
$archiveFiles = @(Get-ChildItem -LiteralPath $BaselineArchive -File -Recurse)
$archiveMatches = @{}
foreach ($name in $baseline.Keys) {
    $ext = [IO.Path]::GetExtension($name)
    $match = @($archiveFiles | Where-Object Extension -eq $ext | Where-Object {
        (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash -eq $baseline[$name]
    })
    if ($match.Count -lt 1) { throw "Reference archive missing exact $name" }
    $archiveMatches[$name] = $match[0].FullName
}
$cert = Get-Item -LiteralPath "Cert:\LocalMachine\My\$thumb"
$now = Get-Date
if (-not $cert.HasPrivateKey -or $cert.Subject -ne 'CN=LecS65 x64 Test' -or
    $now -lt $cert.NotBefore -or $now -gt $cert.NotAfter) { throw 'Existing exact signing certificate is unavailable or invalid.' }
foreach ($store in @('Root','TrustedPublisher')) {
    if (-not (Test-Path -LiteralPath "Cert:\LocalMachine\$store\$thumb")) {
        throw "Expected existing trust in $store is absent. No trust-store modification performed."
    }
}
$signtool = Find-KitTool 'signtool.exe' 'x64'
$inf2cat = Find-KitTool 'Inf2Cat.exe' 'x86'
$rollback = Join-Path $OutputDir 'rollback-oem100'
$package = Join-Path $OutputDir 'candidate2-signed'
New-Item -ItemType Directory -Path $rollback -Force | Out-Null
New-Item -ItemType Directory -Path $package | Out-Null
foreach ($name in $baseline.Keys) {
    $target = Join-Path $rollback $name
    Copy-Item -LiteralPath $archiveMatches[$name] -Destination $target
    Assert-Hash $target $baseline[$name]
}
foreach ($name in @('LecS65AcqDrv.sys','LecS65AcqDrv.inf')) {
    Copy-Item -LiteralPath (Join-Path $UnsignedDir $name) -Destination $package
    Assert-Hash (Join-Path $package $name) ($m.files.PSObject.Properties[$name].Value)
}
$sys = Join-Path $package 'LecS65AcqDrv.sys'
$inf = Join-Path $package 'LecS65AcqDrv.inf'
$cat = Join-Path $package 'LecS65AcqDrv.cat'
Invoke-Checked $signtool @('sign','/fd','SHA256','/sm','/s','My','/sha1',$thumb,$sys)
Invoke-Checked $inf2cat @("/driver:$package",'/os:10_X64','/verbose')
if (-not (Test-Path -LiteralPath $cat -PathType Leaf)) { throw 'Catalog missing.' }
Invoke-Checked $signtool @('sign','/fd','SHA256','/sm','/s','My','/sha1',$thumb,$cat)
foreach ($path in @($sys,$cat)) {
    Invoke-Checked $signtool @('verify','/pa','/v',$path)
    $sig = Get-AuthenticodeSignature -LiteralPath $path
    if ($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Thumbprint -ne $thumb) {
        throw "Unexpected signature: $path"
    }
}
Invoke-Checked $signtool @('verify','/pa','/v','/c',$cat,$sys)
Invoke-Checked $signtool @('verify','/pa','/v','/c',$cat,$inf)
Assert-Hash $inf ($m.files.PSObject.Properties['LecS65AcqDrv.inf'].Value)
# Recheck baseline file and retained copy after preparation.
Assert-Hash $installedSys '048B76AD012E0E9F4F4410B7FB76BA0ABE5FC618015767210FEA09078D5DA1A6'
$record = [ordered]@{
    source = $m.driver_source
    candidate_manifest_sha256 = $ManifestSha256.ToUpperInvariant()
    run_id = $m.run_id
    run_attempt = $m.run_attempt
    candidate_version = $m.driver_version
    signer_thumbprint = $thumb
    installed_ram_bytes = $ram
    current_inf = $drivers[0].InfName
    current_version = $drivers[0].DriverVersion
    baseline_inf = 'oem100.inf'
    baseline_version = '0.2026.930.54'
    baseline_hashes = $baseline
    signed_hashes = [ordered]@{}
    installation_performed = $false
}
foreach ($name in $baseline.Keys) {
    $record.signed_hashes[$name] = (Get-FileHash -LiteralPath (Join-Path $package $name) -Algorithm SHA256).Hash
}
$recordPath = Join-Path $OutputDir 'preparation-result.json'
$record | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $recordPath -Encoding ASCII
Get-Content -LiteralPath $recordPath
Write-Host "PREPARATION_PASS: $OutputDir"
Write-Host 'NO INSTALLATION OR HARDWARE TEST PERFORMED'
