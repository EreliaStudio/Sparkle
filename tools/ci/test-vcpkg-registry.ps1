[CmdletBinding()]
param(
    [ValidateSet('simulation', 'graphics')][string]$Variant = 'graphics',
    [string]$Triplet = '',
    [string]$RegistryUrl = 'https://erelia-studio.com/vcpkg-registry.git',
    [string]$CacheUrlTemplate = 'https://erelia-studio.com/vcpkg/{sha}.zip',
    [string]$Baseline = ''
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
if ([string]::IsNullOrWhiteSpace($Triplet)) {
    $Triplet = if ($isWindowsHost) { 'x64-windows-static' } else { 'x64-linux' }
}
if (-not $isWindowsHost -and $Variant -eq 'graphics') {
    throw 'The graphics variant is supported only on Windows x64 static.'
}

if ([string]::IsNullOrWhiteSpace($Baseline)) {
    $remote = & git ls-remote $RegistryUrl HEAD 2>$null
    if ($LASTEXITCODE -ne 0 -or [string]::IsNullOrWhiteSpace($remote)) {
        throw "Cannot resolve registry baseline from $RegistryUrl"
    }
    $Baseline = ($remote -split '\s+')[0]
}
if ($Baseline -notmatch '^[0-9a-f]{40,64}$') {
    throw "Invalid registry baseline: $Baseline"
}

$vcpkgRoot = if ($env:VCPKG_INSTALLATION_ROOT) {
    $env:VCPKG_INSTALLATION_ROOT
}
elseif ($env:VCPKG_ROOT) {
    $env:VCPKG_ROOT
}
else {
    throw 'VCPKG_INSTALLATION_ROOT or VCPKG_ROOT must point to a vcpkg installation.'
}
$vcpkgBaseline = (& git -C $vcpkgRoot rev-parse HEAD 2>$null)
if ($LASTEXITCODE -ne 0 -or [string]::IsNullOrWhiteSpace($vcpkgBaseline)) {
    throw "Cannot resolve the vcpkg builtin registry baseline from $vcpkgRoot"
}
$vcpkgBaseline = $vcpkgBaseline.Trim()
if ($vcpkgBaseline -notmatch '^[0-9a-f]{40,64}$') {
    throw "Invalid vcpkg builtin registry baseline: $vcpkgBaseline"
}
$vcpkgName = if ($isWindowsHost) { 'vcpkg.exe' } else { 'vcpkg' }
$vcpkg = Join-Path $vcpkgRoot $vcpkgName
if (-not (Test-Path -LiteralPath $vcpkg -PathType Leaf)) {
    $vcpkg = 'vcpkg'
}

$tempRoot = if ($env:RUNNER_TEMP) { $env:RUNNER_TEMP } else { Join-Path $repo 'build' }
$root = Join-Path $tempRoot 'sparkle-registry-consumer'
Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue
$consumer = Join-Path $root 'consumer'
New-Item -ItemType Directory -Force -Path $consumer | Out-Null

$dependency = [ordered]@{ name = 'erelia-sparkle' }
if ($Variant -eq 'graphics') {
    $dependency['features'] = @('graphics')
}
$manifest = [ordered]@{
    name = 'sparkle-registry-consumer'
    'version-string' = '0'
    dependencies = @($dependency)
}
Write-Utf8File (Join-Path $consumer 'vcpkg.json') (($manifest | ConvertTo-Json -Depth 6) + "`n")

$configuration = [ordered]@{
    'default-registry' = [ordered]@{
        kind = 'builtin'
        baseline = $vcpkgBaseline
    }
    registries = @(
        [ordered]@{
            kind = 'git'
            repository = $RegistryUrl
            baseline = $Baseline
            packages = @('erelia-sparkle')
        }
    )
}
Write-Utf8File (Join-Path $consumer 'vcpkg-configuration.json') (($configuration | ConvertTo-Json -Depth 6) + "`n")

$components = if ($Variant -eq 'graphics') { 'Core Graphics' } else { 'Core Engine' }
$linkTarget = if ($Variant -eq 'graphics') { 'sparkle::engine' } else { 'sparkle::simulation' }
$header = if ($Variant -eq 'graphics') { 'sparkle_graphics.hpp' } else { 'sparkle_simulation.hpp' }
$targetChecks = if ($Variant -eq 'graphics') {
    @('sparkle::core', 'sparkle::gpu', 'sparkle::application', 'sparkle::widget', 'sparkle::engine', 'sparkle::rendering', 'sparkle::all', 'sparkle::sparkle')
} else {
    @('sparkle::core', 'sparkle::simulation', 'sparkle::all')
}
$targetChecksPowerShell = ($targetChecks | ForEach-Object {
    "if(NOT TARGET $_)`n    message(FATAL_ERROR `"Missing target $_`")`nendif()"
}) -join "`n"

Write-Utf8File (Join-Path $consumer 'CMakeLists.txt') @"
cmake_minimum_required(VERSION 3.25)
project(SparkleRegistryConsumer LANGUAGES CXX)

find_package(sparkle CONFIG REQUIRED COMPONENTS $components)

$targetChecksPowerShell

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE $linkTarget)

