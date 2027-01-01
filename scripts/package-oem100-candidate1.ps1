# CI build/package only. No signing, staging, installation or hardware access.
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true') { throw 'CI-only packaging script.' }
$repo = Split-Path -Parent $PSScriptRoot
$source = 'fff68012523956c06395544dfda9e18b1ec5f205'
$version = '0.2026.1201.1'
$driverDate = '12/01/2026'
Push-Location $repo
try {
    & git diff --exit-code $source HEAD -- driver include LecS65AcqDrv.sln scripts/build-oem100-ci.ps1
    if ($LASTEXITCODE -ne 0) { throw 'Driver or build source differs from the validated revision.' }
    & git diff --exit-code HEAD -- driver include LecS65AcqDrv.sln scripts/build-oem100-ci.ps1
    if ($LASTEXITCODE -ne 0) { throw 'Dirty driver source.' }
    $packagingCommit = (& git rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0) { throw 'Cannot determine packaging commit.' }
    & (Join-Path $PSScriptRoot 'build-oem100-ci.ps1')
    # Validated script rebuilds mode=0 first and mode=1 last.
    $sys = Join-Path $repo 'x64\Release\LecS65AcqDrv.sys'
    $out = Join-Path $repo 'candidate1-unsigned'
    if (Test-Path -LiteralPath $out) { throw 'Refusing to overwrite an existing candidate.' }
    New-Item -ItemType Directory -Path $out | Out-Null
    Copy-Item -LiteralPath $sys -Destination $out
    $inf = Get-Content -LiteralPath (Join-Path $repo 'driver\LecS65AcqDrv.inf') -Raw
    if ([regex]::Matches($inf, '(?m)^DriverVer=[^\r\n]+').Count -ne 1) { throw 'Unexpected INF version field.' }
    $inf = [regex]::Replace($inf, '(?m)^DriverVer=[^\r\n]+', "DriverVer=$driverDate,$version")
    $infPath = Join-Path $out 'LecS65AcqDrv.inf'
    [IO.File]::WriteAllText($infPath, $inf, [Text.Encoding]::ASCII)
    $sysPath = Join-Path $out 'LecS65AcqDrv.sys'
    $manifest = [ordered]@{
        schema = 1
        candidate = 'oem100-candidate1'
        driver_source = $source
        packaging_commit = $packagingCommit
        run_id = $env:GITHUB_RUN_ID
        run_attempt = $env:GITHUB_RUN_ATTEMPT
        configuration = 'Release x64'
        normal_retirement = 1
        driver_version = $version
        driver_date = $driverDate
        wdk = '10.0.28000.2526'
        files = [ordered]@{
            'LecS65AcqDrv.sys' = (Get-FileHash -LiteralPath $sysPath -Algorithm SHA256).Hash
            'LecS65AcqDrv.inf' = (Get-FileHash -LiteralPath $infPath -Algorithm SHA256).Hash
        }
    }
    $manifestPath = Join-Path $out 'candidate-manifest.json'
    $manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $manifestPath -Encoding ASCII
    Write-Host "CANDIDATE_SYS_SHA256=$($manifest.files['LecS65AcqDrv.sys'])"
    Write-Host "CANDIDATE_INF_SHA256=$($manifest.files['LecS65AcqDrv.inf'])"
    Write-Host "CANDIDATE_MANIFEST_SHA256=$((Get-FileHash -LiteralPath $manifestPath -Algorithm SHA256).Hash)"
    Write-Host "CANDIDATE_BYTES=$((Get-Item -LiteralPath $sysPath).Length)"
    Write-Host 'UNSIGNED_ONLY_NO_INSTALL'
}
finally { Pop-Location }
