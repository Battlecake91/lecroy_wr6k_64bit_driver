<#
.SYNOPSIS
  Build, regress and stage a hash-frozen WR6k driver package without installing it.
.DESCRIPTION
  The default mode creates an unsigned validation package. Signing is opt-in and
  requires an exact LocalMachine certificate thumbprint. This script never
  installs a package, changes PnP state or opens a device.
.PARAMETER ExpectedDriverTreeCommit
  Reviewed commit whose driver/ and include/ trees must match the current tree.
.PARAMETER RuntimeConfiguration
  Debug or Release binary to place in the package. Both configurations are built.
.PARAMETER DriverVer
  Explicit INF identity in MM/dd/yyyy,a.b.c.d form. It is never synthesized.
.PARAMETER OutputRoot
  New output directory. The script refuses to overwrite an existing path.
.PARAMETER PnpStatusDiagnostics
  Build both configurations with the reviewed PnP status diagnostics enabled
  and require the selected SYS to contain the diagnostic marker.
.PARAMETER WdmV3MamDma
  Build both configurations with the development-only WDM-v3 MAM DMA launch
  gate enabled and require the selected SYS and manifest to identify that mode.
.PARAMETER WdmV3MttDma
  Enable the bounded WDM-v3 MTT helper path. Requires WDM-v3 MAM and a
  positive shared launch budget; never authorizes installation or launch.
.PARAMETER FirstMamExperimentOnly
  Restrict the gated MAM build to one 16-byte channel-0x30/config-0xC00 request
  per loaded FDO, with exactly one segment and a terminator.
.PARAMETER Sign
  Opt in to SYS/CAT signing. Never use without separate owner authorization.
.PARAMETER CertificateThumbprint
  Exact SHA-1 thumbprint in Cert:\LocalMachine\My. Required with -Sign.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[0-9a-fA-F]{40}$')]
    [string]$ExpectedDriverTreeCommit,

    [Parameter(Mandatory=$true)]
    [ValidateSet('Debug', 'Release')]
    [string]$RuntimeConfiguration,

    [Parameter(Mandatory=$true)]
    [ValidatePattern('^(0[1-9]|1[0-2])/(0[1-9]|[12][0-9]|3[01])/([0-9]{4}),([0-9]+\.){3}[0-9]+$')]
    [string]$DriverVer,

    [Parameter(Mandatory=$true)]
    [string]$OutputRoot,

    [switch]$PnpStatusDiagnostics,

    [switch]$WdmV3MamDma,

    [switch]$WdmV3MttDma,

    [switch]$FirstMamExperimentOnly,

    [ValidateRange(0, 1000000)]
    [int]$MamLaunchLimit = 0,

    [switch]$Sign,

    [ValidatePattern('^[0-9a-fA-F]{40}$')]
    [string]$CertificateThumbprint
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'native-process.ps1')

$repo = Split-Path -Parent $PSScriptRoot
$output = [System.IO.Path]::GetFullPath($OutputRoot)
$packageDir = Join-Path $output 'package'
$evidenceDir = Join-Path $output 'evidence'
$transcriptPath = Join-Path $evidenceDir 'workflow-transcript.txt'
$manifestPath = Join-Path $evidenceDir 'manifest.json'
$manifestHashPath = Join-Path $evidenceDir 'manifest.sha256'

$toolPaths = [ordered]@{
    MSBuild = 'C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe'
    CL = 'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC\14.41.34120\bin\Hostx64\x64\cl.exe'
    LINK = 'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC\14.41.34120\bin\Hostx64\x64\link.exe'
    DUMPBIN = 'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC\14.41.34120\bin\Hostx64\x64\dumpbin.exe'
    InfVerif = 'C:\Program Files (x86)\Windows Kits\10\Tools\10.0.28000.0\x64\infverif.exe'
    Inf2Cat = 'C:\Program Files (x86)\Windows Kits\10\bin\10.0.28000.0\x86\Inf2Cat.exe'
    SignTool = 'C:\Program Files (x86)\Windows Kits\10\bin\10.0.28000.0\x64\signtool.exe'
    SourceTool = 'C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\srcsrv\srctool.exe'
    SymChk = 'C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\symchk.exe'
}

function Invoke-GitCapture {
    param([Parameter(Mandatory=$true)][string[]]$Arguments)

    $git = (Get-Command git.exe -ErrorAction Stop).Source
    $result = Invoke-LecS65NativeProcess -Name 'Git' -FilePath $git `
        -Arguments $Arguments -WorkingDirectory $repo -TimeoutSeconds 60
    return $result.StdOut.Trim()
}

function Invoke-ExternalCaptured {
    param(
        [Parameter(Mandatory=$true)][string]$Name,
        [Parameter(Mandatory=$true)][string]$FilePath,
        [Parameter(Mandatory=$true)][string[]]$Arguments,
        [Parameter(Mandatory=$true)][string]$LogPath,
        [ValidateRange(1, 86400)][int]$TimeoutSeconds = 900,
        [switch]$AllowPositiveExitCode
    )

    $result = Invoke-LecS65NativeProcess -Name $Name -FilePath $FilePath `
        -Arguments $Arguments -WorkingDirectory $repo -LogPath $LogPath `
        -TimeoutSeconds $TimeoutSeconds -AllowPositiveExitCode:$AllowPositiveExitCode
    return @($result.StdOut -split "`r?`n")
}

function Invoke-ScriptCaptured {
    param(
        [Parameter(Mandatory=$true)][string]$Name,
        [Parameter(Mandatory=$true)][string]$FilePath,
        [Parameter(Mandatory=$true)][hashtable]$Arguments,
        [Parameter(Mandatory=$true)][string]$LogPath
    )

    Write-Host ""
    Write-Host ("=== {0} ===" -f $Name) -ForegroundColor Cyan
    $global:LASTEXITCODE = 0
    $result = @(& $FilePath @Arguments 2>&1)
    $invocationSucceeded = $?
    $exitCode = $LASTEXITCODE
    $result | Tee-Object -LiteralPath $LogPath | Out-Host
    if (-not $invocationSucceeded -or $exitCode -ne 0) {
        throw "$Name failed with exit code $exitCode."
    }
    return $result
}

function Assert-DriverVer {
    param([Parameter(Mandatory=$true)][string]$Value)

    if ($Value -notmatch '^(0[1-9]|1[0-2])/(0[1-9]|[12][0-9]|3[01])/([0-9]{4}),([0-9]+\.){3}[0-9]+$') {
        throw "Invalid DriverVer syntax: $Value"
    }
    $parts = $Value.Split(',', 2)
    $date = [datetime]::ParseExact(
        $parts[0], 'MM/dd/yyyy',
        [System.Globalization.CultureInfo]::InvariantCulture,
        [System.Globalization.DateTimeStyles]::None)
    $versionParts = @($parts[1].Split('.') | ForEach-Object { [uint32]$_ })
    if ($versionParts.Count -ne 4 -or @($versionParts | Where-Object { $_ -gt 65535 }).Count -ne 0) {
        throw "DriverVer components must be in the range 0..65535: $Value"
    }
    if ($date.Date -gt (Get-Date).ToUniversalTime().Date) {
        throw "DriverVer date is in the future in UTC: $Value"
    }
}

function Test-AsciiMarker {
    param(
        [Parameter(Mandatory=$true)][string]$Path,
        [Parameter(Mandatory=$true)][string]$Marker
    )

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Marker inspection target is missing: $Path"
    }
    $bytes = [System.IO.File]::ReadAllBytes($Path)
    $text = [System.Text.Encoding]::ASCII.GetString($bytes)
    return $text.Contains($Marker)
}

function Assert-PnpDiagnosticMarkerState {
    param(
        [Parameter(Mandatory=$true)][string]$Path,
        [Parameter(Mandatory=$true)][bool]$ExpectedEnabled
    )

    $present = Test-AsciiMarker -Path $Path -Marker 'PNP_STATUS:'
    if ($present -ne $ExpectedEnabled) {
        throw "PnP diagnostic marker state mismatch for $Path; expected enabled=$ExpectedEnabled, found marker=$present."
    }
}

function Assert-WdmV3MamDmaMarkerState {
    param(
        [Parameter(Mandatory=$true)][string]$Path,
        [Parameter(Mandatory=$true)][bool]$ExpectedEnabled
    )

    $present = Test-AsciiMarker -Path $Path `
        -Marker 'LECS65_WDM_V3_MAM_DMA_ENABLED'
    if ($present -ne $ExpectedEnabled) {
        throw "WDM-v3 MAM DMA marker state mismatch in $Path. Expected=$ExpectedEnabled Actual=$present"
    }
}

