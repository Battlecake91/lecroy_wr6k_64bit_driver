<#
.SYNOPSIS
  Validate a private, lossless XStream user-mode IOCTL capture.
.DESCRIPTION
  Validates complete CFDC2110 family-2 opcode 0x03 records without printing or
  copying the opaque request or response bytes into the repository. The result
  contains hashes and protocol metadata only.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$TracePath,
    [Parameter(Mandatory=$true)][string]$ResultPath,
    [Parameter(Mandatory=$true)][string]$PrivateEvidenceRoot,
    [Parameter(Mandatory=$true)][string]$RepositoryRoot,
    [string]$CaptureResultPath,
    [switch]$ClassifyOnly,
    [ValidateRange(0,1000)][int]$ExpectedRequestCount = 0,
    [ValidatePattern('^$|^[0-9a-fA-F]{64}$')][string]$ExpectedRequestHash = ''
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Get-AbsolutePath {
    param([string]$Path,[string]$Label)
    if (-not [IO.Path]::IsPathRooted($Path)) {
        throw "$Label must be absolute."
    }
    return [IO.Path]::GetFullPath($Path)
}

function Test-ContainedPath {
    param([string]$Path,[string]$Root)
    $rootWithSeparator = $Root.TrimEnd('\') + '\'
    return $Path.StartsWith(
        $rootWithSeparator,[StringComparison]::OrdinalIgnoreCase)
}

function Convert-HexBytes {
    param([string]$Hex,[int]$ExpectedBytes,[string]$Label)
    if ($null -eq $Hex -or $Hex.Length -ne $ExpectedBytes * 2 -or
        $Hex -notmatch '^[0-9a-fA-F]*$') {
        throw "$Label is not a complete $ExpectedBytes-byte hex value."
    }
    $bytes = New-Object byte[] $ExpectedBytes
    for ($i=0; $i -lt $ExpectedBytes; $i++) {
        $bytes[$i] = [Convert]::ToByte($Hex.Substring($i*2,2),16)
    }
    return ,$bytes
}

function Get-ByteHash {
    param([byte[]]$Bytes)
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        return ([BitConverter]::ToString($sha.ComputeHash($Bytes))).Replace('-','')
    }
    finally { $sha.Dispose() }
}

function Assert-Opcode03Shape {
    param([byte[]]$Bytes)
    if ($Bytes.Length -ne 130 -or
        $Bytes[0] -ne 6 -or $Bytes[1] -ne 0 -or
        $Bytes[2] -ne 112 -or $Bytes[3] -ne 0 -or
        $Bytes[4] -ne 3 -or $Bytes[5] -ne 0 -or
        $Bytes[6] -ne 0xFB -or $Bytes[7] -ne 0xA5 -or
        $Bytes[8] -ne 0x40 -or $Bytes[9] -ne 2 -or
        $Bytes[10] -ne 3 -or
        $Bytes[120] -ne 8 -or $Bytes[121] -ne 0 -or
        $Bytes[122] -ne 2 -or $Bytes[123] -ne 0 -or
        $Bytes[124] -ne 3 -or $Bytes[125] -ne 0 -or
        $Bytes[126] -ne 0xFB -or $Bytes[127] -ne 0x85 -or
        $Bytes[128] -ne 0x40 -or $Bytes[129] -ne 0) {
        throw 'Captured request does not match the exact opcode 0x03 framing.'
    }
}

function Write-JsonExclusive {
    param([string]$Path,[object]$Value)
    $temporary = "$Path.tmp.$([Guid]::NewGuid().ToString('N'))"
    try {
        $stream = [IO.File]::Open($temporary,[IO.FileMode]::CreateNew,
            [IO.FileAccess]::Write,[IO.FileShare]::None)
        try {
            $json = ($Value | ConvertTo-Json -Depth 8) + [Environment]::NewLine
            $bytes = (New-Object Text.UTF8Encoding($false)).GetBytes($json)
            $stream.Write($bytes,0,$bytes.Length)
            $stream.Flush($true)
        }
        finally { $stream.Dispose() }
        [IO.File]::Move($temporary,$Path)
    }
    catch {
        if (Test-Path -LiteralPath $temporary) {
            Remove-Item -LiteralPath $temporary -Force
        }
        throw
    }
}

