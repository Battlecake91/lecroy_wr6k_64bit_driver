<#
.SYNOPSIS
  Validate or execute one diagnostic capture/installation attempt.
.DESCRIPTION
  This fail-closed launcher has explicit modes. Preflight is passive.
  CaptureQualification may start only the pinned capture executable.
  InstallWithCapture may invoke the pinned PnPUtil executable at most once,
  and only after capture readiness. RestartWithCapture may invoke exactly one
  pinned PnPUtil restart for the exact device instance. NoLaunchWithCapture
  may invoke exactly one pinned no-launch runner after live kernel capture is
  ready. Real XStreamWithCapture may invoke exactly one pinned lossless
  user-mode tracer/orchestrator after live kernel capture is ready; that
  orchestrator invokes the pinned single-waveform observer once. XStreamGuiWithCapture
  traces one normal GUI startup without invoking that observer. The launcher never
  elevates itself, retries, rolls back or changes system policy.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)]
    [ValidateSet('Preflight', 'CaptureQualification', 'InstallWithCapture',
        'RestartWithCapture', 'NoLaunchWithCapture', 'XStreamWithCapture', 'XStreamGuiWithCapture')]
    [string]$Mode,
    [Parameter(Mandatory=$true)][string]$RepositoryRoot,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$ExpectedLauncherCommit,
    [Parameter(Mandatory=$true)][string]$PackageRoot,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[0-9a-fA-F]{64}$')][string]$ExpectedManifestHash,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$ExpectedPackageWorkflowCommit,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$ExpectedDriverSourceCommit,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$ExpectedDriverTree,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$ExpectedIncludeTree,
    [Parameter(Mandatory=$true)][string]$ExpectedDriverVer,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$ExpectedCertificateThumbprint,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[0-9a-fA-F]{64}$')][string]$ExpectedInfHash,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[0-9a-fA-F]{64}$')][string]$ExpectedCatHash,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[0-9a-fA-F]{64}$')][string]$ExpectedSysHash,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[0-9a-fA-F]{64}$')][string]$ExpectedPdbHash,
    [Parameter(Mandatory=$true)][string]$DebugViewPath,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[0-9a-fA-F]{64}$')][string]$ExpectedDebugViewHash,
    [Parameter(Mandatory=$true)][string]$EvidenceRoot,
    [string]$AuthorizationId,
    [switch]$AuthorizeKernelCapture,
    [switch]$AuthorizeInstallation,
    [switch]$AuthorizePnpRestart,
    [switch]$AuthorizeNoLaunch,
    [switch]$AuthorizeXStream,
    [switch]$AuthorizeBatch35SixteenAdmissionStartup,
    [switch]$ConfirmPhysicalDiskDisconnected,
    [string]$PnPUtilPath,
    [ValidatePattern('^$|^[0-9a-fA-F]{64}$')][string]$ExpectedPnPUtilHash,
    [string]$NoLaunchRunnerPath,
    [ValidatePattern('^$|^[0-9a-fA-F]{64}$')]
    [string]$ExpectedNoLaunchRunnerHash,
    [string]$NoLaunchExecutablePath,
    [ValidatePattern('^$|^[0-9a-fA-F]{64}$')]
    [string]$ExpectedNoLaunchExecutableHash,
    [string]$XStreamRunnerPath,
    [ValidatePattern('^$|^[0-9a-fA-F]{64}$')]
    [string]$ExpectedXStreamRunnerHash,
    [string]$XStreamExecutablePath,
    [ValidatePattern('^$|^[0-9a-fA-F]{64}$')]
    [string]$ExpectedXStreamExecutableHash,
    [string]$XStreamWaveformRunnerPath,
    [ValidatePattern('^$|^[0-9a-fA-F]{64}$')]
    [string]$ExpectedXStreamWaveformRunnerHash,
    [string]$XStreamTraceLauncherPath,
    [ValidatePattern('^$|^[0-9a-fA-F]{64}$')]
    [string]$ExpectedXStreamTraceLauncherHash,
    [string]$XStreamTraceHookPath,
    [ValidatePattern('^$|^[0-9a-fA-F]{64}$')]
    [string]$ExpectedXStreamTraceHookHash,
    [string]$XStreamTraceValidatorPath,
    [ValidatePattern('^$|^[0-9a-fA-F]{64}$')]
    [string]$ExpectedXStreamTraceValidatorHash,
    [ValidateRange(30, 600)][int]$XStreamTimeoutSeconds = 240,
    [ValidateRange(1, 3600)][int]$CaptureDurationSeconds = 300,
    [ValidateRange(1, 120)][int]$CaptureReadinessTimeoutSeconds = 60,
    [ValidateRange(1, 120)][int]$CaptureShutdownGraceSeconds = 15,
    [ValidateRange(100, 5000)][int]$CaptureStabilityMilliseconds = 500,
    [string]$DeviceInstanceId =
        'PCI\VEN_1570&DEV_0005&SUBSYS_00000000&REV_00\4&39FD0A79&0&08F0',
    [string]$ExpectedCurrentInf = 'oem17.inf',
    [string]$ExpectedCurrentVersion = '0.2026.1017.1',
    [ValidatePattern('^[0-9a-fA-F]{64}$')]
    [string]$ExpectedCurrentSysHash =
        'F760E77BF4DF973379207F2130362E6E16A05FF17C3F4B81441CC0802B02F25D',
    [switch]$TestMode,
    [switch]$AllowNonElevatedTestMode,
    [string]$MockStatePath,
    [switch]$MockExistingCollector,
    [ValidateSet('', 'AfterEvidenceInitialization', 'BeforeCaptureStart')]
    [string]$FailureInjection = ''
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$script:EvidenceInitialized = $false
$script:StdoutPath = $null
$script:StderrPath = $null
$script:ExceptionPath = $null
$script:ResultPath = $null
$script:CaptureJob = $null
$script:CaptureResult = $null
$script:CaptureLogPath = $null
$script:InstallInvocations = 0
$script:PnpRestartInvocations = 0
$script:CaptureInvocations = 0
$script:NoLaunchInvocations = 0
$script:XStreamInvocations = 0

function Get-AbsolutePath {
    param([string]$Path, [string]$Label)
    if (-not [IO.Path]::IsPathRooted($Path)) {
        throw "$Label must be an absolute path: $Path"
    }
    return [IO.Path]::GetFullPath($Path)
}

function Resolve-PnPUtilPath {
    param([AllowEmptyString()][string]$Path)

    $candidate = $Path
    if ([string]::IsNullOrWhiteSpace($candidate)) {
        if ([string]::IsNullOrWhiteSpace($env:SystemRoot) -or
            -not [IO.Path]::IsPathRooted($env:SystemRoot)) {
            throw 'SystemRoot is unavailable or is not an absolute path.'
        }
        $candidate = Join-Path $env:SystemRoot 'System32\pnputil.exe'
    }
    elseif ($candidate -match '(?i)\$env:|%[^%]+%') {
        throw "PnPUtilPath contains an unexpanded environment variable: $candidate"
    }

    $absolute = Get-AbsolutePath $candidate 'PnPUtilPath'
    if (-not (Test-Path -LiteralPath $absolute -PathType Leaf)) {
        throw "PnPUtil executable is missing: $absolute"
    }
    return $absolute
}

