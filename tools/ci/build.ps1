[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Debug', 'Release')][string]$Configuration,
    [Parameter(Mandatory)][ValidateSet('ON', 'OFF')][string]$Tests,
    [string]$OutputDirectory = ''
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Invoke-Checked([string]$Program, [string[]]$Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program failed ($LASTEXITCODE): $Arguments" }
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
$toolchain = Join-Path $vcpkgRoot 'scripts/buildsystems/vcpkg.cmake'
if (-not (Test-Path -LiteralPath $toolchain -PathType Leaf)) {
    throw "The vcpkg toolchain file was not found: $toolchain"
}

$build = Join-Path $repo 'build/standard-test'
$output = if ([string]::IsNullOrWhiteSpace($OutputDirectory)) {
    Join-Path $repo "build/artifacts/$Configuration-$Tests"
}
elseif ([System.IO.Path]::IsPathRooted($OutputDirectory)) {
    $OutputDirectory
}
else {
    Join-Path $repo $OutputDirectory
}
$install = Join-Path $output 'install'

Remove-Item -LiteralPath $build -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath $output -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $output | Out-Null

$configure = @(
    '-S', $repo,
    '-B', $build,
    '-G', 'Ninja',
    '-DCMAKE_CXX_COMPILER=clang-cl',
    '-DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded',
    "-DCMAKE_BUILD_TYPE=$Configuration",
    '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded',
    "-DCMAKE_TOOLCHAIN_FILE=$toolchain",
    '-DVCPKG_TARGET_TRIPLET=x64-windows-static',
    '-DSPARKLE_BUILD_GRAPHICS=ON',
    "-DSPARKLE_BUILD_TESTS=$Tests",
    "-DCMAKE_INSTALL_PREFIX=$install"
)
if ($Tests -eq 'ON') {
    $configure += @(
        '-DVCPKG_MANIFEST_FEATURES=tests',
        '-DCMAKE_GTEST_DISCOVER_TESTS_DISCOVERY_MODE=PRE_TEST'
    )
}
if ($env:CMAKE_CXX_COMPILER_LAUNCHER) {
    $configure += "-DCMAKE_CXX_COMPILER_LAUNCHER=$env:CMAKE_CXX_COMPILER_LAUNCHER"
}

Invoke-Checked cmake $configure

if ($Tests -eq 'ON') {
    Invoke-Checked cmake @(
        '--build', $build,
        '--target', 'SparkleCoreTestSuite', 'SparkleGraphicsTestSuites',
        '--parallel', '4'
    )
}
else {
    Invoke-Checked cmake @('--build', $build, '--parallel', '4')
}

Invoke-Checked cmake @('--install', $build, '--prefix', $install)

if ($Tests -eq 'ON') {
    & "$PSScriptRoot/export-standard-build.ps1" `
        -Configuration $Configuration `
        -BuildDirectory $build `
        -OutputDirectory $output
    if (-not $?) { throw 'Test bundle export failed' }
}

$info = [ordered]@{
    configuration = $Configuration
    tests = ($Tests -eq 'ON')
    commit = $env:GITHUB_SHA
    runner = $env:RUNNER_OS
    architecture = $env:RUNNER_ARCH
}
$info | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $output 'build-info.json') -Encoding utf8
Write-Host "Built $Configuration (tests $Tests) into $output"
