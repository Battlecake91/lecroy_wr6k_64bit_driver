param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Debug",
    [switch]$BuildLecdiag,
    [switch]$BuildLecwatch,
    [switch]$PnpStatusDiagnostics,
    [switch]$WdmV3MamDma,
    [switch]$WdmV3MttDma,
    [switch]$FirstMamExperimentOnly,
    [ValidateRange(0, 1000000)]
    [int]$MamLaunchLimit = 0,
    [switch]$Rebuild
)

$ErrorActionPreference = "Stop"

if ($WdmV3MttDma -and (-not $WdmV3MamDma -or $FirstMamExperimentOnly -or $MamLaunchLimit -le 0)) {
    throw "WdmV3MttDma requires WdmV3MamDma and a positive shared MamLaunchLimit, without FirstMamExperimentOnly."
}

if ($FirstMamExperimentOnly -and -not $WdmV3MamDma) {
    throw "FirstMamExperimentOnly requires WdmV3MamDma."
}
if ($MamLaunchLimit -gt 0 -and -not $WdmV3MamDma) {
    throw "MamLaunchLimit requires WdmV3MamDma."
}
if ($MamLaunchLimit -gt 0 -and $FirstMamExperimentOnly) {
    throw "MamLaunchLimit and FirstMamExperimentOnly are mutually exclusive."
}

$repo = Split-Path -Parent $PSScriptRoot
$solution = Join-Path $repo "LecS65AcqDrv.sln"
$sys = Join-Path $repo ("x64\{0}\LecS65AcqDrv.sys" -f $Configuration)

if (-not (Test-Path $solution)) {
    throw "Solution not found: $solution"
}

function Find-MSBuild {
    $cmd = Get-Command msbuild.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) {
        throw "msbuild.exe is not in PATH and vswhere.exe was not found."
    }

    $path = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1
    if (-not $path) {
        throw "MSBuild was not found. Install Visual Studio/Build Tools with Desktop C++ and WDK support."
    }

    return $path
}

$msbuild = Find-MSBuild
Write-Host "MSBuild:"
Write-Host "  $msbuild"
Write-Host "Building $Configuration | x64..."
$target = if ($Rebuild) { 'Rebuild' } else { 'Build' }

& $msbuild $solution /m "/t:$target" "/p:Configuration=$Configuration" `
    "/p:Platform=x64" `
    ("/p:LecPnpStatusDiagnostics={0}" -f $PnpStatusDiagnostics.IsPresent.ToString().ToLowerInvariant()) `
    ("/p:LecWdmV3MamDma={0}" -f $WdmV3MamDma.IsPresent.ToString().ToLowerInvariant()) `
    ("/p:LecWdmV3MttDma={0}" -f $WdmV3MttDma.IsPresent.ToString().ToLowerInvariant()) `
    ("/p:LecFirstMamExperimentOnly={0}" -f $FirstMamExperimentOnly.IsPresent.ToString().ToLowerInvariant()) `
    ("/p:LecMamLaunchLimit={0}" -f $MamLaunchLimit) `
    /nologo
if ($LASTEXITCODE -ne 0) {
    throw "Driver build failed with exit code $LASTEXITCODE."
}

if (-not (Test-Path $sys)) {
    throw "Build succeeded but driver output was not found: $sys"
}

Write-Host ""
Write-Host "Driver built:"
Write-Host "  $sys"

if ($BuildLecdiag) {
    Write-Host ""
    Write-Host "Building lecdiag..."
    & (Join-Path $PSScriptRoot "build-lecdiag.ps1")
    if ($LASTEXITCODE -ne 0) {
        throw "lecdiag build failed with exit code $LASTEXITCODE."
    }
}


if ($BuildLecwatch) {
    Write-Host ""
    Write-Host "Building lecwatch..."
    & (Join-Path $PSScriptRoot "build-lecwatch.ps1")
    if ($LASTEXITCODE -ne 0) {
        throw "lecwatch build failed with exit code $LASTEXITCODE."
    }
}
