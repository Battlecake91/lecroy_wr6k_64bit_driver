<#
.SYNOPSIS
  Build and run the hardware-independent CFDC2110 roll-mode command test.
.DESCRIPTION
  Extracts the packet gate and handler from driver/Ioctl.c, so the test runs the
  driver's own code and not a copy.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$test = Join-Path $PSScriptRoot "test-cfdc2110-roll.c"
$outDir = Join-Path $PSScriptRoot "build\test-cfdc2110-roll"
$exe = Join-Path $outDir "test-cfdc2110-roll.exe"
New-Item -Path $outDir -ItemType Directory -Force | Out-Null

$source = [IO.File]::ReadAllText((Join-Path $repo "driver\Ioctl.c")).Replace("`r`n", "`n")
$extracted = foreach ($name in @(
        "LecGetBar1Register", "LecResolveRegister", "LecReadU16", "LecReadU32",
        "LecWriteU16", "LecWriteU32", "LecWriteRollDivider", "LecReadRollCounter",
        "LecIsStructurallySupportedCfDc2110", "LecIoctlCfDc2110")) {
    $match = [regex]::Matches($source, "(?ms)^static\n[A-Z]+\n$name\(\n.*?^\}\n")
    if ($match.Count -ne 1) { throw "Expected one definition of $name, found $($match.Count)." }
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
if ($LASTEXITCODE -ne 0) { throw "CFDC2110 roll test build failed." }
& $exe
if ($LASTEXITCODE -ne 0) { throw "CFDC2110 roll test execution failed." }
