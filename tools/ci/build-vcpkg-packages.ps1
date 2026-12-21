[CmdletBinding()]
param(
    [string]$OutputDirectory = 'build/vcpkg-packages',
    [ValidateSet('All', 'simulation', 'graphics')][string]$Variant = 'All',
    [ValidateSet('All', 'Debug', 'Release')][string]$Configuration = 'All'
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

function Extract-VcpkgConfiguration([string]$SourceZip, [string]$DestinationZip, [string]$BuildConfiguration) {
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $source = [System.IO.Compression.ZipFile]::OpenRead($SourceZip)
    $destination = [System.IO.Compression.ZipFile]::Open($DestinationZip, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($entry in $source.Entries) {
            $isReleaseBinary = $entry.FullName -match '^[^/]+/installed/x64-windows-static/(lib|bin)/'
            $isDebugTree = $entry.FullName -match '^[^/]+/installed/x64-windows-static/debug/'
            $include = if ($BuildConfiguration -eq 'Debug') { -not $isReleaseBinary } else { -not $isDebugTree }
            if ($include) { Copy-ZipEntry $entry $destination }
        }
    }
    finally {
        $destination.Dispose()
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
$configurations = if ($Configuration -eq 'All') { @('Debug', 'Release') } else { @($Configuration) }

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
$configurationMarker = Join-Path $overlayPorts 'erelia-sparkle/ci-package-configuration.txt'

try {
    foreach ($buildConfiguration in $configurations) {
        $configLower = $buildConfiguration.ToLowerInvariant()
        $configWord = if ($configLower -eq 'debug') { 'Debug' } else { 'Release' }
        $libRoot = if ($configLower -eq 'debug') { 'debug/lib' } else { 'lib' }
        $libPostfix = if ($configLower -eq 'debug') { 'd' } else { '' }
        $oppositeLibRoot = if ($configLower -eq 'debug') { 'lib' } else { 'debug/lib' }
        $oppositePostfix = if ($configLower -eq 'debug') { '' } else { 'd' }
        Set-Content -LiteralPath $configurationMarker -Value $configLower -Encoding ascii

        foreach ($packageVariant in $variants) {
            $variantKey = "$($packageVariant.Name)-$configLower"
            $manifestDir = Join-Path $manifests $variantKey
            $installRoot = Join-Path $output "installed-$variantKey"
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
                name = "sparkle-$($packageVariant.Name)-$configLower"
                'version-string' = '0'
                dependencies = @($dependency)
            }
            $manifest | ConvertTo-Json -Depth 6 |
                Set-Content -LiteralPath (Join-Path $manifestDir 'vcpkg.json') -Encoding utf8

            Write-Host "=== Building vcpkg package variant: $($packageVariant.Name) ($configWord) ==="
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
                'share/erelia-sparkle/copyright',
                'share/sparkle/LICENSE',
                'share/sparkle/THIRD_PARTY_NOTICES.md',
                'share/sparkle/LICENSE-Liberation.txt'
            )
            $validatedLibraries = @($coreLibraries)
            if ($packageVariant.Graphics) {
                $expected += @(
                    'include/sparkle.hpp',
                    'include/sparkle_graphics.hpp'
                )
                $validatedLibraries += $graphicsLibraries
            }
            foreach ($library in $validatedLibraries) {
                $expected += "$libRoot/$library$libPostfix.lib"
            }
            foreach ($relative in $expected) {
                if (-not (Test-Path -LiteralPath (Join-Path $installedTriplet $relative))) {
                    throw "Variant $($packageVariant.Name) ($configWord) is missing $relative"
                }
            }
            foreach ($library in $validatedLibraries) {
                $unexpected = Join-Path $installedTriplet "$oppositeLibRoot/$library$oppositePostfix.lib"
                if (Test-Path -LiteralPath $unexpected) {
                    throw "Variant $($packageVariant.Name) ($configWord) unexpectedly contains $unexpected"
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
                "--output-dir=$combinedDir",
                "--output=$combinedName"
            ) $manifestDir

            $combinedZip = Join-Path $combinedDir "$combinedName.zip"
            if (-not (Test-Path -LiteralPath $combinedZip -PathType Leaf)) {
                throw "Missing combined vcpkg export: $combinedZip"
            }
            $packageZip = Join-Path $exports "erelia-sparkle-$configLower$($packageVariant.Suffix).zip"
            Extract-VcpkgConfiguration -SourceZip $combinedZip -DestinationZip $packageZip -BuildConfiguration $configWord
            Remove-Item -LiteralPath $combinedZip -Force
        }
    }
}
finally {
    Remove-Item -LiteralPath $configurationMarker -Force -ErrorAction SilentlyContinue
}

Write-Host "Built vcpkg package variants into $exports"
