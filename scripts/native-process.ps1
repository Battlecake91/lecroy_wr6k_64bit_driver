<#
.SYNOPSIS
  Run a native process with bounded execution and independent output capture.
.DESCRIPTION
  This Windows-only helper uses System.Diagnostics.Process rather than the
  PowerShell native pipeline. Standard output and standard error are drained
  concurrently, and stderr is treated as diagnostic data. A Windows job object
  bounds the launched process tree and terminates only that tree on timeout or
  after the root process exits. The implementation is compatible with Windows
  PowerShell 5.1 and PowerShell 7.
#>

Set-StrictMode -Version Latest

if (-not ('LecS65.NativeProcessRunner' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.IO;
using System.Threading;
using System.Threading.Tasks;

namespace LecS65
{
    public sealed class NativeProcessResult
    {
        public int ProcessId { get; set; }
        public int ExitCode { get; set; }
        public bool TimedOut { get; set; }
        public bool StreamDrainTimedOut { get; set; }
        public string StdOut { get; set; }
        public string StdErr { get; set; }
        public bool JobAssigned { get; set; }
        public bool ProcessTreeClosed { get; set; }
        public string ProcessStartedUtc { get; set; }
        public string WaitStartedUtc { get; set; }
        public string DeadlineUtc { get; set; }
        public string WaitCompletedUtc { get; set; }
        public string TerminationRequestedUtc { get; set; }
        public string JobCloseReturnedUtc { get; set; }
        public string ProcessExitObservedUtc { get; set; }
        public bool JobCloseSucceeded { get; set; }
        public int JobCloseError { get; set; }
    }

    public static class NativeProcessRunner
    {
        private const uint JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE = 0x00002000;
        private const int JobObjectExtendedLimitInformation = 9;

        [StructLayout(LayoutKind.Sequential)]
        private struct JOBOBJECT_BASIC_LIMIT_INFORMATION
        {
            public long PerProcessUserTimeLimit;
            public long PerJobUserTimeLimit;
            public uint LimitFlags;
            public UIntPtr MinimumWorkingSetSize;
            public UIntPtr MaximumWorkingSetSize;
            public uint ActiveProcessLimit;
            public UIntPtr Affinity;
            public uint PriorityClass;
            public uint SchedulingClass;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct IO_COUNTERS
        {
            public ulong ReadOperationCount;
            public ulong WriteOperationCount;
            public ulong OtherOperationCount;
            public ulong ReadTransferCount;
            public ulong WriteTransferCount;
            public ulong OtherTransferCount;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct JOBOBJECT_EXTENDED_LIMIT_INFORMATION
        {
            public JOBOBJECT_BASIC_LIMIT_INFORMATION BasicLimitInformation;
            public IO_COUNTERS IoInfo;
            public UIntPtr ProcessMemoryLimit;
            public UIntPtr JobMemoryLimit;
            public UIntPtr PeakProcessMemoryUsed;
            public UIntPtr PeakJobMemoryUsed;
        }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        private static extern IntPtr CreateJobObject(IntPtr securityAttributes, string name);

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern bool SetInformationJobObject(
            IntPtr job, int informationClass,
            ref JOBOBJECT_EXTENDED_LIMIT_INFORMATION information,
            uint informationLength);

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern bool CloseHandle(IntPtr handle);

        private static string QuoteArgument(string value)
        {
            if (value == null)
                throw new ArgumentNullException("value");
            if (value.Length == 0)
                return "\"\"";
            if (value.IndexOfAny(new char[] { ' ', '\t', '\n', '\v', '"' }) < 0)
                return value;

            StringBuilder quoted = new StringBuilder();
            quoted.Append('"');
            int backslashes = 0;
            foreach (char character in value)
            {
                if (character == '\\')
                {
                    backslashes++;
                    continue;
                }
                if (character == '"')
                {
                    quoted.Append('\\', backslashes * 2 + 1);
                    quoted.Append('"');
                    backslashes = 0;
                    continue;
                }
                quoted.Append('\\', backslashes);
                backslashes = 0;
                quoted.Append(character);
            }
            quoted.Append('\\', backslashes * 2);
            quoted.Append('"');
            return quoted.ToString();
        }

        public static string BuildArgumentString(string[] arguments)
        {
            List<string> quoted = new List<string>();
            foreach (string argument in arguments)
                quoted.Add(QuoteArgument(argument));
            return String.Join(" ", quoted.ToArray());
        }

        private static void RecordStage(string path, string stage)
        {
            if (!String.IsNullOrWhiteSpace(path))
                File.AppendAllText(path, "Stage=" + stage + " UTC=" +
                    DateTime.UtcNow.ToString("o") + Environment.NewLine,
                    new UTF8Encoding(false));
        }

        // One writer per live stream, owned by its reader callback. Share
        // read access for readiness polling and flush every complete line.
        private sealed class LiveLineSink
        {
            private readonly string path;
            private StreamWriter writer;
            public Exception Failure { get; private set; }

            public LiveLineSink(string path) { this.path = path; }

            public void Append(string line)
            {
                if (String.IsNullOrWhiteSpace(path) || Failure != null) return;
                try
                {
                    if (writer == null)
                    {
                        writer = new StreamWriter(new FileStream(path,
                            FileMode.Append, FileAccess.Write, FileShare.ReadWrite),
                            new UTF8Encoding(false));
                        writer.AutoFlush = true;
                    }
                    writer.WriteLine(line);
                }
                catch (Exception error) { Failure = error; }
            }

            public void Complete()
            {
                try { if (writer != null) writer.Dispose(); }
                catch (Exception error) { if (Failure == null) Failure = error; }
                finally { writer = null; }
            }
        }

        public static NativeProcessResult Run(
            string fileName, string[] arguments, string workingDirectory,
            int timeoutMilliseconds, int streamDrainMilliseconds)
        {
            return Run(fileName, arguments, workingDirectory,
                timeoutMilliseconds, streamDrainMilliseconds, null, null, null);
        }

        public static NativeProcessResult Run(
            string fileName, string[] arguments, string workingDirectory,
            int timeoutMilliseconds, int streamDrainMilliseconds,
            string liveStdOutPath, string liveStdErrPath,
            string processInfoPath)
        {
            return Run(fileName, arguments, workingDirectory,
                timeoutMilliseconds, streamDrainMilliseconds, liveStdOutPath,
                liveStdErrPath, processInfoPath, null);
        }

        public static NativeProcessResult Run(
            string fileName, string[] arguments, string workingDirectory,
            int timeoutMilliseconds, int streamDrainMilliseconds,
            string liveStdOutPath, string liveStdErrPath,
            string processInfoPath, IDictionary<string, string> environment)
        {
            if (String.IsNullOrWhiteSpace(fileName))
                throw new ArgumentException("Native executable path is empty.", "fileName");
            if (arguments == null)
                throw new ArgumentNullException("arguments");
            if (String.IsNullOrWhiteSpace(workingDirectory))
                throw new ArgumentException("Working directory is empty.", "workingDirectory");
            if (timeoutMilliseconds <= 0 || streamDrainMilliseconds <= 0)
                throw new ArgumentOutOfRangeException("Timeouts must be positive.");

            IntPtr job = IntPtr.Zero;
            Process process = null;
            try
            {
                job = CreateJobObject(IntPtr.Zero, null);
                if (job == IntPtr.Zero)
                    throw new Win32Exception(Marshal.GetLastWin32Error(), "CreateJobObject failed.");

                JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits =
                    new JOBOBJECT_EXTENDED_LIMIT_INFORMATION();
                limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
                if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation,
                        ref limits, (uint)Marshal.SizeOf(typeof(JOBOBJECT_EXTENDED_LIMIT_INFORMATION))))
                    throw new Win32Exception(Marshal.GetLastWin32Error(),
                        "SetInformationJobObject failed.");

                ProcessStartInfo start = new ProcessStartInfo();
                start.FileName = fileName;
                start.Arguments = BuildArgumentString(arguments);
                start.WorkingDirectory = workingDirectory;
                start.UseShellExecute = false;
                start.CreateNoWindow = true;
                start.RedirectStandardOutput = true;
                start.RedirectStandardError = true;
                if (environment != null)
                {
                    foreach (KeyValuePair<string, string> entry in environment)
                    {
                        if (String.IsNullOrWhiteSpace(entry.Key))
                            throw new ArgumentException("Environment variable name is empty.");
                        start.EnvironmentVariables[entry.Key] = entry.Value ?? String.Empty;
                    }
                }

                process = new Process();
                process.StartInfo = start;
                if (!process.Start())
                    throw new InvalidOperationException("Process.Start returned false.");
                if (!AssignProcessToJobObject(job, process.Handle))
                {
                    int error = Marshal.GetLastWin32Error();
                    try { if (!process.HasExited) process.Kill(); } catch { }
                    throw new Win32Exception(error, "AssignProcessToJobObject failed.");
                }
                string processStartedUtc = DateTime.UtcNow.ToString("o");
                if (!String.IsNullOrWhiteSpace(processInfoPath))
                {
                    using (FileStream info = new FileStream(processInfoPath,
                        FileMode.CreateNew, FileAccess.Write, FileShare.Read))
                    using (StreamWriter writer = new StreamWriter(info,
                        new UTF8Encoding(false)))
                    {
                        writer.WriteLine("ProcessId=" + process.Id.ToString());
                        writer.WriteLine("Executable=" + fileName);
                        writer.WriteLine("StartedUtc=" + processStartedUtc);
                    }
                }

                StringBuilder stdout = new StringBuilder();
                StringBuilder stderr = new StringBuilder();
                object stdoutLock = new object();
                object stderrLock = new object();
                LiveLineSink stdoutSink = new LiveLineSink(liveStdOutPath);
                LiveLineSink stderrSink = new LiveLineSink(liveStdErrPath);
                using (ManualResetEvent stdoutClosed = new ManualResetEvent(false))
                using (ManualResetEvent stderrClosed = new ManualResetEvent(false))
                {
                process.OutputDataReceived += delegate(object sender, DataReceivedEventArgs e) {
                    if (e.Data == null) {
                        stdoutSink.Complete();
                        try { stdoutClosed.Set(); } catch (ObjectDisposedException) { }
                        return;
                    }
                    lock (stdoutLock) {
                        stdout.AppendLine(e.Data);
                        stdoutSink.Append(e.Data);
                    }
                };
                process.ErrorDataReceived += delegate(object sender, DataReceivedEventArgs e) {
                    if (e.Data == null) {
                        stderrSink.Complete();
                        try { stderrClosed.Set(); } catch (ObjectDisposedException) { }
                        return;
                    }
                    lock (stderrLock) {
                        stderr.AppendLine(e.Data);
                        stderrSink.Append(e.Data);
                    }
                };
                process.BeginOutputReadLine();
                process.BeginErrorReadLine();
                DateTime waitStarted = DateTime.UtcNow;
                string waitStartedUtc = waitStarted.ToString("o");
                string deadlineUtc = waitStarted.AddMilliseconds(
                    timeoutMilliseconds).ToString("o");
                RecordStage(processInfoPath, "WaitStarted");
                bool exited = process.WaitForExit(timeoutMilliseconds);
                RecordStage(processInfoPath, "WaitReturned");
                string waitCompletedUtc = DateTime.UtcNow.ToString("o");
                int exitCode = exited ? process.ExitCode : 124;
                string terminationRequestedUtc = exited ? null :
                    DateTime.UtcNow.ToString("o");

                RecordStage(processInfoPath, "JobCloseStarted");
                bool jobCloseSucceeded = CloseHandle(job);
                RecordStage(processInfoPath, "JobCloseReturned");
                int jobCloseError = jobCloseSucceeded ? 0 :
                    Marshal.GetLastWin32Error();
                string jobCloseReturnedUtc = DateTime.UtcNow.ToString("o");
                if (jobCloseSucceeded)
                    job = IntPtr.Zero;

                Stopwatch drainWatch = Stopwatch.StartNew();
                bool processStopped = exited || process.WaitForExit(streamDrainMilliseconds);
                string processExitObservedUtc = processStopped && process.HasExited ?
                    DateTime.UtcNow.ToString("o") : null;
                int remainingDrainMilliseconds = Math.Max(0,
                    streamDrainMilliseconds - (int)drainWatch.ElapsedMilliseconds);
                RecordStage(processInfoPath, "DrainStarted");
                bool stdoutDrained = stdoutClosed.WaitOne(remainingDrainMilliseconds);
                RecordStage(processInfoPath, stdoutDrained ? "StdoutDrained" : "StdoutDrainTimeout");
                remainingDrainMilliseconds = Math.Max(0,
                    streamDrainMilliseconds - (int)drainWatch.ElapsedMilliseconds);
                bool stderrDrained = stderrClosed.WaitOne(remainingDrainMilliseconds);
                RecordStage(processInfoPath, stderrDrained ? "StderrDrained" : "StderrDrainTimeout");
                bool streamsDrained = stdoutDrained && stderrDrained;
                if (!streamsDrained)
                {
                    try { process.CancelOutputRead(); } catch { }
                    try { process.CancelErrorRead(); } catch { }
                }
                RecordStage(processInfoPath, "SnapshotStarted");
                // Do not wait indefinitely for a writer after a drain timeout.
                string capturedStdout = String.Empty;
                string capturedStderr = String.Empty;
                if (Monitor.TryEnter(stdoutLock)) {
                    try { capturedStdout = stdout.ToString(); }
                    finally { Monitor.Exit(stdoutLock); }
                }
                if (Monitor.TryEnter(stderrLock)) {
                    try { capturedStderr = stderr.ToString(); }
                    finally { Monitor.Exit(stderrLock); }
                }
                if (streamsDrained && (stdoutSink.Failure != null || stderrSink.Failure != null))
                    throw new IOException("Live capture stream write failed.",
                        stdoutSink.Failure ?? stderrSink.Failure);
                RecordStage(processInfoPath, "SnapshotCompleted");

                return new NativeProcessResult {
                    ProcessId = process.Id,
                    ExitCode = processStopped ? exitCode : 124,
                    TimedOut = !exited || !processStopped || !streamsDrained,
                    StreamDrainTimedOut = !streamsDrained,
                    StdOut = capturedStdout,
                    StdErr = capturedStderr,
                    JobAssigned = true,
                    ProcessTreeClosed = processStopped,
                    ProcessStartedUtc = processStartedUtc,
                    WaitStartedUtc = waitStartedUtc,
                    DeadlineUtc = deadlineUtc,
                    WaitCompletedUtc = waitCompletedUtc,
                    TerminationRequestedUtc = terminationRequestedUtc,
                    JobCloseReturnedUtc = jobCloseReturnedUtc,
                    ProcessExitObservedUtc = processExitObservedUtc,
                    JobCloseSucceeded = jobCloseSucceeded,
                    JobCloseError = jobCloseError
                };
                }
            }
            finally
            {
                if (job != IntPtr.Zero)
                    CloseHandle(job);
                if (process != null)
                {
                    RecordStage(processInfoPath, "DisposeStarted");
                    process.Dispose();
                    RecordStage(processInfoPath, "DisposeCompleted");
                }
            }
        }
    }
}
'@
}

function New-LecS65ExclusiveFile {
    param([Parameter(Mandatory=$true)][string]$Path)

    $parent = Split-Path -Parent $Path
    if (-not (Test-Path -LiteralPath $parent -PathType Container)) {
        throw "Native process log parent does not exist: $parent"
    }
    $stream = [System.IO.File]::Open(
        $Path, [System.IO.FileMode]::CreateNew,
        [System.IO.FileAccess]::Write, [System.IO.FileShare]::Read)
    $stream.Dispose()
}

function Write-LecS65NativeLogs {
    param(
        [Parameter(Mandatory=$true)][string]$LogPath,
        [AllowEmptyString()][string]$StdOut,
        [AllowEmptyString()][string]$StdErr,
        [Parameter(Mandatory=$true)][string]$Summary
    )

    $encoding = New-Object System.Text.UTF8Encoding($true)
    [System.IO.File]::WriteAllText($LogPath + '.stdout.txt', $StdOut, $encoding)
    [System.IO.File]::WriteAllText($LogPath + '.stderr.txt', $StdErr, $encoding)
    $combined = @(
        '=== CHILD STDOUT ==='
        $StdOut
        '=== CHILD STDERR ==='
        $StdErr
        $Summary
    ) -join [Environment]::NewLine
    [System.IO.File]::WriteAllText($LogPath, $combined + [Environment]::NewLine,
        $encoding)
}

function Invoke-LecS65NativeProcess {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory=$true)][string]$Name,
        [Parameter(Mandatory=$true)][string]$FilePath,
        [Parameter(Mandatory=$true)][AllowEmptyCollection()][AllowEmptyString()][string[]]$Arguments,
        [string]$WorkingDirectory = (Get-Location).Path,
        [string]$LogPath,
        [ValidateRange(1, 86400)][int]$TimeoutSeconds = 900,
        [ValidateRange(1, 300)][int]$StreamDrainTimeoutSeconds = 15,
        [string]$LiveStdOutPath,
        [string]$LiveStdErrPath,
        [string]$ProcessInfoPath,
        [hashtable]$EnvironmentVariables,
        [switch]$SuppressConsoleOutput,
        [switch]$AllowPositiveExitCode,
        [switch]$ReturnOnTimeout,
        [switch]$ReturnOnNonZeroExit
    )

    $executable = [System.IO.Path]::GetFullPath($FilePath)
    $working = [System.IO.Path]::GetFullPath($WorkingDirectory)
    if (-not [System.IO.Path]::IsPathRooted($FilePath)) {
        throw "Native executable path is not absolute: $FilePath"
    }
    if (-not [System.IO.Path]::IsPathRooted($WorkingDirectory) -or
        -not (Test-Path -LiteralPath $working -PathType Container)) {
        throw "Native working directory is missing or not absolute: $WorkingDirectory"
    }

    $resolvedLog = $null
    $resolvedLiveStdOut = $null
    $resolvedLiveStdErr = $null
    $resolvedProcessInfo = $null
    if (-not [string]::IsNullOrWhiteSpace($LogPath)) {
        if (-not [System.IO.Path]::IsPathRooted($LogPath)) {
            throw "Native process log path must be absolute: $LogPath"
        }
        $resolvedLog = [System.IO.Path]::GetFullPath($LogPath)
        $logPaths = @(
            $resolvedLog
            ($resolvedLog + '.stdout.txt')
            ($resolvedLog + '.stderr.txt')
        )
        foreach ($path in $logPaths) {
            if (Test-Path -LiteralPath $path) {
                throw "Native process log path already exists: $path"
            }
        }
        foreach ($path in $logPaths) {
            New-LecS65ExclusiveFile -Path $path
        }
    }
    if (-not [string]::IsNullOrWhiteSpace($ProcessInfoPath)) {
        if (-not [System.IO.Path]::IsPathRooted($ProcessInfoPath)) {
            throw "ProcessInfoPath must be absolute: $ProcessInfoPath"
        }
        $resolvedProcessInfo = [System.IO.Path]::GetFullPath($ProcessInfoPath)
        if (Test-Path -LiteralPath $resolvedProcessInfo) {
            throw "ProcessInfoPath already exists: $resolvedProcessInfo"
        }
        if (-not (Test-Path -LiteralPath (Split-Path -Parent $resolvedProcessInfo) `
                -PathType Container)) {
            throw "ProcessInfoPath parent does not exist: $resolvedProcessInfo"
        }
    }
    foreach ($live in @(
            @{ Value=$LiveStdOutPath; Label='LiveStdOutPath'; Variable='resolvedLiveStdOut' },
            @{ Value=$LiveStdErrPath; Label='LiveStdErrPath'; Variable='resolvedLiveStdErr' })) {
        if (-not [string]::IsNullOrWhiteSpace($live.Value)) {
            if (-not [System.IO.Path]::IsPathRooted($live.Value)) {
                throw "$($live.Label) must be absolute: $($live.Value)"
            }
            $resolved = [System.IO.Path]::GetFullPath($live.Value)
            if (Test-Path -LiteralPath $resolved) {
                throw "$($live.Label) already exists: $resolved"
            }
            New-LecS65ExclusiveFile -Path $resolved
            Set-Variable -Name $live.Variable -Value $resolved
        }
    }

    Write-Host ''
    Write-Host ("=== {0} ===" -f $Name) -ForegroundColor Cyan
    try {
        if ($null -ne $EnvironmentVariables -and $EnvironmentVariables.Count -gt 0) {
            $childEnvironment = New-Object 'System.Collections.Generic.Dictionary[string,string]' `
                ([StringComparer]::OrdinalIgnoreCase)
            foreach ($entry in $EnvironmentVariables.GetEnumerator()) {
                $childEnvironment[[string]$entry.Key] = [string]$entry.Value
            }
            $result = [LecS65.NativeProcessRunner]::Run(
                $executable, [string[]]$Arguments, $working,
                [int]($TimeoutSeconds * 1000),
                [int]($StreamDrainTimeoutSeconds * 1000),
                $resolvedLiveStdOut, $resolvedLiveStdErr, $resolvedProcessInfo,
                $childEnvironment)
        }
        else {
            $result = [LecS65.NativeProcessRunner]::Run(
                $executable, [string[]]$Arguments, $working,
                [int]($TimeoutSeconds * 1000),
                [int]($StreamDrainTimeoutSeconds * 1000),
                $resolvedLiveStdOut, $resolvedLiveStdErr, $resolvedProcessInfo)
        }
    }
    catch {
        $message = "$Name failed to start or supervise: $($_.Exception.Message)"
        if ($null -ne $resolvedLog) {
            Write-LecS65NativeLogs -LogPath $resolvedLog -StdOut '' `
                -StdErr ($message + [Environment]::NewLine) `
                -Summary '=== PROCESS START/SUPERVISION FAILURE ==='
        }
        throw $message
    }

    if ($null -ne $resolvedProcessInfo) {
        $metadata = @(
            "WaitStartedUtc=$($result.WaitStartedUtc)"
            "DeadlineUtc=$($result.DeadlineUtc)"
            "WaitCompletedUtc=$($result.WaitCompletedUtc)"
            "TerminationRequestedUtc=$($result.TerminationRequestedUtc)"
            "JobCloseReturnedUtc=$($result.JobCloseReturnedUtc)"
            "JobCloseSucceeded=$($result.JobCloseSucceeded.ToString().ToLowerInvariant())"
            "JobCloseError=$($result.JobCloseError)"
            "ProcessExitObservedUtc=$($result.ProcessExitObservedUtc)"
            "ExitCode=$($result.ExitCode)"
            "TimedOut=$($result.TimedOut.ToString().ToLowerInvariant())"
            "ProcessTreeClosed=$($result.ProcessTreeClosed.ToString().ToLowerInvariant())"
        ) -join [Environment]::NewLine
        [System.IO.File]::AppendAllText($resolvedProcessInfo,
            $metadata + [Environment]::NewLine,
            (New-Object System.Text.UTF8Encoding($false)))
    }
    if ($null -ne $resolvedLog) {
        $summary = if ($result.StreamDrainTimedOut) {
            "=== PROCESS RESULT UNCERTAIN: OUTPUT STREAM DRAIN TIMED OUT; EXIT CODE: $($result.ExitCode) ==="
        }
        elseif ($result.TimedOut) {
            "=== PROCESS TIMEOUT; EXIT CODE: $($result.ExitCode) ==="
        }
        else {
            "=== PROCESS EXIT CODE: $($result.ExitCode) ==="
        }
        Write-LecS65NativeLogs -LogPath $resolvedLog -StdOut $result.StdOut `
            -StdErr $result.StdErr -Summary $summary
    }
    if (-not $SuppressConsoleOutput -and -not [string]::IsNullOrEmpty($result.StdOut)) {
        Write-Host $result.StdOut.TrimEnd([char[]]@("`r", "`n"))
    }
    if (-not $SuppressConsoleOutput -and -not [string]::IsNullOrEmpty($result.StdErr)) {
        [Console]::Error.Write($result.StdErr)
    }
    if ($result.TimedOut -and -not $ReturnOnTimeout) {
        throw "$Name timed out after $TimeoutSeconds seconds; its assigned process tree was terminated."
    }
    if ($result.ExitCode -ne 0 -and
        -not ($AllowPositiveExitCode -and $result.ExitCode -gt 0) -and
        -not $ReturnOnNonZeroExit) {
        throw "$Name failed with exit code $($result.ExitCode)."
    }
    return $result
}