function New-ExclusiveFile {
    param([string]$Path)
    $stream = [IO.File]::Open($Path, [IO.FileMode]::CreateNew,
        [IO.FileAccess]::Write, [IO.FileShare]::Read)
    $stream.Dispose()
}

function Write-ExclusiveTextFile {
    param([string]$Path, [string]$Text)
    $stream = [IO.File]::Open($Path, [IO.FileMode]::CreateNew,
        [IO.FileAccess]::Write, [IO.FileShare]::Read)
    try {
        $bytes = [Text.Encoding]::UTF8.GetBytes($Text)
        $stream.Write($bytes, 0, $bytes.Length)
    }
    finally { $stream.Dispose() }
}

function Write-LauncherOutput {
    param([string]$Text)
    if ($script:EvidenceInitialized) {
        [IO.File]::AppendAllText($script:StdoutPath,
            $Text + [Environment]::NewLine, [Text.Encoding]::UTF8)
    }
    Write-Host $Text
}

function Write-LauncherError {
    param([string]$Text)
    if ($script:EvidenceInitialized) {
        [IO.File]::AppendAllText($script:StderrPath,
            $Text + [Environment]::NewLine, [Text.Encoding]::UTF8)
    }
    [Console]::Error.WriteLine($Text)
}

function Write-Result {
    param([string]$Status, [int]$ExitCode, [string]$Message)
    if (-not $script:EvidenceInitialized) { return }
    $result = [ordered]@{
        Schema = 1
        Mode = $Mode
        Status = $Status
        ExitCode = $ExitCode
        Message = $Message
        CompletedUtc = [DateTime]::UtcNow.ToString('o')
        CaptureInvocations = $script:CaptureInvocations
        InstallInvocations = $script:InstallInvocations
        PnpRestartInvocations = $script:PnpRestartInvocations
        NoLaunchInvocations = $script:NoLaunchInvocations
        XStreamInvocations = $script:XStreamInvocations
    }
    $json = $result | ConvertTo-Json -Depth 4
    [IO.File]::WriteAllText($script:ResultPath,
        $json + [Environment]::NewLine, [Text.Encoding]::UTF8)
}

function Invoke-LauncherGit {
    param([string]$Repository, [string[]]$Arguments)
    $git = (Get-Command git.exe -ErrorAction Stop).Source
    $result = Invoke-LecS65NativeProcess -Name 'Diagnostic launcher Git preflight' `
        -FilePath $git -Arguments (@('-C', $Repository) + $Arguments) `
        -WorkingDirectory $Repository -TimeoutSeconds 60
    return $result.StdOut.Trim()
}

function Assert-FileHash {
    param([string]$Path, [string]$Expected, [string]$Label)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "$Label is missing: $Path"
    }
    $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash
    if ($actual -ne $Expected.ToUpperInvariant()) {
        throw "$Label SHA-256 mismatch: expected $Expected, got $actual"
    }
}

function Get-CurrentDriverState {
    if ($TestMode) {
        if (-not (Test-Path -LiteralPath $MockStatePath -PathType Leaf)) {
            throw "MockStatePath is missing: $MockStatePath"
        }
        return Get-Content -Raw -LiteralPath $MockStatePath | ConvertFrom-Json
    }

    $keys = @('DEVPKEY_Device_DriverInfPath',
        'DEVPKEY_Device_DriverVersion', 'DEVPKEY_Device_ProblemCode',
        'DEVPKEY_Device_Service')
    $properties = Get-PnpDeviceProperty -InstanceId $DeviceInstanceId `
        -KeyName $keys
    $map = @{}
    foreach ($property in $properties) { $map[$property.KeyName] = $property.Data }
    $serviceName = [string]$map['DEVPKEY_Device_Service']
    $loadedSysPath = "$env:SystemRoot\System32\drivers\LecS65AcqDrv.sys"
    $loadedSysHash = (Get-FileHash -Algorithm SHA256 `
        -LiteralPath $loadedSysPath).Hash
    return [pscustomobject]@{
        Inf = [string]$map['DEVPKEY_Device_DriverInfPath']
        Version = $map['DEVPKEY_Device_DriverVersion'].ToString()
        ProblemCode = [int]$map['DEVPKEY_Device_ProblemCode']
        DeviceStatus = (Get-PnpDevice -InstanceId $DeviceInstanceId).Status
        ServiceName = $serviceName
        ServiceStatus = (Get-Service -Name $serviceName).Status.ToString()
        LoadedSysHash = $loadedSysHash
    }
}

