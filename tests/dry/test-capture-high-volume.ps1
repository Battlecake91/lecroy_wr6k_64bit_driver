# Hardware-free high-volume test of the actual capture worker and native runner.
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$launcher = Join-Path $repo 'scripts\invoke-diagnostic-capture-install.ps1'
$runner = Join-Path $repo 'scripts\native-process.ps1'
$root = Join-Path ([IO.Path]::GetTempPath()) ('lec-capture-volume-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root | Out-Null
Write-Host "Evidence: $root"

# Load only the two worker functions, not the launcher's active entry point.
$tokens = $null
$parseErrors = $null
$ast = [System.Management.Automation.Language.Parser]::ParseFile($launcher, [ref]$tokens, [ref]$parseErrors)
if ($parseErrors.Count -ne 0) { throw 'Launcher parse failed' }
foreach ($name in @('Start-CaptureJob','Complete-CaptureJob')) {
    $definitions = @($ast.FindAll({
        param($node)
        $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and
            $node.Name -eq $name
    }, $false))
    if ($definitions.Count -ne 1) { throw "Expected one $name definition" }
    . ([scriptblock]::Create($definitions[0].Extent.Text))
}

$script:CaptureInvocations = 0
$CaptureDurationSeconds = 120
$CaptureShutdownGraceSeconds = 15
$lines = 150000
$child = @'
for ($i = 0; $i -lt 150000; $i++) {
    [Console]::Out.WriteLine(('{0:D6} {1}' -f $i, ('X' * 96)))
}
[Console]::Error.WriteLine('VOLUME TEST COMPLETE')
'@
$encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($child))
$log = Join-Path $root 'capture-child.log'
$liveOut = Join-Path $root 'capture-live.stdout.txt'
$liveErr = Join-Path $root 'capture-live.stderr.txt'
$processInfo = Join-Path $root 'capture-process.txt'
$resultPath = Join-Path $root 'capture-worker.result.json'
$job = $null
try {
    $job = Start-CaptureJob -Executable (Join-Path $PSHOME 'powershell.exe') -Arguments @(
        '-NoProfile','-NonInteractive','-EncodedCommand',$encoded
    ) -WorkingDirectory $root -LogPath $log -RunnerPath $runner -LiveStdOutPath $liveOut -LiveStdErrPath $liveErr -ProcessInfoPath $processInfo -WorkerResultPath $resultPath
    $result = Complete-CaptureJob -Job $job -WorkerResultPath $resultPath -TimeoutSeconds 165
    if ($result.StreamDrainTimedOut -or $script:CaptureInvocations -ne 1) {
        throw 'Capture worker contract mismatch'
    }
    $expected = New-Object System.Text.StringBuilder
    for ($i = 0; $i -lt $lines; $i++) {
        [void]$expected.AppendLine(('{0:D6} {1}' -f $i, ('X' * 96)))
    }
    $expectedText = $expected.ToString()
    if ([IO.File]::ReadAllText($liveOut) -cne $expectedText -or
        [IO.File]::ReadAllText($log + '.stdout.txt') -cne $expectedText) {
        throw 'High-volume stdout mismatch'
    }
    $expectedError = 'VOLUME TEST COMPLETE' + [Environment]::NewLine
    if ([IO.File]::ReadAllText($liveErr) -cne $expectedError -or
        [IO.File]::ReadAllText($log + '.stderr.txt') -cne $expectedError) {
        throw 'High-volume stderr mismatch'
    }
    $info = [IO.File]::ReadAllText($processInfo)
    foreach ($stage in @('WaitReturned','JobCloseReturned','StdoutDrained','StderrDrained','SnapshotCompleted','DisposeCompleted')) {
        if ($info -notmatch ('(?m)^Stage=' + $stage + ' UTC=')) {
            throw "Missing finalization stage: $stage"
        }
    }
    Write-Host "HIGH VOLUME CAPTURE PASS: $lines lines, $((Get-Item $liveOut).Length) bytes"
    Get-Content $resultPath
    Get-Content $processInfo
}
finally {
    if ($null -ne $job) {
        if ($job.State -eq 'Running') { Stop-Job -Job $job }
        Remove-Job -Job $job -Force
    }
}
