[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Core', 'Graphics')][string]$Suite,
    [Parameter(Mandatory)][ValidateSet('Release')][string]$Configuration,
    [string]$BuildDirectory = 'build/standard-test',
    [Parameter(Mandatory)][string]$OutputDirectory
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repo = (Resolve-Path "$PSScriptRoot/../..").Path
$build = if ([System.IO.Path]::IsPathRooted($BuildDirectory)) {
    $BuildDirectory
}
else {
    Join-Path $repo $BuildDirectory
}
$output = if ([System.IO.Path]::IsPathRooted($OutputDirectory)) {
    $OutputDirectory
}
else {
    Join-Path $repo $OutputDirectory
}
$source = Join-Path $build "tests/$Suite"
if (-not (Test-Path -LiteralPath $source -PathType Container)) {
    throw "Missing $Suite build directory: $source"
}
$destination = Join-Path $output "tests/$Suite"
Remove-Item -LiteralPath $output -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $destination | Out-Null

$executables = if ($Suite -eq 'Core') {
    @(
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
    )
}
else {
    @(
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
}

$inventoryJson = & ctest --test-dir $source --show-only=json-v1
if ($LASTEXITCODE -ne 0) { throw "$Suite discovery failed" }
$inventory = ($inventoryJson -join [Environment]::NewLine) | ConvertFrom-Json
$tests = @($inventory.tests | ForEach-Object { $_.name } | Sort-Object)
if ($tests.Count -eq 0) { throw "$Suite discovery produced an empty inventory" }

foreach ($executable in $executables) {
    $path = Join-Path $source $executable
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        throw "Missing test executable: $path"
    }
    Copy-Item -LiteralPath $path -Destination $destination
}
Get-ChildItem -LiteralPath $source -Filter '*.dll' -File | ForEach-Object {
    Copy-Item -LiteralPath $_.FullName -Destination $destination
}

$registrations = @(Get-ChildItem -LiteralPath $source -Filter '*_tests.cmake' -File | Sort-Object Name)
if ($registrations.Count -eq 0) { throw "Missing $Suite registrations" }
foreach ($registration in $registrations) {
    Copy-Item -LiteralPath $registration.FullName -Destination $destination
}
$registrations | ForEach-Object { 'include("' + $_.Name + '")' } |
    Set-Content -LiteralPath (Join-Path $destination 'CTestTestfile.cmake') -Encoding utf8
'subdirs("tests/' + $Suite + '")' |
    Set-Content -LiteralPath (Join-Path $output 'CTestTestfile.cmake') -Encoding utf8

$compilerVersion = (& clang-cl --version | Out-String).Trim()
if ($LASTEXITCODE -ne 0) { throw 'Could not identify the compiler' }
$origin = [ordered]@{
    workspace = (Resolve-Path $repo).Path
    commit = $env:GITHUB_SHA
    os = $env:RUNNER_OS
    architecture = $env:RUNNER_ARCH
    image = $env:ImageVersion
    configuration = $Configuration
    suite = $Suite
    coverage = 'llvm-source-based'
    compiler = 'clang-cl'
    compilerVersion = $compilerVersion
    triplet = 'x64-windows-static'
    runtime = 'static MSVC'
    executables = $executables
    tests = $tests
}
$origin | ConvertTo-Json -Depth 6 |
    Set-Content -LiteralPath (Join-Path $output 'build-origin.json') -Encoding utf8
Write-Host "Exported $Suite ($($tests.Count) tests)"
