<#
.SYNOPSIS
Builds Sparkle with LLVM coverage instrumentation and generates an HTML report.

.DESCRIPTION
Configures a dedicated Clang coverage build, runs functional and memory-safety tests with individual CTest timeouts, excluding golden images, benchmarks, performance and stress workloads, merges every generated raw profile, and writes an llvm-cov HTML report.

.PARAMETER Clean
Deletes the dedicated build/coverage directory before configuring.

.PARAMETER NoOpen
Does not open the generated index.html in the default browser.

.EXAMPLE
./tools/coverage.ps1

.EXAMPLE
./tools/coverage.ps1 -Clean -NoOpen
#>

[CmdletBinding()]
param(
    [switch]$Clean,
    [switch]$NoOpen,
    [string]$Triplet = "x64-windows"
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repositoryRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot ".."))
$coverageBuildDirectory = [System.IO.Path]::GetFullPath((Join-Path $repositoryRoot "build/coverage"))
$expectedBuildPrefix = [System.IO.Path]::GetFullPath((Join-Path $repositoryRoot "build")) + [System.IO.Path]::DirectorySeparatorChar

if (-not $coverageBuildDirectory.StartsWith($expectedBuildPrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
    throw "Refusing to use coverage directory outside the repository build directory: $coverageBuildDirectory"
}

foreach ($command in @("cmake", "ctest", "clang-cl", "llvm-profdata", "llvm-cov")) {
    if ($null -eq (Get-Command $command -ErrorAction SilentlyContinue)) {
        throw "Required command '$command' was not found in PATH. Install LLVM and CMake/Ninja before running coverage."
    }
}

if ([string]::IsNullOrWhiteSpace($env:VCPKG_ROOT)) {
    throw "VCPKG_ROOT is not set. Set it to your vcpkg installation directory before running coverage."
}

$toolchainFile = Join-Path $env:VCPKG_ROOT "scripts/buildsystems/vcpkg.cmake"
if (-not (Test-Path -LiteralPath $toolchainFile -PathType Leaf)) {
    throw "The vcpkg toolchain file was not found: $toolchainFile"
}

if ($Clean -and (Test-Path -LiteralPath $coverageBuildDirectory)) {
    Write-Host "Removing previous coverage build: $coverageBuildDirectory"
    Remove-Item -LiteralPath $coverageBuildDirectory -Recurse -Force
}

$runIdentifier = Get-Date -Format "yyyyMMdd-HHmmss-fff"
$runDirectory = Join-Path $coverageBuildDirectory "reports/$runIdentifier"
$profileDirectory = Join-Path $runDirectory "profiles"
$htmlDirectory = Join-Path $runDirectory "html"
$profileDataPath = Join-Path $runDirectory "sparkle.profdata"
$indexPath = Join-Path $htmlDirectory "index.html"

New-Item -ItemType Directory -Path $profileDirectory -Force | Out-Null

# clang-cl avoids the -Xclang CRT/debug flags emitted by CMake's GNU
# Clang Windows driver, which previously made coverage objects non-cacheable.
$resourceDir = (& clang-cl -print-resource-dir).Trim()
if ($LASTEXITCODE -ne 0) { throw 'Cannot locate the LLVM profile runtime' }
$runtimeDirectory = Join-Path $resourceDir 'lib/windows'
if (-not (Test-Path (Join-Path $runtimeDirectory 'clang_rt.profile-x86_64.lib'))) {
    throw "LLVM profile runtime not found in $runtimeDirectory"
}
$env:LIB = "$env:LIB;$runtimeDirectory"

$configureArguments = @(
    "-S", $repositoryRoot,
    "-B", $coverageBuildDirectory,
    "-G", "Ninja",
    "-DCMAKE_BUILD_TYPE=Release",
    "-DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded",
    "-DSPARKLE_BUILD_TESTS=ON",
    "-DVCPKG_MANIFEST_FEATURES=tests",
    "-DCMAKE_TOOLCHAIN_FILE=$toolchainFile",
    "-DCMAKE_CXX_COMPILER=clang-cl",
    "-DVCPKG_TARGET_TRIPLET=$Triplet",
    "-DCMAKE_GTEST_DISCOVER_TESTS_DISCOVERY_MODE=PRE_TEST",
    "-DCMAKE_CXX_FLAGS=/EHsc -fprofile-instr-generate -fcoverage-mapping",
    "-DCMAKE_EXE_LINKER_FLAGS=/DEFAULTLIB:clang_rt.profile-x86_64.lib"
)

if ($Triplet.EndsWith("-static")) {
    $configureArguments += '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded'
}

if ($env:CMAKE_CXX_COMPILER_LAUNCHER) {
    $configureArguments += "-DCMAKE_CXX_COMPILER_LAUNCHER=$env:CMAKE_CXX_COMPILER_LAUNCHER"
}

Write-Host "Configuring coverage build..."
& cmake @configureArguments
if ($LASTEXITCODE -ne 0) {
    throw "Coverage configuration failed with exit code $LASTEXITCODE."
}

Write-Host "Building Core and Graphics test suites..."
& cmake --build $coverageBuildDirectory --target SparkleSimulationTestSuites SparkleGraphicsTestSuites --parallel 4
if ($LASTEXITCODE -ne 0) {
    throw "Coverage build failed with exit code $LASTEXITCODE."
}

$coreTestExecutables = @(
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
    'SparkleBVHMemoryBenchmark.exe'
) | ForEach-Object { Join-Path $coverageBuildDirectory "tests/Core/$_" }
$graphicsTestExecutables = @(
    (Join-Path $coverageBuildDirectory "tests/Graphics/SparkleApplicationTestSuite.exe"),
    (Join-Path $coverageBuildDirectory "tests/Graphics/SparkleGpuTestSuite.exe"),
    (Join-Path $coverageBuildDirectory "tests/Graphics/SparkleWidgetTestSuite.exe"),
    (Join-Path $coverageBuildDirectory "tests/Graphics/SparkleEngineLightingTestSuite.exe"),
    (Join-Path $coverageBuildDirectory "tests/Graphics/SparkleEngineShadowMapTestSuite.exe"),
    (Join-Path $coverageBuildDirectory "tests/Graphics/SparkleRenderingTestSuite.exe"),
    (Join-Path $coverageBuildDirectory "tests/Graphics/SparkleModel3DRenderingTestSuite.exe"),
    (Join-Path $coverageBuildDirectory "tests/Graphics/SparkleVoxelRenderingTestSuite.exe"),
    (Join-Path $coverageBuildDirectory "tests/Graphics/SparkleEngineRuntimeTestSuite.exe"),
    (Join-Path $coverageBuildDirectory "tests/Graphics/SparkleEngineWidgetTestSuite.exe")
)
$graphicsTestExecutable = Join-Path $coverageBuildDirectory "tests/Graphics/SparkleEngineRuntimeTestSuite.exe"
$clipboardTestExecutable = Join-Path $coverageBuildDirectory "tests/Graphics/SparkleClipboardTestSuite.exe"
foreach ($testExecutable in @($coreTestExecutables + @($clipboardTestExecutable) + $graphicsTestExecutables)) {
    if (-not (Test-Path -LiteralPath $testExecutable -PathType Leaf)) {
        throw "The test executable was not produced: $testExecutable"
    }
}

$previousProfilePattern = $env:LLVM_PROFILE_FILE
$testExitCode = 0
try {
    $env:LLVM_PROFILE_FILE = Join-Path $profileDirectory "sparkle-%p-%m.profraw"
    Write-Host "Running functional and memory-safety coverage tests..."
    $excluded = '^(Golden|Benchmark|Performance|Stress)$'
    & ctest --test-dir $coverageBuildDirectory -L '^Fast$' -LE $excluded --output-on-failure --no-tests=error --timeout 120 --parallel 2 --output-junit (Join-Path $runDirectory "results-fast.xml")
    $fastExitCode = $LASTEXITCODE
    & ctest --test-dir $coverageBuildDirectory -LE '^(Fast|Golden|Benchmark|Performance|Stress)$' --output-on-failure --no-tests=error --timeout 120 --parallel 1 --output-junit (Join-Path $runDirectory "results.xml")
    $serialExitCode = $LASTEXITCODE
    $testExitCode = if ($fastExitCode -ne 0) { $fastExitCode } else { $serialExitCode }
}
finally {
    if ($null -eq $previousProfilePattern) {
        Remove-Item Env:\LLVM_PROFILE_FILE -ErrorAction SilentlyContinue
    }
    else {
        $env:LLVM_PROFILE_FILE = $previousProfilePattern
    }
}

$profilePaths = @(Get-ChildItem -LiteralPath $profileDirectory -Filter "*.profraw" -File | Select-Object -ExpandProperty FullName)
if ($profilePaths.Count -eq 0) {
    throw "The tests produced no LLVM coverage profiles."
}

Write-Host "Merging $($profilePaths.Count) coverage profile(s)..."
& llvm-profdata merge -sparse $profileDirectory "-o=$profileDataPath"
if ($LASTEXITCODE -ne 0) {
    throw "Coverage profile merge failed with exit code $LASTEXITCODE."
}

$ignorePattern = "(tests|build|vcpkg_installed)[\\/]"

$coverageObjects = @("-object=$clipboardTestExecutable")
foreach ($executable in $coreTestExecutables) {
    $coverageObjects += "-object=$executable"
}
foreach ($executable in $graphicsTestExecutables) {
    if ($executable -ne $graphicsTestExecutable) {
        $coverageObjects += "-object=$executable"
    }
}

Write-Host "Coverage summary:"
& llvm-cov report $graphicsTestExecutable @coverageObjects "-instr-profile=$profileDataPath" "-ignore-filename-regex=$ignorePattern"
if ($LASTEXITCODE -ne 0) {
    throw "Coverage summary generation failed with exit code $LASTEXITCODE."
}

Write-Host "Generating HTML report..."
& llvm-cov show $graphicsTestExecutable `
    @coverageObjects `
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

Write-Host "Coverage report: $indexPath"

if (-not $NoOpen) {
    Start-Process -FilePath $indexPath
}

if ($testExitCode -ne 0) {
    throw "Sparkle test suites failed with exit code $testExitCode. The partial coverage report is available at: $indexPath"
}
