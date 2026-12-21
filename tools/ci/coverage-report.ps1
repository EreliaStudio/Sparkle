<#
.SYNOPSIS
Generates an LLVM coverage HTML report from the artifacts emitted by the Test stage.

.DESCRIPTION
Merges the LLVM profiles published by the selected Release test jobs and
writes an HTML report using the matching instrumented test bundle executables
downloaded from the Build stage. It never builds or runs tests itself.

.PARAMETER BundleRoot
Directory containing the downloaded test bundle artifacts.

.PARAMETER ProfilesRoot
Directory containing the downloaded LLVM profile artifacts.

.PARAMETER OutputRoot
Directory where timestamped reports are written.

.PARAMETER NoOpen
Does not open the generated index.html in the default browser.
#>

[CmdletBinding()]
param(
    [string]$BundleRoot = 'build/coverage/bundles',
    [string]$ProfilesRoot = 'build/coverage/profiles',
    [string]$OutputRoot = 'build/coverage/reports',
    [switch]$NoOpen
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repo = (Resolve-Path "$PSScriptRoot/../..").Path
function Resolve-RepoPath([string]$Path) {
    if ([System.IO.Path]::IsPathRooted($Path)) {
        return [System.IO.Path]::GetFullPath($Path)
    }
    return [System.IO.Path]::GetFullPath((Join-Path $repo $Path))
}

$bundles = Resolve-RepoPath $BundleRoot
$profiles = Resolve-RepoPath $ProfilesRoot
$output = Resolve-RepoPath $OutputRoot

if (-not (Test-Path -LiteralPath $bundles -PathType Container)) {
    throw "The downloaded test bundles directory was not found: $bundles"
}
if (-not (Test-Path -LiteralPath $profiles -PathType Container)) {
    throw "The downloaded coverage profiles directory was not found: $profiles"
}

foreach ($command in @('llvm-profdata', 'llvm-cov')) {
    if ($null -eq (Get-Command $command -ErrorAction SilentlyContinue)) {
        throw "Required command '$command' was not found in PATH."
    }
}

$profilePaths = @(
    Get-ChildItem -LiteralPath $profiles -Recurse -File |
        Where-Object { $_.Extension -in @('.profraw', '.profdata') }
)
if ($profilePaths.Count -eq 0) {
    throw "No LLVM coverage profiles were found under $profiles."
}

$executableNames = @(
    'SparkleBaseTestSuite.exe',
    'SparkleTypeTestSuite.exe',
    'SparkleContractTestSuite.exe',
    'SparkleContainerTestSuite.exe',
    'SparkleMathTestSuite.exe',
    'SparkleDesignPatternTestSuite.exe',
    'SparkleRuntimeTestSuite.exe',
    'SparkleGeometryTestSuite.exe',
    'SparklePrimitive3DTestSuite.exe',
    'SparkleAssetTestSuite.exe',
    'SparkleSystemTestSuite.exe',
    'SparkleThreadingTestSuite.exe',
    'SparkleNetworkTestSuite.exe',
    'SparkleSimulationCoreTestSuite.exe',
    'SparkleSimulation2DTestSuite.exe',
    'SparkleSimulation3DTestSuite.exe',
    'SparkleModel3DTestSuite.exe',
    'SparkleLightTestSuite.exe',
    'SparkleCollisionTestSuite.exe',
    'SparklePhysicsTestSuite.exe',
    'SparkleVoxelTestSuite.exe',
    'SparkleWorldTestSuite.exe',
    'SparkleSimulationRuntimeTestSuite.exe',
    'SparkleBVHMemoryBenchmark.exe',
    'SparkleApplicationTestSuite.exe',
    'SparkleTestLibraryTestSuite.exe',
    'SparkleGpuTestSuite.exe',
    'SparkleWidgetTestSuite.exe',
    'SparkleEngineLightingTestSuite.exe',
    'SparkleEngineShadowMapTestSuite.exe',
    'SparkleRenderingTestSuite.exe',
    'SparkleModel3DRenderingTestSuite.exe',
    'SparkleVoxelRenderingTestSuite.exe',
    'SparkleEngineRuntimeTestSuite.exe',
    'SparkleEngineWidgetTestSuite.exe',
    'SparkleClipboardTestSuite.exe'
)
$executables = @(
    Get-ChildItem -LiteralPath $bundles -Recurse -File -Filter '*.exe' |
        Where-Object { $executableNames -contains $_.Name } |
        Sort-Object FullName
)
if ($executables.Count -eq 0) {
    throw "No instrumented test executables were found under $bundles."
}

$preferredPrimary = @(
    'SparkleEngineRuntimeTestSuite.exe',
    'SparkleRenderingTestSuite.exe',
    'SparkleSimulationRuntimeTestSuite.exe',
    'SparkleSimulationCoreTestSuite.exe',
    'SparkleApplicationTestSuite.exe',
    'SparkleGpuTestSuite.exe',
    'SparkleWidgetTestSuite.exe',
    'SparkleClipboardTestSuite.exe',
    'SparkleBVHMemoryBenchmark.exe'
)
$primary = $null
foreach ($name in $preferredPrimary) {
    $primary = $executables | Where-Object { $_.Name -eq $name } | Select-Object -First 1
    if ($null -ne $primary) {
        break
    }
}
if ($null -eq $primary) {
    $primary = $executables[0]
}

$objectArgs = @(
    $executables |
        Where-Object { $_.FullName -ne $primary.FullName } |
        ForEach-Object { "-object=$($_.FullName)" }
)

$runIdentifier = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$runDirectory = Join-Path $output $runIdentifier
$htmlDirectory = Join-Path $runDirectory 'html'
$profileDataPath = Join-Path $runDirectory 'sparkle.profdata'
$summaryPath = Join-Path $runDirectory 'summary.txt'
$indexPath = Join-Path $htmlDirectory 'index.html'

$tempRoot = if ([string]::IsNullOrWhiteSpace($env:RUNNER_TEMP)) {
    [System.IO.Path]::GetTempPath()
}
else {
    $env:RUNNER_TEMP
}
$profileStage = Join-Path $tempRoot "sparkle-coverage-$runIdentifier"

New-Item -ItemType Directory -Force -Path $profileStage | Out-Null
New-Item -ItemType Directory -Force -Path $htmlDirectory | Out-Null

try {
    $profileIndex = 0
    foreach ($profilePath in $profilePaths) {
        $stagedProfile = Join-Path $profileStage ("profile-{0:D6}{1}" -f $profileIndex, $profilePath.Extension)
        Copy-Item -LiteralPath $profilePath.FullName -Destination $stagedProfile
        $profileIndex++
    }

    Write-Host "Merging $($profilePaths.Count) coverage profile(s)..."
    & llvm-profdata merge -sparse $profileStage "-o=$profileDataPath"
    if ($LASTEXITCODE -ne 0) {
        throw "Coverage profile merge failed with exit code $LASTEXITCODE."
    }

    $ignorePattern = "(tests|build|vcpkg_installed)[\\/]"

    Write-Host "Coverage summary:"
    $summary = & llvm-cov report $primary.FullName @objectArgs "-instr-profile=$profileDataPath" "-ignore-filename-regex=$ignorePattern"
    $summaryExitCode = $LASTEXITCODE
    $summary | Tee-Object -FilePath $summaryPath | Out-Host
    if ($summaryExitCode -ne 0) {
        throw "Coverage summary generation failed with exit code $summaryExitCode."
    }

    Write-Host "Generating HTML report..."
    & llvm-cov show $primary.FullName `
        @objectArgs `
        "-instr-profile=$profileDataPath" `
        -format=html `
        "-output-dir=$htmlDirectory" `
        -show-line-counts-or-regions `
        -show-branches=count `
        "-ignore-filename-regex=$ignorePattern"
    if ($LASTEXITCODE -ne 0) {
        throw "HTML coverage generation failed with exit code $LASTEXITCODE."
    }

    if (-not (Test-Path -LiteralPath $indexPath -PathType Leaf)) {
        throw "llvm-cov completed without producing the expected report: $indexPath"
    }
}
finally {
    Remove-Item -LiteralPath $profileStage -Recurse -Force -ErrorAction SilentlyContinue
}

Write-Host "Coverage report: $indexPath"

if (-not $NoOpen) {
    Start-Process -FilePath $indexPath
}
