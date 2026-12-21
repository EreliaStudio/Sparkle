[CmdletBinding()]
param(
    [string]$OutputDirectory = 'build/vcpkg-packages',
    [ValidateSet('All', 'simulation', 'graphics')][string]$Variant = 'All'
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

function Copy-ZipEntry([System.IO.Compression.ZipArchiveEntry]$Entry, [System.IO.Compression.ZipArchive]$Archive) {
    $target = $Archive.CreateEntry($Entry.FullName, [System.IO.Compression.CompressionLevel]::Optimal)
    if ($Entry.FullName.EndsWith('/')) { return }
    $inputStream = $Entry.Open()
    $outputStream = $target.Open()
    try {
        $inputStream.CopyTo($outputStream)
    }
    finally {
        $outputStream.Dispose()
        $inputStream.Dispose()
    }
}

function Split-VcpkgExport([string]$SourceZip, [string]$DebugZip, [string]$ReleaseZip) {
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $source = [System.IO.Compression.ZipFile]::OpenRead($SourceZip)
    $debug = [System.IO.Compression.ZipFile]::Open($DebugZip, [System.IO.Compression.ZipArchiveMode]::Create)
    $release = [System.IO.Compression.ZipFile]::Open($ReleaseZip, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($entry in $source.Entries) {
            $isReleaseBinary = $entry.FullName -match '^[^/]+/installed/x64-windows-static/(lib|bin)/'
            $isDebugBinary = $entry.FullName -match '^[^/]+/installed/x64-windows-static/debug/'
            if (-not $isReleaseBinary) { Copy-ZipEntry $entry $debug }
            if (-not $isDebugBinary) { Copy-ZipEntry $entry $release }
        }
    }
    finally {
        $debug.Dispose()
        $release.Dispose()
        $source.Dispose()
    }
}

$repo = (Resolve-Path "$PSScriptRoot/../..").Path
$vcpkgRoot = if ($env:VCPKG_INSTALLATION_ROOT) {
    $env:VCPKG_INSTALLATION_ROOT
}
elseif ($env:VCPKG_ROOT) {
    $env:VCPKG_ROOT
}
else {
    throw 'VCPKG_INSTALLATION_ROOT or VCPKG_ROOT must point to a vcpkg installation.'
}
$vcpkg = Join-Path $vcpkgRoot 'vcpkg.exe'
if (-not (Test-Path -LiteralPath $vcpkg -PathType Leaf)) {
    $vcpkg = 'vcpkg'
}
$overlayPorts = Join-Path $repo 'ports'
$triplets = Join-Path $repo 'tools/ci/triplets'
$output = if ([System.IO.Path]::IsPathRooted($OutputDirectory)) {
    $OutputDirectory
}
else {
    Join-Path $repo $OutputDirectory
}
$exports = Join-Path $output 'exports'
$combined = Join-Path $output 'combined'
$manifests = Join-Path $output 'manifests'
Remove-Item -LiteralPath $output -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $exports, $combined, $manifests | Out-Null

# vcpkg scrubs PATH for port builds: hand the port the resolved clang-cl path.
$clangCl = Get-Command clang-cl -ErrorAction SilentlyContinue
if (-not $clangCl) {
    throw 'clang-cl was not found in PATH; install LLVM or run from a developer environment.'
}
$env:SPARKLE_CLANG_CL = $clangCl.Source
$existingKeep = @()
if (-not [string]::IsNullOrWhiteSpace($env:VCPKG_KEEP_ENV_VARS)) {
    $existingKeep = @($env:VCPKG_KEEP_ENV_VARS -split ';' | Where-Object { $_ })
}
$env:VCPKG_KEEP_ENV_VARS = (@($existingKeep + @('SPARKLE_CLANG_CL')) | Select-Object -Unique) -join ';'

# Keep the port ABI tied to the packaged C++ source, not just the port files.
if ($env:GITHUB_ACTIONS -eq 'true') {
    $fingerprint = & "$PSScriptRoot/package-source-fingerprint.ps1"
    Set-Content -LiteralPath (Join-Path $overlayPorts 'erelia-sparkle/ci-source-tree.txt') -Value $fingerprint -Encoding ascii
}

$variants = @(
    [pscustomobject]@{ Name = 'simulation'; Graphics = $false; Suffix = '' },
    [pscustomobject]@{ Name = 'graphics'; Graphics = $true; Suffix = '-graphics' }
)
if ($Variant -ne 'All') {
    $variants = @($variants | Where-Object { $_.Name -eq $Variant })
}

foreach ($packageVariant in $variants) {
    $manifestDir = Join-Path $manifests $packageVariant.Name
    $installRoot = Join-Path $output "installed-$($packageVariant.Name)"
    New-Item -ItemType Directory -Force -Path $manifestDir | Out-Null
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
    $manifest | ConvertTo-Json -Depth 6 |
        Set-Content -LiteralPath (Join-Path $manifestDir 'vcpkg.json') -Encoding utf8

    Write-Host "=== Building vcpkg package variant: $($packageVariant.Name) ==="
    Invoke-Checked $vcpkg @(
        'install',
        '--triplet=x64-windows-static',
        "--vcpkg-root=$vcpkgRoot",
        "--overlay-ports=$overlayPorts",
        "--overlay-triplets=$triplets",
        "--x-install-root=$installRoot",
        '--no-print-usage'
    ) $manifestDir

    $installedTriplet = Join-Path $installRoot 'x64-windows-static'
    $expected = @(
        'include/sparkle_core.hpp',
        'include/sparkle_simulation.hpp',
        'share/erelia-sparkle/copyright'
    )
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
    foreach ($library in $coreLibraries) {
        $expected += @(
            "lib/$library.lib",
            "debug/lib/${library}d.lib"
        )
    }
    if ($packageVariant.Graphics) {
        $expected += @(
            'include/sparkle.hpp',
            'include/sparkle_graphics.hpp'
        )
        $graphicsLibraries = @(
            'sparkle_application',
            'sparkle_engine_lighting',
            'sparkle_engine_runtime',
            'sparkle_engine_shadow_map',
            'sparkle_engine_widget',
            'sparkle_gpu',
            'sparkle_platform',
            'sparkle_rendering',
            'sparkle_voxel_rendering',
            'sparkle_widget'
        )
        foreach ($library in $graphicsLibraries) {
            $expected += @(
                "lib/$library.lib",
                "debug/lib/${library}d.lib"
            )
        }
    }
    foreach ($relative in $expected) {
        if (-not (Test-Path -LiteralPath (Join-Path $installedTriplet $relative))) {
            throw "Variant $($packageVariant.Name) is missing $relative"
        }
    }

    $combinedName = "erelia-sparkle-$($packageVariant.Name)"
    Invoke-Checked $vcpkg @(
        'export',
        '--zip',
        '--triplet=x64-windows-static',
        "--vcpkg-root=$vcpkgRoot",
        "--overlay-ports=$overlayPorts",
        "--overlay-triplets=$triplets",
        "--x-install-root=$installRoot",
        "--output-dir=$combined",
        "--output=$combinedName"
    ) $manifestDir

    $combinedZip = Join-Path $combined "$combinedName.zip"
    if (-not (Test-Path -LiteralPath $combinedZip -PathType Leaf)) {
        throw "Missing combined vcpkg export: $combinedZip"
    }
    $debugZip = Join-Path $exports "erelia-sparkle-debug$($packageVariant.Suffix).zip"
    $releaseZip = Join-Path $exports "erelia-sparkle-release$($packageVariant.Suffix).zip"
    Split-VcpkgExport -SourceZip $combinedZip -DebugZip $debugZip -ReleaseZip $releaseZip
    Remove-Item -LiteralPath $combinedZip -Force
}

Write-Host "Built vcpkg package variants into $exports"
