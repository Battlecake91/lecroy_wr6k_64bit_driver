# Hardware-independent recovery checks. No signing, install or device access.
[CmdletBinding()]
param([switch]$HostOnly, [switch]$BuildOnly, [switch]$Candidate)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($HostOnly -and $BuildOnly) { throw 'HostOnly and BuildOnly are mutually exclusive.' }
if ($Candidate -and (-not $BuildOnly -or $HostOnly)) { throw 'Candidate requires BuildOnly.' }
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Push-Location $repo
try {
    $head = (& git rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0) { throw 'Cannot establish source identity' }
    Write-Host "Recovery source: $head"
    $dirty = @(git status --porcelain --untracked-files=no)
    if ($LASTEXITCODE -ne 0 -or $dirty.Count -ne 0) {
        throw 'Tracked files must match the source commit before validation.'
    }
    $tests = @(
        'test-dma-layout.ps1',
        'test-dma-completion.ps1',
        'test-dma-transaction.ps1',
        'test-first-mam-experiment-gate.ps1',
        'test-sg-sync.ps1',
        'test-pnp-publication.ps1',
        'test-pnp-irp-lifetime.ps1'
    )
    if (-not $BuildOnly) {
        foreach ($test in $tests) {
            Write-Host "=== $test ==="
            & (Join-Path $PSScriptRoot $test)
            if (-not $?) { throw "$test failed" }
        }
        Write-Host 'HOST TESTS: PASS'
    } else {
        Write-Host 'HOST TESTS: SKIPPED (BuildOnly)'
    }
    if ($HostOnly) { return }

    $kit = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10'
    $version = '10.0.28000.0'
    foreach ($item in @("Include\$version\km\ntddk.h", "Lib\$version\km\x64\ntoskrnl.lib")) {
        if (-not (Test-Path (Join-Path $kit $item))) {
            throw "Required WDK $version component missing: $item"
        }
    }
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
    if (-not $msbuild) { throw 'MSBuild not found' }
    $configs = @('Debug','Release')
    $candidateProperty = '/p:LecRecoveryCandidate=false'
    $outputRoot = 'x64'
    $gate = 'launch gate closed'
    if ($Candidate) {
        $configs = @('Debug')
        $candidateProperty = '/p:LecRecoveryCandidate=true'
        $outputRoot = 'x64\RecoveryCandidate'
        $gate = 'bounded candidate, shared 100000 admissions; NOT AUTHORIZED FOR INSTALLATION'
    }
    foreach ($config in $configs) {
        Write-Host "=== BUILD $config x64 ($gate) ==="
        & $msbuild (Join-Path $repo 'LecS65AcqDrv.sln') /t:Rebuild /m:2 "/p:Configuration=$config" /p:Platform=x64 $candidateProperty /v:minimal
        if ($LASTEXITCODE -ne 0) { throw "$config build failed" }
        $sys = Join-Path $repo "$outputRoot\$config\LecS65AcqDrv.sys"
        if (-not (Test-Path $sys)) { throw "Missing $config SYS" }
        Get-FileHash -Algorithm SHA256 $sys | Format-List
    }
    Write-Host 'OFFLINE BUILDS: PASS (NOT FOR INSTALLATION)'
} finally {
    Pop-Location
}