function Assert-WdmV3MttDmaMarkerState {
    param(
        [Parameter(Mandatory=$true)][string]$Path,
        [Parameter(Mandatory=$true)][bool]$ExpectedEnabled
    )
    $present = Test-AsciiMarker -Path $Path -Marker 'LECS65_WDM_V3_MTT_DMA_ENABLED'
    if ($present -ne $ExpectedEnabled) {
        throw "WDM-v3 MTT DMA marker mismatch in $Path. Expected=$ExpectedEnabled Actual=$present"
    }
}

function Assert-FirstMamExperimentMarkerState {
    param(
        [Parameter(Mandatory=$true)][string]$Path,
        [Parameter(Mandatory=$true)][bool]$ExpectedEnabled
    )
    $present = Test-AsciiMarker -Path $Path `
        -Marker 'LECS65_FIRST_MAM_EXPERIMENT_ONLY'
    if ($present -ne $ExpectedEnabled) {
        throw "First MAM experiment marker mismatch in $Path. Expected=$ExpectedEnabled Actual=$present"
    }
}

function Assert-MamLaunchLimitMarkerState {
    param(
        [Parameter(Mandatory=$true)][string]$Path,
        [Parameter(Mandatory=$true)][int]$ExpectedLimit
    )
    $present = Test-AsciiMarker -Path $Path `
        -Marker ("LECS65_MAM_LAUNCH_LIMIT={0}" -f $ExpectedLimit)
    if (($ExpectedLimit -gt 0) -ne $present) {
        throw "MAM launch-limit marker mismatch in $Path. ExpectedLimit=$ExpectedLimit Present=$present"
    }
}

function New-ExclusiveOutputRoot {
    param([Parameter(Mandatory=$true)][string]$Path)

    $parent = Split-Path -Parent $Path
    if (-not (Test-Path -LiteralPath $parent -PathType Container)) {
        [System.IO.Directory]::CreateDirectory($parent) | Out-Null
    }
    try {
        New-Item -ItemType Directory -Path $Path -ErrorAction Stop | Out-Null
    }
    catch {
        throw "OutputRoot already exists or could not be created exclusively: $Path"
    }
}

function Get-CodeSigningEkuOids {
    param([Parameter(Mandatory=$true)]$Certificate)

    $extension = @($Certificate.Extensions |
        Where-Object { $_.Oid.Value -eq '2.5.29.37' })
    if ($extension.Count -ne 1) {
        return @()
    }
    $eku = [System.Security.Cryptography.X509Certificates.X509EnhancedKeyUsageExtension]::new(
        $extension[0].RawData, $extension[0].Critical)
    return @($eku.EnhancedKeyUsages | ForEach-Object { $_.Value })
}

function Assert-CertificateMetadata {
    param(
        [Parameter(Mandatory=$true)]$Metadata,
        [Parameter(Mandatory=$true)][string]$ExpectedThumbprint
    )

    if ($Metadata.Thumbprint -ne $ExpectedThumbprint.ToUpperInvariant() -or
        $Metadata.EkuOids -notcontains '1.3.6.1.5.5.7.3.3' -or
        -not $Metadata.HasPrivateKey -or
        -not $Metadata.ChainBuild -or
        (Get-Date) -lt $Metadata.NotBefore -or
        (Get-Date) -gt $Metadata.NotAfter) {
        throw 'The selected certificate metadata is not currently usable for local code signing.'
    }
}

