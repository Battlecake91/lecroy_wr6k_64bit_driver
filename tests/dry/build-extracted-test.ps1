<#
.SYNOPSIS
  Build and run a host test against functions extracted from a driver source.
.DESCRIPTION
  The test includes the generated extracted.inc, so it runs the driver's own code
  and not a copy. Function order must satisfy C declaration order. A name can carry
  its own source file, as in "Driver.c:LecEnterIoctl".
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$Name,
    [Parameter(Mandatory=$true)][string[]]$Functions,
    [string]$SourceFile = "Ioctl.c"
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$test = Join-Path $PSScriptRoot "$Name.c"
$outDir = Join-Path $PSScriptRoot "build\$Name"
$exe = Join-Path $outDir "$Name.exe"
New-Item -Path $outDir -ItemType Directory -Force | Out-Null

$extracted = foreach ($entry in $Functions) {
    $file, $function = if ($entry.Contains(":")) { $entry.Split(":") } else { $SourceFile, $entry }
    $source = [IO.File]::ReadAllText((Join-Path $repo "driver\$file")).Replace("`r`n", "`n")
    $match = [regex]::Matches($source, "(?ms)^(?:static\n)?[A-Z0-9_]+\n$function\([^;{]*\)\n\{\n.*?^\}\n")
    if ($match.Count -ne 1) { throw "Expected one definition of $function, found $($match.Count)." }
    $match[0].Value
}
[IO.File]::WriteAllText((Join-Path $outDir "extracted.inc"), ($extracted -join "`n"), [Text.Encoding]::ASCII)

$arguments = "/nologo /W4 /WX /TC /I`"$outDir`" /Fe:`"$exe`" `"$test`""
$setup = ""
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { throw "Visual Studio vswhere.exe not found." }
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw "Visual Studio C++ tools not found." }
    $setup = "`"$(Join-Path $vs "VC\Auxiliary\Build\vcvars64.bat")`" >nul && "
}
& $env:ComSpec /d /s /c "$($setup)cd /d `"$outDir`" && cl $arguments"
if ($LASTEXITCODE -ne 0) { throw "$Name build failed." }
& $exe
if ($LASTEXITCODE -ne 0) { throw "$Name execution failed." }