$trace = Get-AbsolutePath $TracePath 'TracePath'
$result = Get-AbsolutePath $ResultPath 'ResultPath'
$privateRoot = Get-AbsolutePath $PrivateEvidenceRoot 'PrivateEvidenceRoot'
$repository = Get-AbsolutePath $RepositoryRoot 'RepositoryRoot'

if (-not (Test-Path -LiteralPath $privateRoot -PathType Container)) {
    throw 'PrivateEvidenceRoot does not exist.'
}
if ((Test-ContainedPath -Path $privateRoot -Root $repository) -or
    $privateRoot.Equals($repository,[StringComparison]::OrdinalIgnoreCase)) {
    throw 'Private evidence must remain outside the public repository.'
}
if ((-not (Test-ContainedPath -Path $trace -Root $privateRoot)) -or
    -not (Test-ContainedPath -Path $result -Root $privateRoot)) {
    throw 'TracePath and ResultPath must be contained by PrivateEvidenceRoot.'
}
if (-not (Test-Path -LiteralPath $trace -PathType Leaf)) {
    throw 'TracePath does not exist.'
}
if (Test-Path -LiteralPath $result) {
    throw 'ResultPath already exists.'
}

if ($ClassifyOnly) {
    $classification = 'UNKNOWN_TERMINATION'
    $reason = 'Capture finalization metadata is missing or invalid.'
    $metadata = $null
    $headerCount = 0
    $footerCount = 0
    $traceRecordCount = 0
    $sequences = New-Object 'System.Collections.Generic.HashSet[long]'
    $maxSequence = [long]0
    $corrupt = $false
    $traceHeader = $null
    $traceFooter = $null
    if ([string]::IsNullOrWhiteSpace($CaptureResultPath) -or
        -not [IO.Path]::IsPathRooted($CaptureResultPath)) {
        throw 'ClassifyOnly requires an absolute CaptureResultPath.'
    }
    $captureResult = Get-AbsolutePath $CaptureResultPath 'CaptureResultPath'
    if (-not (Test-ContainedPath -Path $captureResult -Root $privateRoot) -or
        -not (Test-Path -LiteralPath $captureResult -PathType Leaf)) {
        throw 'CaptureResultPath must be an existing file inside PrivateEvidenceRoot.'
    }
    try { $metadata = Get-Content -Raw -LiteralPath $captureResult | ConvertFrom-Json }
    catch { $metadata = $null }
    try {
        $classificationReader = New-Object IO.StreamReader(
            $trace,[Text.Encoding]::UTF8,$true)
        try {
            while (($line = $classificationReader.ReadLine()) -ne $null) {
                if ([string]::IsNullOrWhiteSpace($line)) { continue }
                try { $record = $line | ConvertFrom-Json }
                catch { $corrupt = $true; break }
                if ($footerCount -ne 0 -or
                    ($headerCount -eq 0 -and $record.type -ne 'legacy_xstream_user_trace')) {
                    $corrupt = $true
                    break
                }
                if ($record.type -eq 'legacy_xstream_user_trace') {
                    $headerCount++
                    $traceHeader = $record
                }
                elseif ($record.type -eq 'trace_footer') {
                    $footerCount++
                    $traceFooter = $record
                    if ($record.write_failed -isnot [bool]) { $corrupt = $true }
                }
                else {
                    $sequence = [long]0
                    if (-not [long]::TryParse([string]$record.seq,[ref]$sequence) -or
                        $sequence -lt 1 -or -not $sequences.Add($sequence)) {
                        $corrupt = $true
                        break
                    }
                    $maxSequence = [Math]::Max($maxSequence,$sequence)
                    $traceRecordCount++
                }
            }
        }
        finally { $classificationReader.Dispose() }
    }
    catch { $corrupt = $true }

    if ($corrupt -or $headerCount -ne 1 -or $footerCount -gt 1 -or
        ($null -ne $traceFooter -and [bool]$traceFooter.write_failed) -or
        ($null -ne $metadata -and [bool]$metadata.footer_write_failed)) {
        $classification = 'CORRUPT_OR_TRUNCATED'
        $reason = 'Trace JSONL is malformed or its header/footer structure is invalid.'
    }
    elseif ($null -ne $metadata -and [int]$metadata.schema -eq 1 -and
        [int]$traceHeader.pid -eq [int]$metadata.target_pid -and
        $null -ne $traceFooter -and -not [bool]$traceFooter.write_failed -and
        [bool]$metadata.footer_present -and
        -not [bool]$metadata.footer_write_failed -and
        [bool]$metadata.parent_flush_succeeded -and
        [long]$traceFooter.records -eq $traceRecordCount -and
        $maxSequence -eq $traceRecordCount -and
        [string]$metadata.capture_classification -eq 'complete_normal' -and
        [string]$metadata.termination -eq 'process_exited') {
        $classification = 'COMPLETE_NORMAL_CAPTURE'
        $reason = 'Target exited, the hook footer and record sequence agree, and the parent flushed the trace.'
    }
    elseif ($null -ne $metadata -and
        [string]$metadata.termination -like 'launcher_*_terminated' -and
        -not $corrupt -and $headerCount -eq 1 -and $footerCount -eq 0) {
        $classification = 'VALID_PARTIAL_LAUNCHER_TERMINATION'
        $reason = 'The launcher confirms that it terminated the target after its bounded timeout.'
    }
    elseif (-not $corrupt -and $headerCount -eq 1 -and $footerCount -eq 0) {
        $classification = 'UNKNOWN_TERMINATION'
        $reason = 'The valid trace prefix has no footer; exit status alone cannot distinguish crash, forced termination, or detach failure.'
    }
    else {
        $classification = 'UNKNOWN_TERMINATION'
        $reason = 'Trace structure is readable, but external finalization evidence is incomplete or inconsistent.'
    }
    Write-JsonExclusive -Path $result -Value ([ordered]@{
        Schema=1; Classification=$classification; Reason=$reason
        ClassifiedUtc=[DateTime]::UtcNow.ToString('o')
        TargetPid=if($metadata){$metadata.target_pid}else{$null}
        TargetExitCode=if($metadata){$metadata.target_exit_code}else{$null}
        Termination=if($metadata){$metadata.termination}else{$null}
        TraceRecordCount=$traceRecordCount; HeaderCount=$headerCount
        FooterCount=$footerCount
        TraceSha256=(Get-FileHash -Algorithm SHA256 -LiteralPath $trace).Hash
        OpaqueBytesIncluded=$false
    })
    Write-Host "XStream capture classification: $classification"
    exit 0
}

