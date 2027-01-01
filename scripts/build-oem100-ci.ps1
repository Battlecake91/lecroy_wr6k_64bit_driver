# CI-only compile and link validation. Never signs, installs or runs a driver.
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = Join-Path $env:RUNNER_TEMP 'oem100-wdk'
New-Item -ItemType Directory -Force -Path $root | Out-Null
& nuget.exe install Microsoft.Windows.WDK.x64 -Version 10.0.28000.2526 -OutputDirectory $root -Source https://api.nuget.org/v3/index.json -NonInteractive -DirectDownload
if ($LASTEXITCODE -ne 0) { throw 'WDK NuGet restore failed.' }

$wdk = Join-Path $root 'Microsoft.Windows.WDK.x64.10.0.28000.2526'
$kmHeader = Get-ChildItem -LiteralPath $wdk -Recurse -Filter ntddk.h |
    Where-Object { $_.Directory.Name -eq 'km' } | Select-Object -First 1
$kmLib = Get-ChildItem -LiteralPath $wdk -Recurse -Filter ntoskrnl.lib |
    Where-Object { $_.Directory.Name -eq 'x64' } | Select-Object -First 1
$sharedHeader = Get-ChildItem -LiteralPath $root -Recurse -Filter ntdef.h |
    Where-Object { $_.Directory.Name -eq 'shared' } | Select-Object -First 1
if (-not $kmHeader -or -not $kmLib -or -not $sharedHeader) {
    throw 'Required WDK kernel headers/libraries or matching SDK shared headers were not found.'
}
foreach ($library in @('ntoskrnl.lib', 'hal.lib', 'wmilib.lib', 'wdmsec.lib', 'bufferoverflowfastfailk.lib')) {
    if (-not (Test-Path (Join-Path $kmLib.Directory.FullName $library))) {
        throw "Missing WDK library: $library"
    }
}

$kits = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Include'
$sdk = Get-ChildItem -LiteralPath $kits -Directory |
    Where-Object { (Test-Path (Join-Path $_.FullName 'ucrt')) -and (Test-Path (Join-Path $_.FullName 'um')) } |
    Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
if (-not $sdk) { throw 'No installed MSVC-compatible Windows SDK found.' }
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$msbuild = & $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild not found.' }
$repo = Split-Path -Parent $PSScriptRoot
$solution = Join-Path $repo 'LecS65AcqDrv.sln'
Write-Host "WDK km: $($kmHeader.Directory.FullName)"
Write-Host "WDK libs: $($kmLib.Directory.FullName)"
Write-Host "SDK shared: $($sharedHeader.Directory.FullName)"
Write-Host "MSVC project SDK: $($sdk.Name)"
foreach ($mode in @(0, 1)) {
    Write-Host "Compile-only normal retirement policy=$mode"
    $buildArgs = @(
        $solution, '/m', '/t:Rebuild', '/nologo', '/p:Configuration=Release', '/p:Platform=x64',
        "/p:WindowsTargetPlatformVersion=$($sdk.Name)",
        "/p:LecWdkKmInclude=$($kmHeader.Directory.FullName)",
        "/p:LecWdkSharedInclude=$($sharedHeader.Directory.FullName)",
        "/p:LecWdkKmLib=$($kmLib.Directory.FullName)",
        "/p:LecDmaNormalRetirement=$mode"
    )
    & $msbuild @buildArgs
    if ($LASTEXITCODE -ne 0) { throw "Kernel compile/link failed for mode $mode" }
    $sys = Join-Path $repo 'x64\Release\LecS65AcqDrv.sys'
    if (-not (Test-Path $sys)) { throw 'Expected SYS output missing.' }
    Write-Host "WDK_BUILD_PASS mode=$mode bytes=$((Get-Item $sys).Length) sha256=$((Get-FileHash $sys -Algorithm SHA256).Hash)"
}
# The review build is intentionally not uploaded, signed or installed.