function Get-ContainedRelativeFilePath {
    param(
        [Parameter(Mandatory=$true)][string]$Root,
        [Parameter(Mandatory=$true)][string]$Path
    )

    $rootFull = [System.IO.Path]::GetFullPath($Root)
    $pathFull = [System.IO.Path]::GetFullPath($Path)
    $rootPathRoot = [System.IO.Path]::GetPathRoot($rootFull)
    $pathPathRoot = [System.IO.Path]::GetPathRoot($pathFull)
    if (-not [string]::Equals($rootPathRoot, $pathPathRoot,
            [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Path is on a different root than the artifact root: $pathFull"
    }
    if (-not (Test-Path -LiteralPath $rootFull -PathType Container)) {
        throw "Artifact root does not exist or is not a directory: $rootFull"
    }
    if (-not (Test-Path -LiteralPath $pathFull -PathType Leaf)) {
        throw "Artifact file does not exist: $pathFull"
    }

    $separator = [System.IO.Path]::DirectorySeparatorChar
    $alternateSeparator = [System.IO.Path]::AltDirectorySeparatorChar
    $rootPrefix = $rootFull.TrimEnd($separator, $alternateSeparator)
    if ($rootPrefix.Length -eq 2 -and $rootPrefix[1] -eq ':') {
        $rootPrefix += $separator
    }
    elseif (-not $rootPrefix.EndsWith([string]$separator)) {
        $rootPrefix += $separator
    }
    if (-not $pathFull.StartsWith($rootPrefix,
            [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Artifact file escapes the intended root: $pathFull"
    }

    $relative = $pathFull.Substring($rootPrefix.Length)
    if ([string]::IsNullOrWhiteSpace($relative) -or
        [System.IO.Path]::IsPathRooted($relative)) {
        throw "Unable to derive a bounded relative artifact path: $pathFull"
    }
    return $relative.Replace($alternateSeparator, $separator)
}

function Assert-PackageSignatureState {
    param(
        [Parameter(Mandatory=$true)][bool]$SigningRequested,
        [Parameter(Mandatory=$true)]$SysSignature,
        [Parameter(Mandatory=$true)]$CatSignature,
        [string]$ExpectedThumbprint
    )

    if ($SigningRequested) {
        if ([string]::IsNullOrWhiteSpace($ExpectedThumbprint) -or
            $SysSignature.Status.ToString() -ne 'Valid' -or
            $CatSignature.Status.ToString() -ne 'Valid' -or
            $null -eq $SysSignature.SignerCertificate -or
            $null -eq $CatSignature.SignerCertificate -or
            $SysSignature.SignerCertificate.Thumbprint -ne $ExpectedThumbprint -or
            $CatSignature.SignerCertificate.Thumbprint -ne $ExpectedThumbprint) {
            throw 'Final SYS/CAT signature verification failed.'
        }
    }
    elseif ($SysSignature.Status.ToString() -ne 'NotSigned' -or
        $CatSignature.Status.ToString() -ne 'NotSigned') {
        throw 'Unsigned validation mode produced an unexpectedly signed artifact.'
    }
}

function Get-ExpectedRegressionSuiteIds {
    return @(
        'source-abi', 'pre-go-side-effects', 'mdl-only-registration',
        'dma-layout', 'dma-ownership',
        'dma-transaction', 'dma-v3-transfer', 'sg-bridge', 'sg-sync-v3',
        'pnp-publication', 'pnp-irp-lifetime', 'lecdiag-command-chain',
        'no-launch-preparation', 'runtime-lifetime', 'process-dma-lifetime',
        'runtime-baseline', 'frozen-package-signing', 'crash-dump-readiness',
        'system-image-readiness', 'recovery-layout', 'codex-continuation',
        'dma-completion', 'dma-interleavings', 'inten-functional'
    )
}

function Get-RegressionSuiteOutcomes {
    param([Parameter(Mandatory=$true)][string]$Text)

    $definitions = @(
        @{ Id='source-abi'; Pattern='(?m)^DRY REGRESSION: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='pre-go-side-effects'; Pattern='(?m)^PRE-GO SIDE EFFECTS: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='mdl-only-registration'; Pattern='(?m)^MDL-ONLY REGISTRATION: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='dma-layout'; Pattern='(?m)^DMA LAYOUT: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='dma-ownership'; Pattern='(?m)^DMA OWNERSHIP: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='dma-transaction'; Pattern='(?m)^DMA transaction tests: (?<passed>\d+)/(?<total>\d+) checks passed; hardware launch unavailable\r?$' }
        @{ Id='dma-v3-transfer'; Pattern='(?m)^DMA V3 EXPLICIT TRANSFER: (?<passed>\d+)/(?<total>\d+) passed; hardware launch absent\r?$' }
        @{ Id='sg-bridge'; Pattern='(?m)^SG BRIDGE MOCK: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='sg-sync-v3'; Pattern='(?m)^SG SYNC V3: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='pnp-publication'; Pattern='(?m)^PNP PUBLICATION: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='pnp-irp-lifetime'; Pattern='(?m)^PNP IRP LIFETIME: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='lecdiag-command-chain'; Pattern='(?m)^LECDIAG COMMAND CHAIN: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='no-launch-preparation'; Pattern='(?m)^NO-LAUNCH PREPARATION TESTS: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='runtime-lifetime'; Pattern='(?m)^RUNTIME LIFETIME AUDIT: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='process-dma-lifetime'; Pattern='(?m)^PROCESS DMA LIFETIME MODEL: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='runtime-baseline'; Pattern='(?m)^RUNTIME BASELINE TESTS: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='frozen-package-signing'; Pattern='(?m)^FROZEN PACKAGE SIGNING CONTRACTS: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='crash-dump-readiness'; Pattern='(?m)^CRASH DUMP READINESS: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='system-image-readiness'; Pattern='(?m)^SYSTEM IMAGE READINESS: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='recovery-layout'; Pattern='(?m)^RECOVERY LAYOUT: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='codex-continuation'; Pattern='(?m)^CODEX CONTINUATION: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='dma-completion'; Pattern='(?m)^DMA COMPLETION: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='dma-interleavings'; Pattern='(?m)^DMA INTERLEAVINGS: (?<passed>\d+)/(?<total>\d+) passed; (?<failed>\d+) failed\.\r?$' }
        @{ Id='inten-functional'; Pattern='(?m)^INTEN functional: (?<passed>\d+) PASS, (?<failed>\d+) FAIL, (?<skipped>\d+) SKIP\r?$' }
    )
    $outcomes = @()
    foreach ($definition in $definitions) {
        $matches = [regex]::Matches($Text, $definition.Pattern)
        if ($matches.Count -lt 1) {
            throw "Missing regression suite outcome: $($definition.Id)"
        }
        $values = @($matches | ForEach-Object {
            $passed = [int]$_.Groups['passed'].Value
            $total = if ($_.Groups['total'].Success) {
                [int]$_.Groups['total'].Value
            } else {
                $passed + [int]$_.Groups['failed'].Value +
                    [int]$_.Groups['skipped'].Value
            }
            $failed = if ($_.Groups['failed'].Success) {
                [int]$_.Groups['failed'].Value
            } else { 0 }
            "$passed/$total/$failed"
        } | Select-Object -Unique)
        if ($values.Count -ne 1) {
            throw "Contradictory regression suite outcomes: $($definition.Id)"
        }
        $parts = @($values[0].Split('/') | ForEach-Object { [int]$_ })
        if ($parts[0] -ne $parts[1] -or $parts[2] -ne 0) {
            throw "Regression suite did not pass completely: $($definition.Id)"
        }
        $outcomes += [ordered]@{
            Id = $definition.Id
            Passed = $parts[0]
            Total = $parts[1]
            Failed = $parts[2]
            Occurrences = $matches.Count
        }
    }
    return $outcomes
}

function Assert-RegressionManifest {
    param([Parameter(Mandatory=$true)]$Regression)

    $expectedIds = @(Get-ExpectedRegressionSuiteIds | Sort-Object)
    $suites = @($Regression.Suites)
    $actualIds = @($suites | ForEach-Object Id | Sort-Object)
    $passed = ($suites | ForEach-Object { [int]$_.Passed } |
        Measure-Object -Sum).Sum
    $failed = ($suites | ForEach-Object { [int]$_.Failed } |
        Measure-Object -Sum).Sum
    $stressTotal = [int]$Regression.DefaultDmaStressIterations +
        [int]$Regression.DefaultIntenStressIterations +
        [int]$Regression.ExpandedDmaStressIterations +
        [int]$Regression.ExpandedIntenStressIterations
    if ($Regression.SuiteContract -ne 'batch16-regression-v1' -or
        ($actualIds -join ',') -ne ($expectedIds -join ',') -or
        @($actualIds | Select-Object -Unique).Count -ne $expectedIds.Count -or
        @($suites | Where-Object {
            $_.Passed -ne $_.Total -or $_.Failed -ne 0 -or $_.Total -lt 1
        }).Count -ne 0 -or
        $Regression.FunctionalTestsPassed -ne $passed -or
        $Regression.FunctionalTestsFailed -ne $failed -or
        $Regression.TotalStressIterations -ne $stressTotal -or
        $Regression.CompleteDry -ne 'PASS' -or
        $Regression.Expanded -ne 'PASS') {
        throw 'Regression manifest does not match the exact passing suite contract.'
    }
}

function Assert-ManifestComplete {
    param([Parameter(Mandatory=$true)]$Manifest)

    $artifactNames = @($Manifest.Artifacts | ForEach-Object Name | Sort-Object)
    $requiredArtifacts = @('LecS65AcqDrv.cat', 'LecS65AcqDrv.inf',
        'LecS65AcqDrv.pdb', 'LecS65AcqDrv.sys')
    $configurationModes = @($Manifest.Build.Configurations |
        ForEach-Object { [bool]$_.PnpStatusDiagnostics } | Select-Object -Unique)
    $dmaModes = @($Manifest.Build.Configurations |
        ForEach-Object { [bool]$_.WdmV3MamDma } | Select-Object -Unique)
    $mttModes = @($Manifest.Build.Configurations |
        ForEach-Object { [bool]$_.WdmV3MttDma } | Select-Object -Unique)
    $experimentModes = @($Manifest.Build.Configurations |
        ForEach-Object { [bool]$_.FirstMamExperimentOnly } | Select-Object -Unique)
    $launchLimits = @($Manifest.Build.Configurations |
        ForEach-Object { [int]$_.MamLaunchLimit } | Select-Object -Unique)
    if ($Manifest.Schema -ne 2 -or
        [string]::IsNullOrWhiteSpace($Manifest.Source.WorkflowCommit) -or
        [string]::IsNullOrWhiteSpace($Manifest.Source.DriverTree) -or
        [string]::IsNullOrWhiteSpace($Manifest.Source.IncludeTree) -or
        $Manifest.Build.Configurations.Count -ne 2 -or
        $Manifest.Build.CleanRebuild -ne $true -or
        $Manifest.Build.DiagnosticMarker -ne 'PNP_STATUS:' -or
        $configurationModes.Count -ne 1 -or
        $configurationModes[0] -ne [bool]$Manifest.Build.PnpStatusDiagnostics -or
        $dmaModes.Count -ne 1 -or
        $dmaModes[0] -ne [bool]$Manifest.Build.WdmV3MamDma -or
        $mttModes.Count -ne 1 -or
        $mttModes[0] -ne [bool]$Manifest.Build.WdmV3MttDma -or
        $Manifest.Build.WdmV3MttDmaMarker -ne 'LECS65_WDM_V3_MTT_DMA_ENABLED' -or
        ([bool]$Manifest.Build.WdmV3MttDma -and
            (-not [bool]$Manifest.Build.WdmV3MamDma -or
             [bool]$Manifest.Build.FirstMamExperimentOnly -or
             [int]$Manifest.Build.MamLaunchLimit -le 0)) -or
        $experimentModes.Count -ne 1 -or
        $experimentModes[0] -ne [bool]$Manifest.Build.FirstMamExperimentOnly -or
        $launchLimits.Count -ne 1 -or
        $launchLimits[0] -ne [int]$Manifest.Build.MamLaunchLimit -or
        ([bool]$Manifest.Build.FirstMamExperimentOnly -and
            -not [bool]$Manifest.Build.WdmV3MamDma) -or
        ([int]$Manifest.Build.MamLaunchLimit -gt 0 -and
            (-not [bool]$Manifest.Build.WdmV3MamDma -or
             [bool]$Manifest.Build.FirstMamExperimentOnly)) -or
        ($artifactNames -join ',') -ne ($requiredArtifacts -join ',') -or
        @($Manifest.Artifacts | Where-Object { $_.SHA256 -notmatch '^[0-9A-F]{64}$' }).Count -ne 0 -or
        $Manifest.InstallAuthorized -ne $false -or
        $Manifest.Safety.DriverStoreChanged -ne $false -or
        $Manifest.Safety.PnpChanged -ne $false -or
        $Manifest.Safety.DeviceOpened -ne $false) {
        throw 'Package manifest is incomplete or violates the offline safety contract.'
    }
    Assert-RegressionManifest -Regression $Manifest.Regression
}

function Get-ReviewedSourceIdentity {
    param(
        [Parameter(Mandatory=$true)][string]$Repository,
        [Parameter(Mandatory=$true)][string]$ExpectedCommit
    )

    $head = Invoke-GitCapture -Arguments @('-C', $Repository, 'rev-parse', 'HEAD')
    $status = Invoke-GitCapture -Arguments @(
        '-C', $Repository, 'status', '--porcelain', '--untracked-files=normal')
    if (-not [string]::IsNullOrEmpty($status)) {
        throw "The package worktree is not clean:`n$status"
    }
    $null = Invoke-GitCapture -Arguments @(
        '-C', $Repository, 'merge-base', '--is-ancestor', $ExpectedCommit, 'HEAD')
    $expectedDriverTree = Invoke-GitCapture -Arguments @(
        '-C', $Repository, 'rev-parse', "$ExpectedCommit`:driver")
    $expectedIncludeTree = Invoke-GitCapture -Arguments @(
        '-C', $Repository, 'rev-parse', "$ExpectedCommit`:include")
    $currentDriverTree = Invoke-GitCapture -Arguments @(
        '-C', $Repository, 'rev-parse', 'HEAD:driver')
    $currentIncludeTree = Invoke-GitCapture -Arguments @(
        '-C', $Repository, 'rev-parse', 'HEAD:include')
    if ($expectedDriverTree -ne $currentDriverTree -or
        $expectedIncludeTree -ne $currentIncludeTree) {
        throw 'Current driver/include trees differ from the reviewed development revision.'
    }
    return [pscustomobject]@{
        Head = $head
        DriverTree = $currentDriverTree
        IncludeTree = $currentIncludeTree
    }
}

function Assert-BuildPairPaths {
    param(
        [Parameter(Mandatory=$true)][string]$SysPath,
        [Parameter(Mandatory=$true)][string]$PdbPath,
        [Parameter(Mandatory=$true)][string]$Label
    )

    if (-not (Test-Path -LiteralPath $SysPath -PathType Leaf) -or
        -not (Test-Path -LiteralPath $PdbPath -PathType Leaf)) {
        throw "Missing $Label SYS/PDB build output."
    }
}

function Assert-SysPdbIdentity {
    param(
        [Parameter(Mandatory=$true)][string]$SysPath,
        [Parameter(Mandatory=$true)][string]$PdbPath,
        [Parameter(Mandatory=$true)][string]$SymChkPath,
        [Parameter(Mandatory=$true)][string]$LogPath,
        [Parameter(Mandatory=$true)][string]$Label
    )

    $null = Invoke-ExternalCaptured -Name "$Label SYS/PDB identity" `
        -FilePath $SymChkPath `
        -Arguments @('/v', $SysPath, '/s', (Split-Path -Parent $PdbPath)) `
        -LogPath $LogPath -TimeoutSeconds 120
}

function Get-FileRecord {
    param(
        [Parameter(Mandatory=$true)][string]$Path,
        [Parameter(Mandatory=$true)][string]$Root
    )

    $item = Get-Item -LiteralPath $Path
    return [ordered]@{
        Name = $item.Name
        RelativePath = Get-ContainedRelativeFilePath -Root $Root -Path $item.FullName
        Bytes = $item.Length
        SHA256 = (Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash
        LastWriteUtc = $item.LastWriteTimeUtc.ToString('o')
    }
}

function Get-ToolRecord {
    param(
        [Parameter(Mandatory=$true)][string]$Name,
        [Parameter(Mandatory=$true)][string]$Path
    )

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Required pinned tool is missing: $Path"
    }
    $item = Get-Item -LiteralPath $Path
    return [ordered]@{
        Name = $Name
        Path = $Path
        FileVersion = $item.VersionInfo.FileVersion
        ProductVersion = $item.VersionInfo.ProductVersion
        SHA256 = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
    }
}

function Get-PeEvidence {
    param(
        [Parameter(Mandatory=$true)][string]$Path,
        [Parameter(Mandatory=$true)][string]$Label
    )

    $log = Join-Path $evidenceDir ("pe-{0}.txt" -f $Label.ToLowerInvariant())
    $lines = Invoke-ExternalCaptured -Name "$Label PE inspection" `
        -FilePath $toolPaths.DUMPBIN `
        -Arguments @('/headers', '/imports', '/exports', $Path) `
        -LogPath $log
    $text = $lines -join "`n"

    if ($text -notmatch '(?im)^\s*8664 machine \(x64\)\s*$') {
        throw "$Label is not AMD64 machine 0x8664."
    }
    if ($text -notmatch '(?im)^\s*1 subsystem \(Native\)\s*$') {
        throw "$Label is not a Native subsystem image."
    }
    if ($text -notmatch '(?im)entry point .*DriverEntry') {
        throw "$Label does not resolve its entry point to DriverEntry."
    }

    $imports = @([regex]::Matches($text, '(?im)^\s+([A-Za-z0-9_.-]+\.(?:dll|exe))\s*$') |
        ForEach-Object { $_.Groups[1].Value.ToLowerInvariant() } |
        Sort-Object -Unique)
    $expectedImports = @('hal.dll', 'ntoskrnl.exe')
    if (($imports -join ',') -ne ($expectedImports -join ',')) {
        throw "$Label imports '$($imports -join ',')', expected only '$($expectedImports -join ',')'."
    }

    $rsds = [regex]::Match($text,
        '(?im)Format: RSDS, \{(?<Guid>[0-9A-F-]{36})\}, (?<Age>[0-9]+), (?<Path>.+\.pdb)\s*$')
    if (-not $rsds.Success) {
        throw "$Label does not contain parseable RSDS/PDB metadata."
    }

    return [ordered]@{
        Machine = '0x8664'
        Subsystem = 'Native'
        EntryPoint = 'DriverEntry'
        Imports = $imports
        RsdsGuid = $rsds.Groups['Guid'].Value.ToUpperInvariant()
        RsdsAge = [int]$rsds.Groups['Age'].Value
        EmbeddedPdbPath = $rsds.Groups['Path'].Value.Trim()
        DumpbinLog = Get-ContainedRelativeFilePath -Root $output -Path $log
    }
}

if ($Sign -and [string]::IsNullOrWhiteSpace($CertificateThumbprint)) {
    throw '-CertificateThumbprint is required with -Sign.'
}
if (-not $Sign -and -not [string]::IsNullOrWhiteSpace($CertificateThumbprint)) {
    throw '-CertificateThumbprint is accepted only with -Sign.'
}

Assert-DriverVer -Value $DriverVer

if ($WdmV3MttDma -and (-not $WdmV3MamDma -or $FirstMamExperimentOnly -or $MamLaunchLimit -le 0)) {
    throw 'WdmV3MttDma requires WdmV3MamDma and a positive shared MamLaunchLimit, without FirstMamExperimentOnly.'
}

if ($FirstMamExperimentOnly -and -not $WdmV3MamDma) {
    throw 'FirstMamExperimentOnly requires WdmV3MamDma.'
}
if ($MamLaunchLimit -gt 0 -and -not $WdmV3MamDma) {
    throw 'MamLaunchLimit requires WdmV3MamDma.'
}
if ($MamLaunchLimit -gt 0 -and $FirstMamExperimentOnly) {
    throw 'MamLaunchLimit and FirstMamExperimentOnly are mutually exclusive.'
}

if (Test-Path -LiteralPath $output) {
    throw "OutputRoot already exists; refusing to overwrite it: $output"
}

$sourceIdentity = Get-ReviewedSourceIdentity -Repository $repo `
    -ExpectedCommit $ExpectedDriverTreeCommit
$head = $sourceIdentity.Head
$currentDriverTree = $sourceIdentity.DriverTree
$currentIncludeTree = $sourceIdentity.IncludeTree

$tools = @()
foreach ($entry in $toolPaths.GetEnumerator()) {
    $tools += Get-ToolRecord -Name $entry.Key -Path $entry.Value
}
if (($tools | Where-Object Name -eq 'CL').ProductVersion -notlike '14.41.34123*') {
    throw 'Pinned CL is not the approved MSVC 14.41 toolset.'
}
if (($tools | Where-Object Name -eq 'InfVerif').ProductVersion -notlike '10.0.28000.2526*' -or
    ($tools | Where-Object Name -eq 'SignTool').ProductVersion -notlike '10.0.28000.2526*') {
    throw 'Pinned SDK/WDK tools are not the approved 10.0.28000.0 payload.'
}

New-ExclusiveOutputRoot -Path $output
New-Item -ItemType Directory -Path $packageDir | Out-Null
New-Item -ItemType Directory -Path $evidenceDir | Out-Null
Start-Transcript -LiteralPath $transcriptPath | Out-Null

try {
    Write-Host "Source HEAD: $head"
    Write-Host "Reviewed driver-tree commit: $ExpectedDriverTreeCommit"
    Write-Host "Driver tree: $currentDriverTree"
    Write-Host "Include tree: $currentIncludeTree"
    Write-Host "Package identity: DriverVer=$DriverVer"
    Write-Host "Runtime configuration: $RuntimeConfiguration"
    Write-Host ("PnP status diagnostics: {0}" -f [bool]$PnpStatusDiagnostics)
    Write-Host ("WDM-v3 MAM DMA gate: {0}" -f [bool]$WdmV3MamDma)
    Write-Host ("WDM-v3 MTT DMA gate: {0}" -f [bool]$WdmV3MttDma)
    Write-Host ("First MAM experiment only: {0}" -f [bool]$FirstMamExperimentOnly)
    Write-Host ("MAM launch limit: {0}" -f $MamLaunchLimit)
    Write-Host ("Signing requested: {0}" -f [bool]$Sign)

    $buildDriver = Join-Path $PSScriptRoot 'build-driver.ps1'
    $dryRunner = Join-Path $PSScriptRoot 'test-driver.ps1'
    $expandedRunner = Join-Path $repo 'tests\dry\test-dma-completion.ps1'
    $dryLog = Join-Path $evidenceDir 'regression-dry.log'
    $expandedLog = Join-Path $evidenceDir 'regression-expanded.log'

    $null = Invoke-ScriptCaptured -Name 'Debug x64 driver and tools build' `
        -FilePath $buildDriver `
        -Arguments @{ Configuration = 'Debug'; BuildLecdiag = $true; BuildLecwatch = $true; PnpStatusDiagnostics = [bool]$PnpStatusDiagnostics; WdmV3MamDma = [bool]$WdmV3MamDma; WdmV3MttDma = [bool]$WdmV3MttDma; FirstMamExperimentOnly = [bool]$FirstMamExperimentOnly; MamLaunchLimit = $MamLaunchLimit; Rebuild = $true } `
        -LogPath (Join-Path $evidenceDir 'build-debug.log')
    $null = Invoke-ScriptCaptured -Name 'Release x64 driver build' `
        -FilePath $buildDriver `
        -Arguments @{ Configuration = 'Release'; PnpStatusDiagnostics = [bool]$PnpStatusDiagnostics; WdmV3MamDma = [bool]$WdmV3MamDma; WdmV3MttDma = [bool]$WdmV3MttDma; FirstMamExperimentOnly = [bool]$FirstMamExperimentOnly; MamLaunchLimit = $MamLaunchLimit; Rebuild = $true } `
        -LogPath (Join-Path $evidenceDir 'build-release.log')
    $null = Invoke-ScriptCaptured -Name 'Complete Dry regression' `
        -FilePath $dryRunner `
        -Arguments @{ Mode = 'Dry'; SkipBuild = $true } `
        -LogPath $dryLog
    $null = Invoke-ScriptCaptured -Name 'Expanded DMA and INTEN stress' `
        -FilePath $expandedRunner `
        -Arguments @{ StressIterations = 10000 } `
        -LogPath $expandedLog

    $expectedRegressionEvidence = [ordered]@{
        $transcriptPath = @('REGRESSION SUITE PASS: Dry')
        $dryLog = @(
            'DMA STRESS TOTAL: 5000/5000 passed; 0 failed.'
            'INTEN RMW stress: 1000/1000 iterations completed'
        )
        $expandedLog = @(
            'DMA STRESS TOTAL: 50000/50000 passed; 0 failed.'
            'INTEN RMW stress: 10000/10000 iterations completed'
        )
    }
    foreach ($log in $expectedRegressionEvidence.Keys) {
        $logText = Get-Content -LiteralPath $log -Raw
        foreach ($expectedLine in $expectedRegressionEvidence[$log]) {
            if (-not $logText.Contains($expectedLine)) {
                throw "Missing expected regression evidence in $log`: $expectedLine"
            }
        }
    }
    $suiteOutcomes = @(Get-RegressionSuiteOutcomes -Text (
        Get-Content -LiteralPath $transcriptPath -Raw))
    $functionalTestsPassed = ($suiteOutcomes |
        ForEach-Object { [int]$_.Passed } | Measure-Object -Sum).Sum
    $functionalTestsFailed = ($suiteOutcomes |
        ForEach-Object { [int]$_.Failed } | Measure-Object -Sum).Sum

    $builtUtilities = @(
        foreach ($utility in @(
            @{ Name = 'lecdiag'; Path = (Join-Path $repo 'tools\lecdiag\build\lecdiag.exe') }
            @{ Name = 'lecwatch'; Path = (Join-Path $repo 'tools\lecwatch\build\lecwatch.exe') }
        )) {
            if (-not (Test-Path -LiteralPath $utility.Path -PathType Leaf)) {
                throw "Missing utility build output: $($utility.Path)"
            }
            [ordered]@{
                Name = $utility.Name
                Path = Get-ContainedRelativeFilePath -Root $repo -Path $utility.Path
                Bytes = (Get-Item -LiteralPath $utility.Path).Length
                SHA256 = (Get-FileHash -LiteralPath $utility.Path -Algorithm SHA256).Hash
                Machine = '0x8664'
            }
        }
    )

    $buildArtifacts = @()
    $peEvidence = [ordered]@{}
    foreach ($configuration in @('Debug', 'Release')) {
        $sys = Join-Path $repo "x64\$configuration\LecS65AcqDrv.sys"
        $pdb = Join-Path $repo "x64\$configuration\LecS65AcqDrv.pdb"
        Assert-BuildPairPaths -SysPath $sys -PdbPath $pdb -Label $configuration
        Assert-PnpDiagnosticMarkerState -Path $sys `
            -ExpectedEnabled ([bool]$PnpStatusDiagnostics)
        Assert-WdmV3MamDmaMarkerState -Path $sys `
            -ExpectedEnabled ([bool]$WdmV3MamDma)
        Assert-WdmV3MttDmaMarkerState -Path $sys `
            -ExpectedEnabled ([bool]$WdmV3MttDma)
        Assert-FirstMamExperimentMarkerState -Path $sys `
            -ExpectedEnabled ([bool]$FirstMamExperimentOnly)
        Assert-MamLaunchLimitMarkerState -Path $sys -ExpectedLimit $MamLaunchLimit
        $pe = Get-PeEvidence -Path $sys -Label $configuration
        if ([System.IO.Path]::GetFileName($pe.EmbeddedPdbPath) -ne
            [System.IO.Path]::GetFileName($pdb)) {
            throw "$configuration SYS does not reference the matching PDB name."
        }
        $pdbLog = Join-Path $evidenceDir ("pdb-{0}-sources.txt" -f $configuration.ToLowerInvariant())
        $pdbOutput = Invoke-ExternalCaptured -Name "$configuration PDB readability" `
            -FilePath $toolPaths.SourceTool -Arguments @('-r', $pdb) -LogPath $pdbLog `
            -AllowPositiveExitCode
        if (($pdbOutput -join "`n") -notmatch '[1-9][0-9]* source files are indexed') {
            throw "$configuration PDB did not report indexed source files."
        }
        $symbolMatchLog = Join-Path $evidenceDir (
            "pdb-{0}-identity.txt" -f $configuration.ToLowerInvariant())
        Assert-SysPdbIdentity -SysPath $sys -PdbPath $pdb `
            -SymChkPath $toolPaths.SymChk -LogPath $symbolMatchLog `
            -Label $configuration
        $buildArtifacts += [ordered]@{
            Configuration = $configuration
            PnpStatusDiagnostics = [bool]$PnpStatusDiagnostics
            WdmV3MamDma = [bool]$WdmV3MamDma
            WdmV3MttDma = [bool]$WdmV3MttDma
            FirstMamExperimentOnly = [bool]$FirstMamExperimentOnly
            MamLaunchLimit = $MamLaunchLimit
            SYS = [ordered]@{
                Bytes = (Get-Item -LiteralPath $sys).Length
                SHA256 = (Get-FileHash -LiteralPath $sys -Algorithm SHA256).Hash
                Signature = (Get-AuthenticodeSignature -LiteralPath $sys).Status.ToString()
            }
            PDB = [ordered]@{
                Bytes = (Get-Item -LiteralPath $pdb).Length
                SHA256 = (Get-FileHash -LiteralPath $pdb -Algorithm SHA256).Hash
                ReadabilityLog = Get-ContainedRelativeFilePath -Root $output -Path $pdbLog
                IdentityLog = Get-ContainedRelativeFilePath -Root $output -Path $symbolMatchLog
            }
        }
        $peEvidence[$configuration] = $pe
    }

    $sourceInf = Join-Path $repo 'driver\LecS65AcqDrv.inf'
    $selectedSys = Join-Path $repo "x64\$RuntimeConfiguration\LecS65AcqDrv.sys"
    $selectedPdb = Join-Path $repo "x64\$RuntimeConfiguration\LecS65AcqDrv.pdb"
    $packageInf = Join-Path $packageDir 'LecS65AcqDrv.inf'
    $packageSys = Join-Path $packageDir 'LecS65AcqDrv.sys'
    $packageCat = Join-Path $packageDir 'LecS65AcqDrv.cat'
    $evidencePdb = Join-Path $evidenceDir 'LecS65AcqDrv.pdb'

    Copy-Item -LiteralPath $selectedSys -Destination $packageSys
    Copy-Item -LiteralPath $selectedPdb -Destination $evidencePdb
    Assert-PnpDiagnosticMarkerState -Path $packageSys `
        -ExpectedEnabled ([bool]$PnpStatusDiagnostics)
    Assert-WdmV3MamDmaMarkerState -Path $packageSys `
        -ExpectedEnabled ([bool]$WdmV3MamDma)
    Assert-WdmV3MttDmaMarkerState -Path $packageSys `
        -ExpectedEnabled ([bool]$WdmV3MttDma)
    Assert-FirstMamExperimentMarkerState -Path $packageSys `
        -ExpectedEnabled ([bool]$FirstMamExperimentOnly)
    Assert-MamLaunchLimitMarkerState -Path $packageSys -ExpectedLimit $MamLaunchLimit
    $infText = Get-Content -LiteralPath $sourceInf -Raw
    if ([regex]::Matches($infText, '(?m)^DriverVer=.*$').Count -ne 1) {
        throw 'Source INF must contain exactly one DriverVer line.'
    }
    $infText = [regex]::Replace(
        $infText,
        '(?m)^DriverVer=.*$',
        "DriverVer=$DriverVer")
    Set-Content -LiteralPath $packageInf -Value $infText -Encoding Ascii

    if ([regex]::Matches($infText, '(?m)^CatalogFile=LecS65AcqDrv\.cat\r?$').Count -ne 1 -or
        [regex]::Matches($infText, 'PCI\\VEN_1570&DEV_0005&SUBSYS_00000000&REV_00').Count -ne 1 -or
        [regex]::Matches($infText, '(?m)^StartType=3\r?$').Count -ne 1 -or
        [regex]::Matches($infText, '(?m)^ServiceBinary=%12%\\LecS65AcqDrv\.sys\r?$').Count -ne 1) {
        throw 'Staged INF identity/service contract changed unexpectedly.'
    }

    $null = Invoke-ExternalCaptured -Name 'Staged INF validation' `
        -FilePath $toolPaths.InfVerif -Arguments @('/v', $packageInf) `
        -LogPath (Join-Path $evidenceDir 'infverif-before-catalog.log')

    $preSigningSysHash = (Get-FileHash -LiteralPath $packageSys -Algorithm SHA256).Hash
    $certificateRecord = $null
    $normalizedThumbprint = $null
    if ($Sign) {
        $normalizedThumbprint = $CertificateThumbprint.ToUpperInvariant()
        $certificate = @(Get-ChildItem -LiteralPath 'Cert:\LocalMachine\My' |
            Where-Object Thumbprint -eq $normalizedThumbprint)
        if ($certificate.Count -ne 1) {
            throw "Expected exactly one LocalMachine/My certificate for $normalizedThumbprint."
        }
        $certificate = $certificate[0]
        $eku = @(Get-CodeSigningEkuOids -Certificate $certificate)
        $chain = [System.Security.Cryptography.X509Certificates.X509Chain]::new()
        try {
            $chain.ChainPolicy.RevocationMode =
                [System.Security.Cryptography.X509Certificates.X509RevocationMode]::NoCheck
            $chainBuild = $chain.Build($certificate)
            $chainStatus = @($chain.ChainStatus | ForEach-Object {
                $_.Status.ToString()
            })
        }
        finally {
            if ($null -ne $chain) { $chain.Dispose() }
        }
        $certificateMetadata = [pscustomobject]@{
            Thumbprint = $certificate.Thumbprint
            EkuOids = $eku
            HasPrivateKey = $certificate.HasPrivateKey
            ChainBuild = $chainBuild
            NotBefore = $certificate.NotBefore
            NotAfter = $certificate.NotAfter
        }
        Assert-CertificateMetadata -Metadata $certificateMetadata `
            -ExpectedThumbprint $normalizedThumbprint
        $certificateRecord = [ordered]@{
            Subject = $certificate.Subject
            Issuer = $certificate.Issuer
            Thumbprint = $certificate.Thumbprint
            NotBeforeUtc = $certificate.NotBefore.ToUniversalTime().ToString('o')
            NotAfterUtc = $certificate.NotAfter.ToUniversalTime().ToString('o')
            EKU = $eku
            HasPrivateKey = $certificate.HasPrivateKey
            ChainBuild = $chainBuild
            ChainStatus = $chainStatus
        }
        $null = Invoke-ExternalCaptured -Name 'SYS signing' `
            -FilePath $toolPaths.SignTool `
            -Arguments @('sign', '/fd', 'SHA256', '/sm', '/s', 'My', '/sha1',
                $normalizedThumbprint, $packageSys) `
            -LogPath (Join-Path $evidenceDir 'signtool-sign-sys.log')
    }

    $postSigningSysHash = (Get-FileHash -LiteralPath $packageSys -Algorithm SHA256).Hash
    $null = Invoke-ExternalCaptured -Name 'Catalog generation' `
        -FilePath $toolPaths.Inf2Cat `
        -Arguments @("/driver:$packageDir", '/os:10_X64', '/verbose') `
        -LogPath (Join-Path $evidenceDir 'inf2cat.log')
    if (-not (Test-Path -LiteralPath $packageCat -PathType Leaf)) {
        throw 'Inf2Cat completed without creating LecS65AcqDrv.cat.'
    }

    if ($Sign) {
        $null = Invoke-ExternalCaptured -Name 'CAT signing' `
            -FilePath $toolPaths.SignTool `
            -Arguments @('sign', '/fd', 'SHA256', '/sm', '/s', 'My', '/sha1',
                $normalizedThumbprint, $packageCat) `
            -LogPath (Join-Path $evidenceDir 'signtool-sign-cat.log')
    }

    $null = Invoke-ExternalCaptured -Name 'Final INF validation' `
        -FilePath $toolPaths.InfVerif -Arguments @('/v', $packageInf) `
        -LogPath (Join-Path $evidenceDir 'infverif-final.log')

    $sysSignature = Get-AuthenticodeSignature -LiteralPath $packageSys
    $catSignature = Get-AuthenticodeSignature -LiteralPath $packageCat
    Assert-PnpDiagnosticMarkerState -Path $packageSys `
        -ExpectedEnabled ([bool]$PnpStatusDiagnostics)
    Assert-WdmV3MamDmaMarkerState -Path $packageSys `
        -ExpectedEnabled ([bool]$WdmV3MamDma)
    Assert-WdmV3MttDmaMarkerState -Path $packageSys `
        -ExpectedEnabled ([bool]$WdmV3MttDma)
    Assert-FirstMamExperimentMarkerState -Path $packageSys `
        -ExpectedEnabled ([bool]$FirstMamExperimentOnly)
    Assert-MamLaunchLimitMarkerState -Path $packageSys -ExpectedLimit $MamLaunchLimit
    Assert-PackageSignatureState -SigningRequested ([bool]$Sign) `
        -SysSignature $sysSignature -CatSignature $catSignature `
        -ExpectedThumbprint $normalizedThumbprint
    if ($Sign) {
        $null = Invoke-ExternalCaptured -Name 'SYS Authenticode verification' `
            -FilePath $toolPaths.SignTool -Arguments @('verify', '/v', '/pa', $packageSys) `
            -LogPath (Join-Path $evidenceDir 'signtool-verify-sys.log')
        $null = Invoke-ExternalCaptured -Name 'CAT Authenticode verification' `
            -FilePath $toolPaths.SignTool -Arguments @('verify', '/v', '/pa', $packageCat) `
            -LogPath (Join-Path $evidenceDir 'signtool-verify-cat.log')
        $null = Invoke-ExternalCaptured -Name 'Catalog membership verification' `
            -FilePath $toolPaths.SignTool `
            -Arguments @('verify', '/v', '/pa', '/c', $packageCat, $packageSys) `
            -LogPath (Join-Path $evidenceDir 'signtool-verify-membership.log')
    }

    $packageFiles = @(Get-ChildItem -LiteralPath $packageDir -File |
        Sort-Object Name | ForEach-Object Name)
    if (($packageFiles -join ',') -ne
        'LecS65AcqDrv.cat,LecS65AcqDrv.inf,LecS65AcqDrv.sys') {
        throw "Unexpected package contents: $($packageFiles -join ',')"
    }

    $manifest = [ordered]@{
        Schema = 2
        CreatedUtc = (Get-Date).ToUniversalTime().ToString('o')
        PackageState = if ($Sign) { 'SignedCandidate' } else { 'UnsignedValidationOnly' }
        InstallAuthorized = $false
        Source = [ordered]@{
            WorkflowCommit = $head
            ReviewedDriverTreeCommit = $ExpectedDriverTreeCommit.ToLowerInvariant()
            DriverTree = $currentDriverTree
            IncludeTree = $currentIncludeTree
        }
        Build = [ordered]@{
            SDK_WDK = '10.0.28000.0'
            MSVC = '14.41.34120'
            RuntimeConfiguration = $RuntimeConfiguration
            CleanRebuild = $true
            PnpStatusDiagnostics = [bool]$PnpStatusDiagnostics
            DiagnosticMarker = 'PNP_STATUS:'
            WdmV3MamDma = [bool]$WdmV3MamDma
            WdmV3MttDma = [bool]$WdmV3MttDma
            WdmV3MamDmaMarker = 'LECS65_WDM_V3_MAM_DMA_ENABLED'
            WdmV3MttDmaMarker = 'LECS65_WDM_V3_MTT_DMA_ENABLED'
            FirstMamExperimentOnly = [bool]$FirstMamExperimentOnly
            FirstMamExperimentMarker = 'LECS65_FIRST_MAM_EXPERIMENT_ONLY'
            MamLaunchLimit = $MamLaunchLimit
            MamLaunchLimitMarker = if ($MamLaunchLimit -gt 0) {
                "LECS65_MAM_LAUNCH_LIMIT=$MamLaunchLimit"
            } else { $null }
            Configurations = $buildArtifacts
        }
        Regression = [ordered]@{
            CompleteDry = 'PASS'
            Expanded = 'PASS'
            SuiteContract = 'batch16-regression-v1'
            Suites = $suiteOutcomes
            FunctionalTestsPassed = $functionalTestsPassed
            FunctionalTestsFailed = $functionalTestsFailed
            DefaultDmaStressIterations = 5000
            DefaultIntenStressIterations = 1000
            ExpandedDmaStressIterations = 50000
            ExpandedIntenStressIterations = 10000
            TotalStressIterations = 66000
            DryLog = 'evidence/regression-dry.log'
            ExpandedLog = 'evidence/regression-expanded.log'
        }
        PackageIdentity = [ordered]@{
            DriverVer = $DriverVer
            HardwareId = 'PCI\VEN_1570&DEV_0005&SUBSYS_00000000&REV_00'
            Catalog = 'LecS65AcqDrv.cat'
            Signed = [bool]$Sign
            Certificate = $certificateRecord
            PreSigningSysSHA256 = $preSigningSysHash
            PostSigningSysSHA256 = $postSigningSysHash
            SysSignatureStatus = $sysSignature.Status.ToString()
            CatSignatureStatus = $catSignature.Status.ToString()
        }
        PE = $peEvidence
        BuiltUtilities = $builtUtilities
        Tools = $tools
        Artifacts = @(
            Get-FileRecord -Path $packageInf -Root $output
            Get-FileRecord -Path $packageCat -Root $output
            Get-FileRecord -Path $packageSys -Root $output
            Get-FileRecord -Path $evidencePdb -Root $output
        )
        Safety = [ordered]@{
            DriverStoreChanged = $false
            PnpChanged = $false
            DeviceOpened = $false
            SigningPolicyChanged = $false
        }
    }
    Assert-ManifestComplete -Manifest $manifest
    $manifest | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $manifestPath -Encoding utf8
    $manifestHash = (Get-FileHash -LiteralPath $manifestPath -Algorithm SHA256).Hash
    Set-Content -LiteralPath $manifestHashPath `
        -Value ("{0} *manifest.json" -f $manifestHash) -Encoding Ascii

    Write-Host ""
    Write-Host 'PACKAGE WORKFLOW PASS' -ForegroundColor Green
    Write-Host "  Output: $output"
    Write-Host "  State : $($manifest.PackageState)"
    Write-Host "  Manifest SHA256: $manifestHash"
}
finally {
    try { Stop-Transcript | Out-Null } catch { }
}