$records = New-Object System.Collections.Generic.List[object]
$lineNumber = 0
$header = $null
$footer = $null
$reader = New-Object IO.StreamReader($trace,[Text.Encoding]::UTF8,$true)
try {
    while (($line = $reader.ReadLine()) -ne $null) {
        $lineNumber++
        if ([string]::IsNullOrWhiteSpace($line)) { continue }
        try { $record = $line | ConvertFrom-Json }
        catch { throw "Trace JSON is malformed at line $lineNumber." }
        if ($record.type -eq 'legacy_xstream_user_trace') { $header = $record }
        elseif ($record.type -eq 'trace_footer') { $footer = $record }
        elseif (($record.type -eq 'ioctl' -or $record.type -eq 'nt_ioctl') -and
            [string]$record.ioctl -eq '0xCFDC2110' -and
            [int]$record.input_length -eq 130 -and
            [int]$record.output_length -eq 14) {
            [void]$records.Add($record)
        }
    }
}
finally { $reader.Dispose() }

if ($null -eq $header -or [int]$header.format_version -lt 4 -or
    [int]$header.capture_limit -lt 130 -or
    [uint64]$header.qpc_frequency -eq 0) {
    throw 'Trace header does not prove lossless format version 4 readiness.'
}
if ($null -eq $footer -or [bool]$footer.write_failed) {
    throw 'Trace footer is missing or reports a capture write failure.'
}
if (-not [string]::IsNullOrWhiteSpace($CaptureResultPath)) {
    $captureResult = Get-AbsolutePath $CaptureResultPath 'CaptureResultPath'
    if (-not (Test-ContainedPath -Path $captureResult -Root $privateRoot) -or
        -not (Test-Path -LiteralPath $captureResult -PathType Leaf)) {
        throw 'CaptureResultPath must exist inside PrivateEvidenceRoot.'
    }
    $captureMetadata = Get-Content -Raw -LiteralPath $captureResult | ConvertFrom-Json
    if ([int]$captureMetadata.schema -ne 1 -or
        [int]$captureMetadata.target_pid -ne [int]$header.pid -or
        [int64]$captureMetadata.target_exit_code -ne 0 -or
        [string]$captureMetadata.termination -ne 'process_exited' -or
        -not [bool]$captureMetadata.footer_present -or
        [bool]$captureMetadata.footer_write_failed -or
        -not [bool]$captureMetadata.parent_flush_succeeded -or
        [string]$captureMetadata.capture_classification -ne 'complete_normal') {
        throw 'External process-exit metadata does not prove complete normal capture.'
    }
}
if ($records.Count -eq 0) { throw 'No target opcode 0x03 records were captured.' }
if ($ExpectedRequestCount -ne 0 -and $records.Count -ne $ExpectedRequestCount) {
    throw "Expected $ExpectedRequestCount target requests; captured $($records.Count)."
}

