[CmdletBinding()]
param(
    [string]$OutputDirectory = 'build/vcpkg-packages',
    [ValidateSet('All', 'simulation', 'graphics')][string]$Variant = 'All',
    [string]$SourceRef = ''
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Invoke-Checked([string]$Program, [string[]]$Arguments, [string]$WorkingDirectory) {
    Push-Location -LiteralPath $WorkingDirectory
    try {
        & $Program @Arguments
        if ($LASTEXITCODE -ne 0) { throw "$Program failed ($LASTEXITCODE): $Arguments" }
    }
    finally {
        Pop-Location
    }
}

function Write-Utf8File([string]$Path, [string]$Content) {
    [System.IO.File]::WriteAllText($Path, $Content, (New-Object System.Text.UTF8Encoding($false)))
}

$repo = (Resolve-Path "$PSScriptRoot/../..").Path
$isWindowsHost = [System.Environment]::OSVersion.Platform -eq [System.PlatformID]::Win32NT
$triplet = if ($isWindowsHost) { 'x64-windows-static' } else { 'x64-linux' }

$vcpkgRoot = if ($env:VCPKG_INSTALLATION_ROOT) {
    $env:VCPKG_INSTALLATION_ROOT
}
elseif ($env:VCPKG_ROOT) {
    $env:VCPKG_ROOT
}
else {
    throw 'VCPKG_INSTALLATION_ROOT or VCPKG_ROOT must point to a vcpkg installation.'
}
$vcpkgName = if ($isWindowsHost) { 'vcpkg.exe' } else { 'vcpkg' }
$vcpkg = Join-Path $vcpkgRoot $vcpkgName
if (-not (Test-Path -LiteralPath $vcpkg -PathType Leaf)) {
    $vcpkg = 'vcpkg'
}

if ([string]::IsNullOrWhiteSpace($SourceRef)) {
    $SourceRef = if ($env:GITHUB_SHA) { $env:GITHUB_SHA } else { (git -C $repo rev-parse HEAD).Trim() }
}
if ($SourceRef -notmatch '^[0-9a-f]{40,64}$') {
    throw "SourceRef must be a full commit SHA: $SourceRef"
}

$python = if ($isWindowsHost) { 'python' } else { 'python3' }
if (-not (Get-Command $python -ErrorAction SilentlyContinue)) {
    $python = if (Get-Command python3 -ErrorAction SilentlyContinue) { 'python3' } else { 'python' }
}

$output = if ([System.IO.Path]::IsPathRooted($OutputDirectory)) {
    $OutputDirectory
}
else {
    Join-Path $repo $OutputDirectory
}
$exports = Join-Path $output 'exports'
$combined = Join-Path $output 'combined'
$manifests = Join-Path $output 'manifests'
$overlayPorts = Join-Path $output 'overlay'
Remove-Item -LiteralPath $output -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $exports, $combined, $manifests, $overlayPorts | Out-Null

if ($isWindowsHost) {
    $clangCl = Get-Command clang-cl -ErrorAction SilentlyContinue
    if (-not $clangCl) {
        throw 'clang-cl was not found in PATH; install LLVM or run from a developer environment.'
    }
    $env:SPARKLE_CLANG_CL = $clangCl.Source
}
$existingKeep = @()
if (-not [string]::IsNullOrWhiteSpace($env:VCPKG_KEEP_ENV_VARS)) {
    $existingKeep = @($env:VCPKG_KEEP_ENV_VARS -split ';' | Where-Object { $_ })
}
$keep = @($existingKeep)
if ($isWindowsHost) { $keep += 'SPARKLE_CLANG_CL' }
if (-not [string]::IsNullOrWhiteSpace($env:CMAKE_CXX_COMPILER_LAUNCHER)) { $keep += 'CMAKE_CXX_COMPILER_LAUNCHER' }
$env:VCPKG_KEEP_ENV_VARS = ($keep | Select-Object -Unique) -join ';'

Write-Host "=== Generating registry port for $SourceRef ==="
Invoke-Checked $python @(
    (Join-Path $PSScriptRoot 'vcpkg_registry.py'),
    'generate-port',
    '--repo', $repo,
    '--ref', $SourceRef,
    '--output', $overlayPorts
) $repo

$variants = @(
    [pscustomobject]@{ Name = 'simulation'; Graphics = $false }
    [pscustomobject]@{ Name = 'graphics'; Graphics = $true }
)
if ($Variant -ne 'All') {
    $variants = @($variants | Where-Object { $_.Name -eq $Variant })
}
if (-not $isWindowsHost -and @($variants | Where-Object { $_.Graphics }).Count -gt 0) {
    throw 'The graphics vcpkg variant is supported only on Windows x64 static.'
}

$coreLibraries = @(
    'sparkle_asset',
    'sparkle_base',
    'sparkle_collision',
    'sparkle_container',
    'sparkle_design_pattern',
    'sparkle_geometry',
    'sparkle_light',
    'sparkle_math',
    'sparkle_model3d',
    'sparkle_network',
    'sparkle_physics',
    'sparkle_primitive3d',
    'sparkle_runtime',
    'sparkle_simulation2d',
    'sparkle_simulation3d',
    'sparkle_simulation_core',
    'sparkle_simulation_runtime',
    'sparkle_system',
    'sparkle_type',
    'sparkle_voxel',
    'sparkle_world'
)
$graphicsLibraries = @(
    'sparkle_application',
    'sparkle_engine_lighting',
    'sparkle_engine_runtime',
    'sparkle_engine_shadow_map',
    'sparkle_engine_widget',
    'sparkle_gpu',
    'sparkle_platform',
    'sparkle_rendering_core',
    'sparkle_rendering3d',
    'sparkle_shadow_map',
    'sparkle_voxel_rendering',
    'sparkle_widget'
)

foreach ($packageVariant in $variants) {
    $variantKey = "$($triplet)-$($packageVariant.Name)"
    $manifestDir = Join-Path $manifests $variantKey
    $installRoot = Join-Path $output "installed-$($packageVariant.Name)"
    $combinedDir = Join-Path $combined $variantKey
    New-Item -ItemType Directory -Force -Path $manifestDir, $combinedDir | Out-Null
    $dependency = [ordered]@{
        name = 'erelia-sparkle'
        'default-features' = $false
    }
    if ($packageVariant.Graphics) {
        $dependency['features'] = @('graphics')
    }
    $manifest = [ordered]@{
        name = "sparkle-$($packageVariant.Name)"
        'version-string' = '0'
        dependencies = @($dependency)
    }
    Write-Utf8File (Join-Path $manifestDir 'vcpkg.json') (($manifest | ConvertTo-Json -Depth 6) + "`n")

    Write-Host "=== Building vcpkg package variant: $($packageVariant.Name) ($triplet) ==="
    Invoke-Checked $vcpkg @(
        'install',
        "--triplet=$triplet",
        "--vcpkg-root=$vcpkgRoot",
        "--overlay-ports=$overlayPorts",
        "--x-install-root=$installRoot",
        '--no-print-usage'
    ) $manifestDir

    $installedTriplet = Join-Path $installRoot $triplet
    $expected = @(
        'include/sparkle_core.hpp',
        'include/sparkle_simulation.hpp',
        'share/erelia-sparkle/copyright',
        'share/sparkle/LICENSE',
        'share/sparkle/THIRD_PARTY_NOTICES.md',
        'share/sparkle/LICENSE-Liberation.txt'
    )
    $validatedLibraries = @($coreLibraries)
    $releasePrefix = if ($isWindowsHost) { '' } else { 'lib' }
    $releaseSuffix = if ($isWindowsHost) { '.lib' } else { '.a' }
    $debugPrefix = if ($isWindowsHost) { '' } else { 'lib' }
    $debugSuffix = if ($isWindowsHost) { 'd.lib' } else { 'd.a' }
    if ($packageVariant.Graphics) {
        $expected += @(
            'include/sparkle.hpp',
            'include/sparkle_graphics.hpp'
        )
        $validatedLibraries += $graphicsLibraries
    }
    foreach ($library in $validatedLibraries) {
        $expected += "lib/$releasePrefix$library$releaseSuffix"
        $expected += "debug/lib/$debugPrefix$library$debugSuffix"
    }
    foreach ($relative in $expected) {
        if (-not (Test-Path -LiteralPath (Join-Path $installedTriplet $relative))) {
            throw "Variant $($packageVariant.Name) ($triplet) is missing $relative"
        }
    }
    if (-not $packageVariant.Graphics) {
        $unexpectedLibrary = Join-Path $installedTriplet "lib/${releasePrefix}sparkle_gpu${releaseSuffix}"
        if (Test-Path -LiteralPath $unexpectedLibrary) {
            throw "Variant $($packageVariant.Name) ($triplet) unexpectedly contains graphical libraries"
        }
    }

    $platform = if ($isWindowsHost) { 'windows' } else { 'linux' }
    $artifactName = "erelia-sparkle-$platform-$($packageVariant.Name)"
    Invoke-Checked $vcpkg @(
        'export',
        '--zip',
        "--triplet=$triplet",
        "--vcpkg-root=$vcpkgRoot",
        "--overlay-ports=$overlayPorts",
        "--x-install-root=$installRoot",
        "--output-dir=$combinedDir",
        "--output=$artifactName"
    ) $manifestDir

    $combinedZip = Join-Path $combinedDir "$artifactName.zip"
    if (-not (Test-Path -LiteralPath $combinedZip -PathType Leaf)) {
        throw "Missing combined vcpkg export: $combinedZip"
    }
    Copy-Item -LiteralPath $combinedZip -Destination (Join-Path $exports "$artifactName.zip") -Force
    Remove-Item -LiteralPath $combinedZip -Force
}

Write-Host "Built vcpkg package variants into $exports"