function Test-DebugViewCollectorRunning {
    if ($TestMode) { return [bool]$MockExistingCollector }
    return @(Get-Process -Name 'dbgview', 'dbgview64', 'dbgviewcli64' `
        -ErrorAction SilentlyContinue).Count -ne 0
}

function Assert-PassiveIdentity {
    param([string]$Repository, [string]$Package, [string]$DebugView)

    $head = Invoke-LauncherGit -Repository $Repository -Arguments @('rev-parse', 'HEAD')
    $status = Invoke-LauncherGit -Repository $Repository `
        -Arguments @('status', '--porcelain', '--untracked-files=normal')
    if ($head -ne $ExpectedLauncherCommit.ToLowerInvariant()) {
        throw "Launcher commit mismatch: expected $ExpectedLauncherCommit, got $head"
    }
    if (-not [string]::IsNullOrEmpty($status)) {
        throw "Launcher worktree is not clean:`n$status"
    }

    $manifestPath = Join-Path $Package 'evidence\manifest.json'
    Assert-FileHash -Path $manifestPath -Expected $ExpectedManifestHash `
        -Label 'Package manifest'
    try { $manifest = Get-Content -Raw -LiteralPath $manifestPath | ConvertFrom-Json }
    catch { throw "Package manifest is malformed: $($_.Exception.Message)" }
    if ($manifest.Schema -ne 2 -or
        $manifest.PackageState -ne 'SignedCandidate' -or
        $manifest.Source.WorkflowCommit -ne $ExpectedPackageWorkflowCommit -or
        $manifest.Source.ReviewedDriverTreeCommit -ne $ExpectedDriverSourceCommit -or
        $manifest.Source.DriverTree -ne $ExpectedDriverTree -or
        $manifest.Source.IncludeTree -ne $ExpectedIncludeTree -or
        $manifest.PackageIdentity.DriverVer -ne $ExpectedDriverVer -or
        $manifest.PackageIdentity.Signed -ne $true -or
        $manifest.PackageIdentity.Certificate.Thumbprint -ne
            $ExpectedCertificateThumbprint.ToUpperInvariant() -or
        $manifest.PackageIdentity.SysSignatureStatus -ne 'Valid' -or
        $manifest.PackageIdentity.CatSignatureStatus -ne 'Valid' -or
        $manifest.Build.RuntimeConfiguration -ne 'Release' -or
        $manifest.Build.PnpStatusDiagnostics -ne $true -or
        $manifest.Build.DiagnosticMarker -ne 'PNP_STATUS:') {
        throw 'Package manifest identity does not match the approved diagnostic candidate.'
    }

    $artifactExpectations = @{
        'LecS65AcqDrv.inf' = $ExpectedInfHash
        'LecS65AcqDrv.cat' = $ExpectedCatHash
        'LecS65AcqDrv.sys' = $ExpectedSysHash
        'LecS65AcqDrv.pdb' = $ExpectedPdbHash
    }
    foreach ($name in $artifactExpectations.Keys) {
        $entry = @($manifest.Artifacts | Where-Object { $_.Name -eq $name })
        if ($entry.Count -ne 1 -or
            $entry[0].SHA256 -ne $artifactExpectations[$name].ToUpperInvariant()) {
            throw "Manifest artifact identity mismatch: $name"
        }
        $path = Join-Path $Package $entry[0].RelativePath
        Assert-FileHash -Path $path -Expected $artifactExpectations[$name] `
            -Label $name
    }

    if (-not $TestMode) {
        foreach ($signedName in @('LecS65AcqDrv.sys', 'LecS65AcqDrv.cat')) {
            $signedPath = Join-Path $Package "package\$signedName"
            $signature = Get-AuthenticodeSignature -FilePath $signedPath
            if ($signature.Status -ne 'Valid' -or
                $signature.SignerCertificate.Thumbprint -ne
                    $ExpectedCertificateThumbprint.ToUpperInvariant()) {
                throw "Authenticode validation failed: $signedName"
            }
        }
    }

    Assert-FileHash -Path $DebugView -Expected $ExpectedDebugViewHash `
        -Label 'DebugView executable'
    $state = Get-CurrentDriverState
    if ($state.Inf -ne $ExpectedCurrentInf -or
        $state.Version -ne $ExpectedCurrentVersion -or
        [int]$state.ProblemCode -ne 0 -or
        $state.DeviceStatus -ne 'OK' -or
        $state.ServiceStatus -ne 'Running' -or
        $state.LoadedSysHash -ne $ExpectedCurrentSysHash.ToUpperInvariant()) {
        throw 'Current driver state does not match the approved preflight baseline.'
    }

    if (-not $TestMode) {
        $blockedNames = @('XStream.exe', 'lecroyxstreamdso.exe',
            'lecdiag.exe', 'lecwatch.exe',
            'Acquisition.exe', 'WaveStudio.exe', 'ScopeExplorer.exe')
        $blocked = @(Get-CimInstance Win32_Process | Where-Object {
            $blockedNames -contains $_.Name
        } | Select-Object ProcessId, Name, ExecutablePath)
        if ($blocked.Count -ne 0) {
            throw "Blocked acquisition client is running: $($blocked.Name -join ', ')"
        }
    }
    if (Test-DebugViewCollectorRunning) {
        throw 'A DebugView process is already running.'
    }
    return $state
}

function Start-CaptureJob {
    param([string]$Executable, [string[]]$Arguments,
        [string]$WorkingDirectory, [string]$LogPath, [string]$RunnerPath,
        [string]$LiveStdOutPath, [string]$LiveStdErrPath,
        [string]$ProcessInfoPath, [string]$WorkerResultPath)
    $script:CaptureInvocations++
    foreach ($path in @($WorkerResultPath, ($WorkerResultPath + '.tmp'))) {
        if (Test-Path -LiteralPath $path) {
            throw "Capture worker result path already exists: $path"
        }
    }
    $argumentJson = ConvertTo-Json -InputObject @($Arguments) -Compress
    return Start-Job -ScriptBlock {
        param($Runner, $File, $ArgumentJson, $Working, $Log, $Timeout,
            $LiveOut, $LiveErr, $ProcessInfo, $WorkerResult)
        $ErrorActionPreference = 'Stop'
        $workerRecord = $null
        try {
            . $Runner
            $parsedArguments = $ArgumentJson | ConvertFrom-Json
            [string[]]$nativeArguments = @($parsedArguments |
                ForEach-Object { [string]$_ })
            $nativeResult = Invoke-LecS65NativeProcess -Name 'Diagnostic kernel capture' `
                -FilePath $File -Arguments $nativeArguments -WorkingDirectory $Working `
                -LogPath $Log -TimeoutSeconds $Timeout -ReturnOnNonZeroExit `
                -LiveStdOutPath $LiveOut -LiveStdErrPath $LiveErr `
                -ProcessInfoPath $ProcessInfo -SuppressConsoleOutput
            $workerRecord = [ordered]@{
                Schema = 1
                Status = if ($nativeResult.TimedOut) { 'UNCERTAIN' } else { 'COMPLETED' }
                ProcessId = $nativeResult.ProcessId
                ExitCode = $nativeResult.ExitCode
                TimedOut = $nativeResult.TimedOut
                StreamDrainTimedOut = $nativeResult.StreamDrainTimedOut
                JobAssigned = $nativeResult.JobAssigned
                ProcessTreeClosed = $nativeResult.ProcessTreeClosed
                CompletedUtc = [DateTime]::UtcNow.ToString('o')
            }
        }
        catch {
            $workerRecord = [ordered]@{
                Schema = 1
                Status = 'FAILED'
                Error = ($_ | Out-String)
                CompletedUtc = [DateTime]::UtcNow.ToString('o')
            }
        }
        $temporaryPath = $WorkerResult + '.tmp'
        $json = $workerRecord | ConvertTo-Json -Depth 6
        [IO.File]::WriteAllText($temporaryPath, $json + [Environment]::NewLine,
            (New-Object System.Text.UTF8Encoding($false)))
        [IO.File]::Move($temporaryPath, $WorkerResult)
        # Completion is communicated through the exclusive sidecar, never by
        # serializing output streams over the PowerShell job transport.
        if ($workerRecord.Status -eq 'FAILED') {
            throw 'Diagnostic capture worker failed; see capture-worker.result.json.'
        }
    } -ArgumentList $RunnerPath, $Executable, $argumentJson, $WorkingDirectory,
        $LogPath, ($CaptureDurationSeconds + $CaptureShutdownGraceSeconds),
        $LiveStdOutPath, $LiveStdErrPath, $ProcessInfoPath, $WorkerResultPath
}

function Test-ConfirmedKernelCaptureLine {
    param([string]$Line)
    if ([string]::IsNullOrWhiteSpace($Line)) { return $false }
    return $Line -match (
        '^(?:\d+\s+\d{1,2}:\d{2}:\d{2}\.\d+\s+\d+\s+-\s+' +
        '(?:PNP_STATUS|STORMINI):|MOCK_KERNEL:)')
}

function Assert-CaptureJobRunning {
    param([System.Management.Automation.Job]$Job, [string]$Boundary,
        [string]$WorkerResultPath)
    if ($null -eq $Job -or $Job.State -ne 'Running') {
        if ($WorkerResultPath -and
            (Test-Path -LiteralPath $WorkerResultPath -PathType Leaf)) {
            try {
                $workerResult = Get-Content -LiteralPath $WorkerResultPath -Raw |
                    ConvertFrom-Json -ErrorAction Stop
            }
            catch {
                throw "Capture collector result is malformed before ${Boundary}: $WorkerResultPath"
            }
            if ($workerResult.Status -eq 'FAILED' -and $workerResult.Error) {
                throw "Capture collector failed before ${Boundary}: $($workerResult.Error)"
            }
            if ($workerResult.TimedOut -eq $true) {
                throw "Capture collector timed out before $Boundary; process-tree cleanup was bounded."
            }
            if (($workerResult.ExitCode -is [int] -or
                    $workerResult.ExitCode -is [long]) -and
                $workerResult.ExitCode -ne 0) {
                throw "Capture collector exited with code $($workerResult.ExitCode) before $Boundary."
            }
        }
        throw "Capture collector exited before $Boundary."
    }
}

function Complete-CaptureJob {
    param([System.Management.Automation.Job]$Job, [string]$WorkerResultPath,
        [int]$TimeoutSeconds)
    $deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
    while ([DateTime]::UtcNow -lt $deadline) {
        if (Test-Path -LiteralPath $WorkerResultPath -PathType Leaf) {
            try {
                $result = Get-Content -LiteralPath $WorkerResultPath -Raw |
                    ConvertFrom-Json -ErrorAction Stop
            }
            catch {
                throw "Capture worker result is malformed: $WorkerResultPath"
            }
            if ($result.Status -eq 'FAILED') {
                throw "Capture worker failed: $($result.Error) See $WorkerResultPath."
            }
            $requiredProperties = @('Schema', 'Status', 'ExitCode', 'TimedOut',
                'StreamDrainTimedOut', 'JobAssigned', 'ProcessTreeClosed',
                'ProcessId')
            $actualProperties = @($result.PSObject.Properties.Name)
            foreach ($property in $requiredProperties) {
                if ($property -notin $actualProperties) {
                    throw "Capture worker result is missing required property '$property': $WorkerResultPath"
                }
            }
            if ($result.Schema -ne 1 -or
                $result.Status -notin @('COMPLETED', 'UNCERTAIN') -or
                -not ($result.ExitCode -is [int] -or $result.ExitCode -is [long]) -or
                $result.TimedOut -isnot [bool] -or
                $result.StreamDrainTimedOut -isnot [bool] -or
                $result.JobAssigned -isnot [bool] -or
                $result.ProcessTreeClosed -isnot [bool] -or
                -not ($result.ProcessId -is [int] -or $result.ProcessId -is [long])) {
                throw "Capture worker result has invalid property types or values: $WorkerResultPath"
            }
            if ($result.TimedOut) {
                throw "Capture child timed out after its bounded process-tree stop; see $WorkerResultPath."
            }
            if ($result.Status -ne 'COMPLETED' -or [int]$result.ExitCode -ne 0 -or
                -not $result.ProcessTreeClosed) {
                if ($result.ExitCode -ne 0) {
                    throw "Capture child exited with code $($result.ExitCode); see $WorkerResultPath."
                }
                throw "Capture worker result is uncertain or failed (status=$($result.Status), exitCode=$($result.ExitCode)); see $WorkerResultPath."
            }
            return $result
        }
        if ($null -eq $Job -or $Job.State -in @('Completed','Failed','Stopped')) {
            $reason = if ($null -ne $Job -and $Job.ChildJobs.Count -gt 0) {
                $Job.ChildJobs[0].JobStateInfo.Reason
            } else { $null }
            if ($null -ne $reason) {
                throw "Capture worker exited without a durable result: $($reason.Message)"
            }
            throw 'Capture worker exited without a durable result.'
        }
        Start-Sleep -Milliseconds 100
    }
    throw "Capture worker produced no durable result within $TimeoutSeconds seconds; state is uncertain."
}

try {
    $xstreamGui = $Mode -eq 'XStreamGuiWithCapture'
    $xstreamCapture = $xstreamGui -or $Mode -eq 'XStreamWithCapture'
    $guiFailure = $null
    if ($AuthorizeBatch35SixteenAdmissionStartup -and -not $xstreamGui) {
        throw 'Batch 35 sixteen-admission authorization is GUI-startup-only.'
    }
    $principal = [Security.Principal.WindowsPrincipal](
        [Security.Principal.WindowsIdentity]::GetCurrent())
    if (-not $principal.IsInRole(
            [Security.Principal.WindowsBuiltInRole]::Administrator) -and
        -not ($TestMode -and $AllowNonElevatedTestMode)) {
        throw 'The diagnostic launcher requires an elevated token.'
    }
    if ($PSVersionTable.PSVersion.Major -ne 5 -or
        $PSVersionTable.PSVersion.Minor -ne 1 -or
        -not [Environment]::Is64BitProcess) {
        throw 'The diagnostic launcher requires 64-bit Windows PowerShell 5.1.'
    }
    if (-not $TestMode -and $Mode -ne 'Preflight') {
        if ($CaptureReadinessTimeoutSeconds -lt 60) {
            throw 'Real capture modes require at least 60 seconds for buffered kernel-log readiness.'
        }
        if ($CaptureDurationSeconds -lt
            ($CaptureReadinessTimeoutSeconds + 120)) {
            throw 'Real capture modes require at least 120 seconds after the readiness deadline.'
        }
    }

    $repository = Get-AbsolutePath $RepositoryRoot 'RepositoryRoot'
    $package = Get-AbsolutePath $PackageRoot 'PackageRoot'
    $debugView = Get-AbsolutePath $DebugViewPath 'DebugViewPath'
    $evidence = Get-AbsolutePath $EvidenceRoot 'EvidenceRoot'
    if ($xstreamGui -and ((Test-Path -LiteralPath $evidence) -or
        $evidence -eq $repository -or
        $evidence.StartsWith($repository.TrimEnd('\') + '\',[StringComparison]::OrdinalIgnoreCase))) {
        throw 'XStream GUI evidence requires a fresh directory outside the repository.'
    }
    if (-not (Test-Path -LiteralPath $evidence)) {
        [IO.Directory]::CreateDirectory($evidence) | Out-Null
    }
    elseif (-not (Test-Path -LiteralPath $evidence -PathType Container)) {
        throw "EvidenceRoot is not a directory: $evidence"
    }
    $script:StdoutPath = Join-Path $evidence 'launcher.stdout.txt'
    $script:StderrPath = Join-Path $evidence 'launcher.stderr.txt'
    $script:ExceptionPath = Join-Path $evidence 'launcher.exception.txt'
    $script:ResultPath = Join-Path $evidence 'result.json'
    foreach ($path in @($script:StdoutPath, $script:StderrPath,
            $script:ExceptionPath, $script:ResultPath)) {
        if (Test-Path -LiteralPath $path) {
            throw "Evidence path already exists: $path"
        }
    }
    New-ExclusiveFile $script:StdoutPath
    New-ExclusiveFile $script:StderrPath
    New-ExclusiveFile $script:ExceptionPath
    New-ExclusiveFile $script:ResultPath
    $script:EvidenceInitialized = $true
    if ($FailureInjection -eq 'AfterEvidenceInitialization') {
        throw 'Injected failure after evidence initialization.'
    }

    . (Join-Path $PSScriptRoot 'native-process.ps1')
    if (-not (Test-Path -LiteralPath $repository -PathType Container) -or
        -not (Test-Path -LiteralPath $package -PathType Container)) {
        throw 'RepositoryRoot or PackageRoot is missing.'
    }
    if ($TestMode -and [string]::IsNullOrWhiteSpace($MockStatePath)) {
        throw 'MockStatePath is required in TestMode.'
    }
    if (-not $TestMode -and $FailureInjection -ne '') {
        throw 'FailureInjection is allowed only in TestMode.'
    }

    if ($Mode -eq 'Preflight') {
        if ($AuthorizeKernelCapture -or $AuthorizeInstallation -or
            $AuthorizePnpRestart -or $AuthorizeNoLaunch -or $AuthorizeXStream -or
            $ConfirmPhysicalDiskDisconnected -or
            -not [string]::IsNullOrWhiteSpace($AuthorizationId)) {
            throw 'Preflight forbids active authorization switches.'
        }
    }
    elseif ($Mode -eq 'CaptureQualification') {
        if (-not $AuthorizeKernelCapture -or $AuthorizeInstallation -or
            $AuthorizePnpRestart -or $AuthorizeNoLaunch -or $AuthorizeXStream -or
            $ConfirmPhysicalDiskDisconnected -or
            [string]::IsNullOrWhiteSpace($AuthorizationId)) {
            throw 'CaptureQualification requires only explicit capture authorization.'
        }
    }
    elseif ($Mode -eq 'InstallWithCapture') {
        if (-not $AuthorizeKernelCapture -or -not $AuthorizeInstallation -or
            $AuthorizePnpRestart -or $AuthorizeNoLaunch -or $AuthorizeXStream -or
            $ConfirmPhysicalDiskDisconnected -or
            [string]::IsNullOrWhiteSpace($AuthorizationId)) {
            throw 'InstallWithCapture requires explicit capture and installation authorization.'
        }
        if ([string]::IsNullOrWhiteSpace($ExpectedPnPUtilHash)) {
            throw 'InstallWithCapture requires ExpectedPnPUtilHash.'
        }
    }
    elseif ($Mode -eq 'RestartWithCapture') {
        if (-not $AuthorizeKernelCapture -or $AuthorizeInstallation -or
            -not $AuthorizePnpRestart -or $AuthorizeNoLaunch -or $AuthorizeXStream -or
            $ConfirmPhysicalDiskDisconnected -or
            [string]::IsNullOrWhiteSpace($AuthorizationId)) {
            throw 'RestartWithCapture requires explicit capture and PnP restart authorization.'
        }
        if ([string]::IsNullOrWhiteSpace($ExpectedPnPUtilHash)) {
            throw 'RestartWithCapture requires ExpectedPnPUtilHash.'
        }
    }
    elseif ($Mode -eq 'NoLaunchWithCapture') {
        if (-not $AuthorizeKernelCapture -or $AuthorizeInstallation -or
            $AuthorizePnpRestart -or -not $AuthorizeNoLaunch -or $AuthorizeXStream -or
            $ConfirmPhysicalDiskDisconnected -or
            [string]::IsNullOrWhiteSpace($AuthorizationId)) {
            throw 'NoLaunchWithCapture requires explicit capture and no-launch authorization.'
        }
        if ([string]::IsNullOrWhiteSpace($NoLaunchRunnerPath) -or
            [string]::IsNullOrWhiteSpace($ExpectedNoLaunchRunnerHash) -or
            [string]::IsNullOrWhiteSpace($NoLaunchExecutablePath) -or
            [string]::IsNullOrWhiteSpace($ExpectedNoLaunchExecutableHash)) {
            throw 'NoLaunchWithCapture requires pinned runner and executable identities.'
        }
        $noLaunchRunner = Get-AbsolutePath $NoLaunchRunnerPath `
            'NoLaunchRunnerPath'
        $noLaunchExecutable = Get-AbsolutePath $NoLaunchExecutablePath `
            'NoLaunchExecutablePath'
        Assert-FileHash -Path $noLaunchRunner `
            -Expected $ExpectedNoLaunchRunnerHash -Label 'No-launch runner'
        Assert-FileHash -Path $noLaunchExecutable `
            -Expected $ExpectedNoLaunchExecutableHash -Label 'No-launch executable'
    }
    else {
        if (-not $AuthorizeKernelCapture -or $AuthorizeInstallation -or
            $AuthorizePnpRestart -or $AuthorizeNoLaunch -or -not $AuthorizeXStream -or
            -not $ConfirmPhysicalDiskDisconnected -or
            [string]::IsNullOrWhiteSpace($AuthorizationId)) {
            throw 'XStream capture requires explicit capture, physical-isolation and XStream authorization.'
        }
        if ([string]::IsNullOrWhiteSpace($XStreamRunnerPath) -or
            [string]::IsNullOrWhiteSpace($ExpectedXStreamRunnerHash) -or
            [string]::IsNullOrWhiteSpace($XStreamExecutablePath) -or
            [string]::IsNullOrWhiteSpace($ExpectedXStreamExecutableHash)) {
            throw 'XStreamWithCapture requires pinned runner and executable identities.'
        }
        $xstreamRunner = Get-AbsolutePath $XStreamRunnerPath 'XStreamRunnerPath'
        $xstreamExecutable = Get-AbsolutePath $XStreamExecutablePath `
            'XStreamExecutablePath'
        Assert-FileHash -Path $xstreamRunner -Expected $ExpectedXStreamRunnerHash `
            -Label 'XStream execution runner'
        Assert-FileHash -Path $xstreamExecutable `
            -Expected $ExpectedXStreamExecutableHash -Label 'XStream executable'
        if ($xstreamGui -and ($XStreamWaveformRunnerPath -or $ExpectedXStreamWaveformRunnerHash)) {
            throw 'GUI capture cannot accept a COM waveform observer.'
        }
        if (-not $TestMode -or $xstreamGui) {
            $losslessParameters = @(
                $XStreamTraceLauncherPath,$ExpectedXStreamTraceLauncherHash,
                $XStreamTraceHookPath,$ExpectedXStreamTraceHookHash,
                $XStreamTraceValidatorPath,$ExpectedXStreamTraceValidatorHash)
            if (-not $xstreamGui) {
                $losslessParameters += @($XStreamWaveformRunnerPath,$ExpectedXStreamWaveformRunnerHash)
            }
            if (@($losslessParameters | Where-Object {
                    [string]::IsNullOrWhiteSpace([string]$_)
                }).Count -ne 0) {
                throw 'XStream capture requires the complete pinned lossless-capture chain.'
            }
            if (-not $xstreamGui) {
                $xstreamWaveformRunner = Get-AbsolutePath `
                    $XStreamWaveformRunnerPath 'XStreamWaveformRunnerPath'
                Assert-FileHash $xstreamWaveformRunner `
                    $ExpectedXStreamWaveformRunnerHash 'XStream waveform runner'
            }
            $xstreamTraceLauncher = Get-AbsolutePath `
                $XStreamTraceLauncherPath 'XStreamTraceLauncherPath'
            $xstreamTraceHook = Get-AbsolutePath `
                $XStreamTraceHookPath 'XStreamTraceHookPath'
            $xstreamTraceValidator = Get-AbsolutePath `
                $XStreamTraceValidatorPath 'XStreamTraceValidatorPath'
            Assert-FileHash $xstreamTraceLauncher `
                $ExpectedXStreamTraceLauncherHash 'XStream trace launcher'
            Assert-FileHash $xstreamTraceHook `
                $ExpectedXStreamTraceHookHash 'XStream trace hook'
            Assert-FileHash $xstreamTraceValidator `
                $ExpectedXStreamTraceValidatorHash 'XStream trace validator'
        }
        if ($xstreamGui -and -not $TestMode -and
            $CaptureDurationSeconds -lt ($CaptureReadinessTimeoutSeconds + $XStreamTimeoutSeconds + 60)) {
            throw 'Kernel capture must cover GUI readiness, the GUI deadline, and finalization.'
        }
        $xstreamManifest = Get-Content -Raw -LiteralPath `
            (Join-Path $package 'evidence\manifest.json') | ConvertFrom-Json
        if ($AuthorizeBatch35SixteenAdmissionStartup) {
            if ($ExpectedManifestHash.ToUpperInvariant() -ne
                    '072149E07D35065406AEFB50C3FBF1268AAB7E3C935206CE4D2A56ED123227DC' -or
                $ExpectedCurrentSysHash.ToUpperInvariant() -ne
                    'A2D69BB5A61CB4A7CF5462A0E380AECDE90F689815708BA14E6701AC43F8CF10' -or
                $ExpectedSysHash.ToUpperInvariant() -ne $ExpectedCurrentSysHash.ToUpperInvariant() -or
                $xstreamManifest.Build.WdmV3MamDma -ne $true -or
                $xstreamManifest.Build.WdmV3MttDma -ne $true -or
                $xstreamManifest.Build.FirstMamExperimentOnly -ne $false -or
                [int]$xstreamManifest.Build.MamLaunchLimit -ne 16 -or
                $AuthorizationId -cne 'B35-XSTREAM-GUI-01') {
                throw 'Batch 35 startup requires the exact signed sixteen-admission MAM/MTT candidate and authorization.'
            }
        }
        elseif ($xstreamManifest.Build.WdmV3MamDma -ne $true -or
            $xstreamManifest.Build.FirstMamExperimentOnly -ne $false -or
            [int]$xstreamManifest.Build.MamLaunchLimit -ne 1) {
            throw 'XStream package is not the reviewed one-admission regular-MAM build.'
        }
    }

    Write-LauncherOutput "BEGIN $Mode $([DateTime]::UtcNow.ToString('o'))"
    $state = Assert-PassiveIdentity -Repository $repository -Package $package `
        -DebugView $debugView
    if ($xstreamCapture -and -not $TestMode) {
        . (Join-Path $PSScriptRoot 'xstream-host-preflight.ps1')
        $hostReadback = Get-XStreamHostPreflight
        Write-ExclusiveTextFile -Path (Join-Path $evidence 'xstream-host-preflight.json') `
            -Text (($hostReadback | ConvertTo-Json) + [Environment]::NewLine)
        Assert-XStreamHostPreflight -Readback $hostReadback
    }
    Write-LauncherOutput 'PASSIVE PREFLIGHT PASS'
    if ($Mode -eq 'Preflight') {
        Write-Result 'PASS' 0 'Passive preflight completed; no active operation was invoked.'
        Write-LauncherOutput 'DIAGNOSTIC LAUNCHER PASS (Preflight)'
        exit 0
    }
    if ($FailureInjection -eq 'BeforeCaptureStart') {
        throw 'Injected failure before capture start.'
    }

    $captureMarker = Join-Path $evidence 'capture-attempt.marker'
    $installMarker = Join-Path $evidence 'install-attempt.marker'
    $restartMarker = Join-Path $evidence 'pnp-restart-attempt.marker'
    $noLaunchMarker = Join-Path $evidence 'no-launch-attempt.marker'
    $xstreamMarker = Join-Path $evidence 'xstream-attempt.marker'
    foreach ($marker in @($captureMarker, $installMarker, $restartMarker,
            $noLaunchMarker, $xstreamMarker)) {
        if (Test-Path -LiteralPath $marker) {
            throw "Attempt marker already exists: $marker"
        }
    }
    $markerText = @(
        "Mode=$Mode"
        "AuthorizationId=$AuthorizationId"
        "CreatedUtc=$([DateTime]::UtcNow.ToString('o'))"
        "LauncherCommit=$ExpectedLauncherCommit"
        "ManifestHash=$ExpectedManifestHash"
    ) -join "`r`n"
    Write-ExclusiveTextFile -Path $captureMarker `
        -Text ($markerText + "`r`n")

    $rawLog = Join-Path $evidence 'kernel-capture.log'
    if (Test-Path -LiteralPath $rawLog) {
        throw "Raw capture log already exists: $rawLog"
    }
    $captureArguments = @('--kernel', '--verbose-kernel', '--no-win32',
        '--clock-ms', '--format', 'text', '--duration',
        $CaptureDurationSeconds.ToString([Globalization.CultureInfo]::InvariantCulture),
        '--max-lines', '3000000', '--log', $rawLog, '--no-banner')
    $captureLog = Join-Path $evidence 'capture-child.log'
    $captureLiveOut = Join-Path $evidence 'capture-live.stdout.txt'
    $captureLiveErr = Join-Path $evidence 'capture-live.stderr.txt'
    $captureProcessInfo = Join-Path $evidence 'capture-process.txt'
    $captureWorkerResult = Join-Path $evidence 'capture-worker.result.json'
    $script:CaptureLogPath = $captureLog
    $runner = Join-Path $PSScriptRoot 'native-process.ps1'
    $script:CaptureJob = Start-CaptureJob -Executable $debugView `
        -Arguments $captureArguments -WorkingDirectory (Split-Path $debugView -Parent) `
        -LogPath $captureLog -RunnerPath $runner -LiveStdOutPath $captureLiveOut `
        -LiveStdErrPath $captureLiveErr -ProcessInfoPath $captureProcessInfo `
        -WorkerResultPath $captureWorkerResult

    $captureStartedUtc = [DateTime]::UtcNow
    $deadline = [DateTime]::UtcNow.AddSeconds($CaptureReadinessTimeoutSeconds)
    $ready = $false
    $captureInitialized = $false
    $rawLogFlushed = $false
    $confirmedKernelMessage = $false
    $kernelMessage = $null
    $messageFirstSeenUtc = $null
    while ([DateTime]::UtcNow -lt $deadline) {
        if ($script:CaptureJob.State -ne 'Running') { break }
        $captureInitialized = (
            (Test-Path -LiteralPath $captureLiveOut -PathType Leaf) -and
            (Test-Path -LiteralPath $captureProcessInfo -PathType Leaf) -and
            (Get-Item -LiteralPath $captureProcessInfo).Length -gt 0)
        if ((Test-Path -LiteralPath $rawLog -PathType Leaf) -and
            (Get-Item -LiteralPath $rawLog).Length -gt 0) {
            $rawLogFlushed = $true
        }
        if ($captureInitialized -and (Get-Item -LiteralPath $captureLiveOut).Length -gt 0) {
            $kernelMessage = @(Get-Content -LiteralPath $captureLiveOut |
                ForEach-Object { [string]$_ } |
                Where-Object { Test-ConfirmedKernelCaptureLine $_ } |
                Select-Object -First 1)
            if ($kernelMessage.Count -eq 1) {
                $kernelMessage = [string]$kernelMessage[0]
                $confirmedKernelMessage = $true
                if ($null -eq $messageFirstSeenUtc) {
                    $messageFirstSeenUtc = [DateTime]::UtcNow
                }
                if (([DateTime]::UtcNow - $messageFirstSeenUtc).TotalMilliseconds `
                        -ge $CaptureStabilityMilliseconds) {
                    $ready = $true
                    break
                }
            }
        }
        Start-Sleep -Milliseconds 100
    }
    if (-not $ready) {
        throw 'Capture readiness was not established before the deadline.'
    }
    Assert-CaptureJobRunning -Job $script:CaptureJob `
        -WorkerResultPath $captureWorkerResult -Boundary 'the readiness record'
    $expectedRemainingSeconds = $CaptureDurationSeconds -
        [int]([DateTime]::UtcNow - $captureStartedUtc).TotalSeconds
    if (-not $TestMode -and $expectedRemainingSeconds -lt 120) {
        throw 'Capture has less than 120 seconds of expected duration remaining.'
    }
    if ((Get-Item -LiteralPath $captureLiveErr).Length -gt 0) {
        throw 'Capture collector reported stderr before readiness.'
    }
    $readyRecord = [ordered]@{
        ReadyUtc = [DateTime]::UtcNow.ToString('o')
        Kernel = $true
        VerboseKernel = $true
        Win32 = $false
        CollectorProcessHealthy = ($script:CaptureJob.State -eq 'Running')
        CaptureInitialized = $captureInitialized
        RawLogFlushed = $rawLogFlushed
        ConfirmedKernelMessage = $confirmedKernelMessage
        ConfirmedKernelMessageText = $kernelMessage
        MessageFirstSeenUtc = $messageFirstSeenUtc.ToString('o')
        ExpectedRemainingSeconds = $expectedRemainingSeconds
        StabilityMilliseconds = $CaptureStabilityMilliseconds
        ProcessInfo = $captureProcessInfo
        LiveStdOut = $captureLiveOut
        RawLog = $rawLog
        CaptureJobState = $script:CaptureJob.State.ToString()
    } | ConvertTo-Json
    Write-ExclusiveTextFile -Path (Join-Path $evidence 'capture-ready.json') `
        -Text ($readyRecord + [Environment]::NewLine)
    Write-LauncherOutput 'CAPTURE READY'

    if ($Mode -eq 'InstallWithCapture') {
        if ($script:CaptureJob.State -ne 'Running') {
            throw 'Capture ended before the installation gate.'
        }
        $pnp = Resolve-PnPUtilPath -Path $PnPUtilPath
        Assert-FileHash -Path $pnp -Expected $ExpectedPnPUtilHash `
            -Label 'PnPUtil executable'
        Write-ExclusiveTextFile -Path $installMarker `
            -Text ($markerText + "`r`nInstallApproved=true`r`n")
        $script:InstallInvocations++
        $installResult = Invoke-LecS65NativeProcess `
            -Name 'Approved one-time driver installation' -FilePath $pnp `
            -Arguments @('/add-driver',
                (Join-Path $package 'package\LecS65AcqDrv.inf'), '/install') `
            -WorkingDirectory (Join-Path $package 'package') `
            -LogPath (Join-Path $evidence 'install-child.log') `
            -TimeoutSeconds 120 -ReturnOnNonZeroExit `
            -ProcessInfoPath (Join-Path $evidence 'install-child.process.txt')
        Write-ExclusiveTextFile -Path (Join-Path $evidence 'install-child.result.json') `
            (($installResult | Select-Object ProcessId,ExitCode,TimedOut,
                StreamDrainTimedOut,JobAssigned,ProcessTreeClosed |
                ConvertTo-Json -Depth 4) + [Environment]::NewLine)
        if ($installResult.ExitCode -ne 0) {
            throw "PnPUtil exited with code $($installResult.ExitCode); no retry was attempted."
        }
        Write-LauncherOutput 'INSTALL CHILD PASS'
    }
    elseif ($Mode -eq 'RestartWithCapture') {
        Assert-CaptureJobRunning -Job $script:CaptureJob `
            -WorkerResultPath $captureWorkerResult -Boundary 'the PnP restart gate'
        $pnp = Resolve-PnPUtilPath -Path $PnPUtilPath
        Assert-FileHash -Path $pnp -Expected $ExpectedPnPUtilHash `
            -Label 'PnPUtil executable'
        Assert-CaptureJobRunning -Job $script:CaptureJob `
            -WorkerResultPath $captureWorkerResult -Boundary 'the PnP restart marker'
        Write-ExclusiveTextFile -Path $restartMarker `
            -Text ($markerText + "`r`nPnpRestartApproved=true`r`nDeviceInstanceId=$DeviceInstanceId`r`n")
        Assert-CaptureJobRunning -Job $script:CaptureJob `
            -WorkerResultPath $captureWorkerResult -Boundary 'PnP restart dispatch'
        $script:PnpRestartInvocations++
        $restartResult = Invoke-LecS65NativeProcess `
            -Name 'Approved one-time PnP restart' -FilePath $pnp `
            -Arguments @('/restart-device', $DeviceInstanceId) `
            -WorkingDirectory (Split-Path $pnp -Parent) `
            -LogPath (Join-Path $evidence 'pnp-restart-child.log') `
            -TimeoutSeconds 120 -ReturnOnNonZeroExit `
            -ProcessInfoPath (Join-Path $evidence 'pnp-restart-child.process.txt')
        Write-ExclusiveTextFile -Path (Join-Path $evidence 'pnp-restart-child.result.json') `
            (($restartResult | Select-Object ProcessId,ExitCode,TimedOut,
                StreamDrainTimedOut,JobAssigned,ProcessTreeClosed |
                ConvertTo-Json -Depth 4) + [Environment]::NewLine)
        if ($restartResult.ExitCode -ne 0) {
            throw "PnPUtil restart exited with code $($restartResult.ExitCode); no retry was attempted."
        }
        Write-LauncherOutput 'PNP RESTART CHILD PASS'
    }
    elseif ($Mode -eq 'NoLaunchWithCapture') {
        Assert-CaptureJobRunning -Job $script:CaptureJob `
            -WorkerResultPath $captureWorkerResult -Boundary 'the no-launch marker'
        Write-ExclusiveTextFile -Path $noLaunchMarker `
            -Text ($markerText + "`r`nNoLaunchApproved=true`r`n")
        Assert-CaptureJobRunning -Job $script:CaptureJob `
            -WorkerResultPath $captureWorkerResult -Boundary 'no-launch dispatch'
        $noLaunchEvidence = Join-Path $evidence 'no-launch-evidence'
        if (Test-Path -LiteralPath $noLaunchEvidence) {
            throw "No-launch evidence path already exists: $noLaunchEvidence"
        }
        $noLaunchMode = if ($TestMode) { 'OfflineMock' } else { 'RunAuthorized' }
        $noLaunchArguments = @('-NoProfile', '-NonInteractive',
            '-ExecutionPolicy', 'Bypass', '-File', $noLaunchRunner,
            '-Mode', $noLaunchMode, '-EvidenceRoot', $noLaunchEvidence,
            '-ExecutablePath', $noLaunchExecutable,
            '-ExpectedExecutableHash', $ExpectedNoLaunchExecutableHash,
            '-ExpectedInf', $ExpectedCurrentInf,
            '-ExpectedVersion', $ExpectedCurrentVersion,
            '-ExpectedSysHash', $ExpectedCurrentSysHash,
            '-DeviceInstanceId', $DeviceInstanceId)
        if ($TestMode) {
            $noLaunchArguments += @('-MockStatePath', $MockStatePath)
        }
        else {
            $noLaunchArguments += '-OwnerAuthorized'
        }
        $script:NoLaunchInvocations++
        $noLaunchResult = Invoke-LecS65NativeProcess `
            -Name 'Approved one-time no-launch preparation' `
            -FilePath (Join-Path $PSHOME 'powershell.exe') `
            -Arguments $noLaunchArguments `
            -WorkingDirectory $repository `
            -LogPath (Join-Path $evidence 'no-launch-runner.log') `
            -TimeoutSeconds 30 -ReturnOnNonZeroExit
        if ($noLaunchResult.ExitCode -ne 0) {
            throw "No-launch runner exited with code $($noLaunchResult.ExitCode); no retry was attempted."
        }
        $noLaunchResultPath = Join-Path $noLaunchEvidence 'result.json'
        if (-not (Test-Path -LiteralPath $noLaunchResultPath -PathType Leaf)) {
            throw 'No-launch runner did not produce result.json.'
        }
        $noLaunchContract = Get-Content -Raw -LiteralPath $noLaunchResultPath |
            ConvertFrom-Json
        if ($noLaunchContract.Result -ne 'PASS' -or
            [int]$noLaunchContract.InvocationCount -ne 1 -or
            $noLaunchContract.HardwareLaunchAuthorized -ne $false -or
            $noLaunchContract.HardwareLaunchObserved -ne $false) {
            throw 'No-launch runner result contract mismatch.'
        }
        Write-LauncherOutput 'NO-LAUNCH CHILD PASS'
    }
    elseif ($xstreamCapture) {
        Assert-CaptureJobRunning -Job $script:CaptureJob `
            -WorkerResultPath $captureWorkerResult -Boundary 'the XStream attempt marker'
        Write-ExclusiveTextFile -Path $xstreamMarker `
            -Text ($markerText + "`r`nXStreamApproved=true`r`nPhysicalDiskDisconnectedConfirmed=true`r`n")
        Assert-CaptureJobRunning -Job $script:CaptureJob `
            -WorkerResultPath $captureWorkerResult -Boundary 'XStream dispatch'
        $xstreamEvidence = Join-Path $evidence 'xstream-evidence'
        if (Test-Path -LiteralPath $xstreamEvidence) {
            throw "XStream evidence path already exists: $xstreamEvidence"
        }
        $xstreamMode = if ($TestMode) { 'OfflineMock' } else { 'RunAuthorized' }
        $xstreamArguments = @('-NoProfile', '-NonInteractive',
            '-ExecutionPolicy', 'Bypass', '-File', $xstreamRunner,
            '-Mode', $xstreamMode, '-EvidenceRoot', $xstreamEvidence,
            '-XStreamExecutablePath', $xstreamExecutable,
            '-ExpectedXStreamExecutableHash', $ExpectedXStreamExecutableHash,
            '-ExpectedInf', $ExpectedCurrentInf,
            '-ExpectedVersion', $ExpectedCurrentVersion,
            '-ExpectedSysHash', $ExpectedCurrentSysHash,
            '-DeviceInstanceId', $DeviceInstanceId,
            '-TimeoutSeconds', $XStreamTimeoutSeconds.ToString())
        if ($TestMode -and -not $xstreamGui) {
            $xstreamArguments += @('-MockStatePath', $MockStatePath)
        }
        else {
            $xstreamArguments += @(
                '-TraceLauncherPath',$xstreamTraceLauncher,
                '-ExpectedTraceLauncherHash',$ExpectedXStreamTraceLauncherHash,
                '-TraceHookPath',$xstreamTraceHook,
                '-ExpectedTraceHookHash',$ExpectedXStreamTraceHookHash,
                '-TraceValidatorPath',$xstreamTraceValidator,
                '-ExpectedTraceValidatorHash',$ExpectedXStreamTraceValidatorHash)
            if ($xstreamGui) {
                $xstreamArguments += '-GuiOnly'
            }
            else {
                $xstreamArguments += @(
                    '-WaveformRunnerPath',$xstreamWaveformRunner,
                    '-ExpectedWaveformRunnerHash',$ExpectedXStreamWaveformRunnerHash)
            }
        }
        $xstreamArguments += @('-OwnerAuthorized',
            '-PhysicalDiskDisconnectedConfirmed')
        $script:XStreamInvocations++
        $xstreamResult = Invoke-LecS65NativeProcess `
            -Name 'Approved one-time XStream attempt' `
            -FilePath (Join-Path $PSHOME 'powershell.exe') `
            -Arguments $xstreamArguments -WorkingDirectory $repository `
            -LogPath (Join-Path $evidence 'xstream-runner.log') `
            -TimeoutSeconds ($XStreamTimeoutSeconds + 120) -ReturnOnNonZeroExit
        if ($xstreamGui) {
            # Preserve the bounded collector's own completion record even if the GUI stalls.
            if ($xstreamResult.ExitCode -ne 0) {
                $guiFailure = "XStream GUI runner exited with code $($xstreamResult.ExitCode)."
            }
            else {
                try {
                    $guiResult = Get-Content -Raw -LiteralPath (Join-Path $xstreamEvidence 'result.json') |
                        ConvertFrom-Json
                    if ($guiResult.Result -ne 'PASS' -or $guiResult.Startup -ne 'GUI' -or
                        $guiResult.RetryCount -ne 0 -or $guiResult.TargetProcessRemaining -ne $false -or
                        $guiResult.CaptureClassification.Classification -ne 'COMPLETE_NORMAL_CAPTURE') {
                        $guiFailure = 'XStream GUI runner result contract mismatch.'
                    }
                }
                catch { $guiFailure = "Could not validate the XStream GUI result. $($_.Exception.Message)" }
            }
        }
        elseif ($xstreamResult.ExitCode -ne 0) {
            throw "XStream runner exited with code $($xstreamResult.ExitCode); no retry was attempted."
        }
        if (-not $xstreamGui) {
            $xstreamResultPath = Join-Path $xstreamEvidence 'result.json'
            if (-not (Test-Path -LiteralPath $xstreamResultPath -PathType Leaf)) {
                throw 'XStream runner did not produce result.json.'
            }
            $xstreamContract = Get-Content -Raw -LiteralPath $xstreamResultPath |
                ConvertFrom-Json
            $waveformContract = if ($TestMode) { $xstreamContract } else {
                $xstreamContract.Waveform
            }
            if ($xstreamContract.Result -ne 'PASS' -or
                [int]$waveformContract.XStreamLaunchCount -ne 1 -or
                [int]$waveformContract.ExplicitAcquireCount -ne 0 -or
                -not [bool]$waveformContract.Waveform.Observed -or
                (-not $TestMode -and $xstreamContract.Capture.Result -ne 'PASS')) {
                throw 'XStream runner result contract mismatch.'
            }
        }
        if ($null -eq $guiFailure) { Write-LauncherOutput 'XSTREAM CHILD PASS' }
    }

    $script:CaptureResult = Complete-CaptureJob -Job $script:CaptureJob `
        -WorkerResultPath $captureWorkerResult `
        -TimeoutSeconds ($CaptureDurationSeconds + $CaptureShutdownGraceSeconds)
    Write-LauncherOutput 'CAPTURE CHILD PASS'
    if ($null -ne $guiFailure) { throw $guiFailure }
    Write-Result 'PASS' 0 "$Mode completed without retry."
    Write-LauncherOutput "DIAGNOSTIC LAUNCHER PASS ($Mode)"
    exit 0
}
catch {
    $message = $_.Exception.Message
    if ($script:EvidenceInitialized) {
        try {
            $detail = $_ | Format-List * -Force | Out-String
            [IO.File]::WriteAllText($script:ExceptionPath, $detail,
                [Text.Encoding]::UTF8)
        } catch { }
        try { Write-Result 'FAIL' 1 $message } catch { }
    }
    Write-LauncherError ("LAUNCHER FAILURE: {0}" -f $message)
    exit 1
}
finally {
    if ($null -ne $script:CaptureJob) {
        try {
            if ($script:CaptureJob.State -eq 'Running') {
                Stop-Job -Job $script:CaptureJob
                Wait-Job -Job $script:CaptureJob -Timeout 10 | Out-Null
            }
        } catch { }
        try { Remove-Job -Job $script:CaptureJob -Force } catch { }
    }
}
