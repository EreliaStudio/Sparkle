[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Debug', 'Release')][string]$Configuration,
    [string]$BuildDirectory = 'build/standard-test',
    [string]$OutputDirectory = 'build/ci-bundles'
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
if (-not (Test-Path -LiteralPath $build -PathType Container)) {
    throw "The build directory was not found: $build"
}

$compiler = 'clang-cl'
$compilerVersion = (& $compiler --version | Out-String).Trim()
if ($LASTEXITCODE -ne 0) { throw 'Could not identify the compiler' }

$origin = [ordered]@{
    workspace = (Resolve-Path $repo).Path
    commit = $env:GITHUB_SHA
    os = $env:RUNNER_OS
    architecture = $env:RUNNER_ARCH
    image = $env:ImageVersion
    configuration = $Configuration
    compiler = $compiler
    compilerVersion = $compilerVersion
    triplet = 'x64-windows-static'
    runtime = 'static MSVC'
    suites = [ordered]@{}
}

function Export-TestSuite([string]$Suite, [string[]]$Executables) {
    $relative = "tests/$Suite"
    $source = Join-Path $build $relative
    $destination = Join-Path $output $relative
    if (-not (Test-Path -LiteralPath $source -PathType Container)) {
        throw "Missing $Suite build directory: $source"
    }
    New-Item -ItemType Directory -Force -Path $destination | Out-Null

    # Force PRE_TEST discovery on the producer. The consumer never needs CMake or discovery.
    $inventoryJson = & ctest --test-dir $source --show-only=json-v1
    if ($LASTEXITCODE -ne 0) { throw "$Suite discovery failed" }
    $inventory = ($inventoryJson -join [Environment]::NewLine) | ConvertFrom-Json
    $names = @($inventory.tests | ForEach-Object { $_.name } | Sort-Object)
    if ($names.Count -eq 0 -or @($names | Sort-Object -Unique).Count -ne $names.Count -or
        @($names | Where-Object { $_ -notlike "$Suite.*" -or $_ -match 'NOT_BUILT' }).Count -ne 0) {
        throw "$Suite discovery produced an empty, duplicate or invalid inventory"
    }

    foreach ($executable in $Executables) {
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

    $origin.suites[$Suite] = [ordered]@{
        executables = $Executables
        tests = $names
    }
    Write-Host "Exported $Suite ($($names.Count) tests)"
}

Export-TestSuite -Suite Core -Executables @(
    'SparkleCoreTestSuite.exe',
    'SparkleBVHMemoryBenchmark.exe'
)
Export-TestSuite -Suite Graphics -Executables @(
    'SparkleApplicationTestSuite.exe',
    'SparkleGpuTestSuite.exe',
    'SparkleWidgetTestSuite.exe',
    'SparkleEngineTestSuite.exe',
    'SparkleClipboardTestSuite.exe'
)

@(
    'subdirs("tests/Core")',
    'subdirs("tests/Graphics")'
) | Set-Content -LiteralPath (Join-Path $output 'CTestTestfile.cmake') -Encoding utf8
$origin | ConvertTo-Json -Depth 8 |
    Set-Content -LiteralPath (Join-Path $output 'build-origin.json') -Encoding utf8
