[CmdletBinding()]
param(
    [ValidateSet('Release')][string]$Configuration = 'Release',
    [Parameter(Mandatory)][ValidateSet('ON', 'OFF')][string]$Graphics,
    [string]$BuildDirectory = 'build/standard-test',
    [Parameter(Mandatory)][string]$BundleOutput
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

$build = if ([System.IO.Path]::IsPathRooted($BuildDirectory)) {
    $BuildDirectory
}
else {
    Join-Path $repo $BuildDirectory
}
$bundle = if ([System.IO.Path]::IsPathRooted($BundleOutput)) {
    $BundleOutput
}
else {
    Join-Path $repo $BundleOutput
}
Remove-Item -LiteralPath $build -Recurse -Force -ErrorAction SilentlyContinue

# Release test bundles are the single instrumented build: the Test stage runs
# each suite once and publishes the raw profiles consumed by Coverage.
$resourceDir = (& clang-cl -print-resource-dir).Trim()
if ($LASTEXITCODE -ne 0) { throw 'Cannot locate the LLVM profile runtime' }
$runtimeDirectory = Join-Path $resourceDir 'lib/windows'
if (-not (Test-Path -LiteralPath (Join-Path $runtimeDirectory 'clang_rt.profile-x86_64.lib') -PathType Leaf)) {
    throw "LLVM profile runtime not found in $runtimeDirectory"
}
$env:LIB = if ([string]::IsNullOrWhiteSpace($env:LIB)) {
    $runtimeDirectory
}
else {
    "$env:LIB;$runtimeDirectory"
}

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
    '-DVCPKG_MANIFEST_FEATURES=tests',
    "-DSPARKLE_BUILD_GRAPHICS=$Graphics",
    '-DSPARKLE_BUILD_TESTS=ON',
    '-DCMAKE_GTEST_DISCOVER_TESTS_DISCOVERY_MODE=PRE_TEST',
    '-DCMAKE_CXX_FLAGS=/EHsc -fprofile-instr-generate -fcoverage-mapping',
    '-DCMAKE_EXE_LINKER_FLAGS=/DEFAULTLIB:clang_rt.profile-x86_64.lib'
)
if ($Graphics -eq 'OFF') {
    $configure += '-DVCPKG_MANIFEST_NO_DEFAULT_FEATURES=ON'
}
if ($env:CMAKE_CXX_COMPILER_LAUNCHER) {
    $configure += "-DCMAKE_CXX_COMPILER_LAUNCHER=$env:CMAKE_CXX_COMPILER_LAUNCHER"
}

$target = if ($Graphics -eq 'ON') { 'SparkleGraphicsTestSuites' } else { 'SparkleSimulationTestSuites' }
$suite = if ($Graphics -eq 'ON') { 'Graphics' } else { 'Core' }

Invoke-Checked cmake $configure
Invoke-Checked cmake @('--build', $build, '--target', $target, '--parallel', '4')
& "$PSScriptRoot/export-test-bundle.ps1" `
    -Suite $suite `
    -Configuration $Configuration `
    -BuildDirectory $build `
    -OutputDirectory $bundle
if (-not $?) { throw 'Test bundle export failed' }
Write-Host "Built $Configuration $suite test bundle in $bundle"