enable_testing()
add_test(NAME registry-consumer COMMAND consumer)
"@

Write-Utf8File (Join-Path $consumer 'main.cpp') @"
#include <$header>

int main()
{
    return 0;
}
"@

$installRoot = Join-Path $root 'installed'
Write-Host "=== Installing erelia-sparkle ($Variant) from registry baseline $Baseline using VPS binary cache only ==="
$env:VCPKG_BINARY_SOURCES = "clear;http,$CacheUrlTemplate,read"
Invoke-Checked $vcpkg @(
    'install',
    "--triplet=$Triplet",
    "--vcpkg-root=$vcpkgRoot",
    "--x-install-root=$installRoot",
    '--only-binarycaching',
    '--no-print-usage'
) $consumer

$installed = Join-Path $installRoot $Triplet
$required = @(
    'include/sparkle_core.hpp',
    'include/sparkle_simulation.hpp',
    'share/sparkle/LICENSE',
    'share/sparkle/THIRD_PARTY_NOTICES.md',
    'share/sparkle/LICENSE-Liberation.txt',
    'share/erelia-sparkle/copyright'
)
if ($Variant -eq 'graphics') {
    $required += @('include/sparkle_graphics.hpp')
}
if ($isWindowsHost) {
    $required += 'lib/sparkle_base.lib'
    $required += 'debug/lib/sparkle_based.lib'
    if ($Variant -eq 'graphics') {
        $required += 'lib/sparkle_gpu.lib'
        $required += 'debug/lib/sparkle_gpud.lib'
    }
} else {
    $required += 'lib/libsparkle_base.a'
    $required += 'debug/lib/libsparkle_based.a'
}
foreach ($relative in $required) {
    if (-not (Test-Path -LiteralPath (Join-Path $installed $relative))) {
        throw "Registry installation is missing $relative"
    }
}

$build = Join-Path $root 'build'
$toolchain = Join-Path $vcpkgRoot 'scripts/buildsystems/vcpkg.cmake'
$configure = @(
    '-S', $consumer,
    '-B', $build,
    '-G', 'Ninja',
    '-DCMAKE_BUILD_TYPE=Release',
    "-DCMAKE_TOOLCHAIN_FILE=$toolchain",
    "-DVCPKG_TARGET_TRIPLET=$Triplet",
    "-DVCPKG_INSTALLED_DIR=$installRoot",
    '-DVCPKG_MANIFEST_MODE=OFF',
    '-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF',
    '-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF'
)
if ($isWindowsHost) {
    $configure += @(
        '-DCMAKE_CXX_COMPILER=clang-cl',
        '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>',
        '-DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded'
    )
}
Invoke-Checked cmake $configure $repo
Invoke-Checked cmake @('--build', $build, '--parallel', '4') $repo
Invoke-Checked ctest @('--test-dir', $build, '--output-on-failure', '--no-tests=error') $repo

"Registry consumer verification passed ($Variant, $Triplet, baseline $Baseline)." |
    Set-Content -LiteralPath (Join-Path $root 'verification.log')