$seenSequence = @{}
$requestHashes = New-Object System.Collections.Generic.List[string]
$summaries = New-Object System.Collections.Generic.List[object]
foreach ($record in @($records | Sort-Object {[int64]$_.seq})) {
    $sequence = [int64]$record.seq
    if ($seenSequence.ContainsKey($sequence)) { throw 'Duplicate trace sequence value.' }
    $seenSequence[$sequence] = $true
    if ([int]$record.input_captured -ne 130 -or [bool]$record.input_truncated -or
        [int]$record.family -ne 2 -or [int]$record.opcode -ne 3 -or
        [uint64]$record.timestamp_filetime_utc -eq 0 -or
        [string]::IsNullOrWhiteSpace([string]$record.handle)) {
        throw "Target request sequence $sequence is incomplete or uncorrelated."
    }
    $requestBytes = Convert-HexBytes -Hex ([string]$record.input_hex) `
        -ExpectedBytes 130 -Label "Request sequence $sequence"
    Assert-Opcode03Shape -Bytes $requestBytes
    $requestHash = Get-ByteHash -Bytes $requestBytes
    [void]$requestHashes.Add($requestHash)
    if (-not [string]::IsNullOrWhiteSpace($ExpectedRequestHash) -and
        $requestHash -ne $ExpectedRequestHash.ToUpperInvariant()) {
        throw "Request sequence $sequence does not match ExpectedRequestHash."
    }

    $returned = if ($record.type -eq 'ioctl') {
        [int64]$record.bytes_returned
    } else { [int64]$record.information }
    if ([bool]$record.pending) {
        throw "Target request sequence $sequence is asynchronous; completion output is unavailable."
    }
    if ($returned -lt 0 -or $returned -gt 14 -or
        [bool]$record.output_truncated -or
        [int]$record.output_captured -ne [int]$returned) {
        throw "Target response sequence $sequence is incomplete."
    }
    $responseBytes = Convert-HexBytes -Hex ([string]$record.output_hex) `
        -ExpectedBytes ([int]$returned) -Label "Response sequence $sequence"
    $timestamp = [DateTime]::FromFileTimeUtc([int64]$record.timestamp_filetime_utc)
    [void]$summaries.Add([ordered]@{
        Sequence = $sequence
        ThreadId = [int64]$record.tid
        Handle = [string]$record.handle
        TimestampUtc = $timestamp.ToString('o')
        DurationMicroseconds = [uint64]$record.duration_us
        Api = [string]$record.type
        RequestSha256 = $requestHash
        ResponseBytes = $returned
        ResponseSha256 = Get-ByteHash -Bytes $responseBytes
        NtStatus = if ($record.type -eq 'nt_ioctl') {[string]$record.ntstatus} else {$null}
        Success = if ($record.type -eq 'ioctl') {[bool]$record.success} else {$null}
        LastError = if ($record.type -eq 'ioctl') {[int64]$record.last_error} else {$null}
    })
}

$uniqueHashes = @($requestHashes | Sort-Object -Unique)
$resultValue = [ordered]@{
    Schema = 1
    Result = 'PASS'
    ValidatedUtc = [DateTime]::UtcNow.ToString('o')
    TraceSha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath $trace).Hash
    TraceFormatVersion = [int]$header.format_version
    RequestCount = $records.Count
    UniqueRequestHashes = $uniqueHashes
    AllRequestsIdentical = ($uniqueHashes.Count -eq 1)
    Requests = $summaries.ToArray()
    OpaqueBytesIncluded = $false
}
Write-JsonExclusive -Path $result -Value $resultValue
Write-Host "XStream IOCTL capture validation PASS: $($records.Count) complete request(s)."
Write-Host "Opaque request and response bytes remain only in the private trace."
