# Builds, signs and packages sctouch. Installs nothing.
$ErrorActionPreference = 'Stop'
$src = $PSScriptRoot
$out = Join-Path $src 'build'
$pkg = Join-Path $out 'package'
New-Item -ItemType Directory -Force $pkg | Out-Null

$kit = 'C:\Program Files (x86)\Windows Kits\10'
$ver = '10.0.28000.0'
$vc = 'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC\14.44.35207'
$cl = "$vc\bin\Hostx64\x64\cl.exe"
$link = "$vc\bin\Hostx64\x64\link.exe"

& $cl /nologo /c /kernel /W4 /WX /O2 /GS /Zi /wd4201 /wd4214 /wd4324 `
    /D_AMD64_ /DAMD64 /D_WIN64 /D_WIN32_WINNT=0x0A00 /DNTDDI_VERSION=0x0A000008 `
    /DKMDF_VERSION_MAJOR=1 /DKMDF_VERSION_MINOR=31 /DPOOL_ZERO_DOWN_LEVEL_SUPPORT `
    "/I$kit\Include\$ver\km" "/I$kit\Include\$ver\shared" "/I$kit\Include\$ver\km\crt" `
    "/I$kit\Include\wdf\kmdf\1.31" "/Fo$out\sctouch.obj" "/Fd$out\sctouch.pdb" "$src\sctouch.c"
if ($LASTEXITCODE) { throw "compile failed ($LASTEXITCODE)" }

& $link /nologo /WX /DRIVER /SUBSYSTEM:NATIVE /ENTRY:FxDriverEntry /NODEFAULTLIB /DEBUG /INCREMENTAL:NO `
    "/OUT:$pkg\sctouch.sys" "/PDB:$out\sctouch.sys.pdb" `
    "/LIBPATH:$kit\Lib\$ver\km\x64" "/LIBPATH:$kit\Lib\wdf\kmdf\x64\1.31" `
    ntoskrnl.lib hal.lib wdfldr.lib wdfdriverentry.lib vhfkm.lib hidparse.lib bufferoverflowfastfailk.lib `
    "$out\sctouch.obj"
if ($LASTEXITCODE) { throw "link failed ($LASTEXITCODE)" }

Copy-Item "$src\sctouch.inf" $pkg -Force
$cert = Get-ChildItem Cert:\LocalMachine\My | Where-Object Subject -eq 'CN=LecS65 x64 Test' | Select-Object -First 1
if (-not $cert) { throw 'test certificate not found' }
$signtool = "$kit\bin\$ver\x64\signtool.exe"
& $signtool sign /fd SHA256 /sm /s My /sha1 $cert.Thumbprint "$pkg\sctouch.sys"
if ($LASTEXITCODE) { throw 'signing sys failed' }
Remove-Item "$pkg\sctouch.cat" -ErrorAction SilentlyContinue
& "$kit\bin\$ver\x86\Inf2Cat.exe" "/driver:$pkg" /os:10_VB_X64 /uselocaltime
if ($LASTEXITCODE) { throw 'Inf2Cat failed' }
& $signtool sign /fd SHA256 /sm /s My /sha1 $cert.Thumbprint "$pkg\sctouch.cat"
if ($LASTEXITCODE) { throw 'signing cat failed' }
& $signtool verify /pa "$pkg\sctouch.sys" "$pkg\sctouch.cat"
if ($LASTEXITCODE) { throw 'verify failed' }
Get-ChildItem $pkg | Format-Table Name, Length

