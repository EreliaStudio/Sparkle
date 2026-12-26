param(
    [string]$Triplet = 'x64-linux',
    [string]$Feature = ''
)
$ErrorActionPreference = 'Stop'

$root = if ($env:VCPKG_INSTALLATION_ROOT) { $env:VCPKG_INSTALLATION_ROOT } else { $env:VCPKG_ROOT }
$vcpkg = Join-Path $root $(if ($env:RUNNER_OS -eq 'Windows') { 'vcpkg.exe' } else { 'vcpkg' })
if (-not (Test-Path $vcpkg)) { $vcpkg = 'vcpkg' }

$registry = 'https://erelia-studio.com/vcpkg-registry.git'
$baseline = ((git ls-remote $registry HEAD) -split '\s+')[0]
$builtin = (git -C $root rev-parse HEAD).Trim()
$dir = Join-Path $env:RUNNER_TEMP 'sparkle-registry-consumer'
Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $dir | Out-Null

$features = if ($Feature) { '"features": ["' + $Feature + '"]' } else { '"features": []' }
@"
{ "name": "sparkle-consumer", "version-string": "0", "dependencies": [{ "name": "erelia-sparkle", $features }] }
"@ | Set-Content "$dir/vcpkg.json"
@"
{ "default-registry": { "kind": "builtin", "baseline": "$builtin" }, "registries": [{ "kind": "git", "repository": "$registry", "baseline": "$baseline", "packages": ["erelia-sparkle"] }] }
"@ | Set-Content "$dir/vcpkg-configuration.json"

$env:VCPKG_BINARY_SOURCES = 'clear;http,https://erelia-studio.com/vcpkg/{sha}.zip,read'
Push-Location $dir
try {
    & $vcpkg install "--triplet=$Triplet" "--vcpkg-root=$root" "--x-install-root=$dir/installed" --only-binarycaching --no-print-usage
    if ($LASTEXITCODE -ne 0) { throw 'Registry consumer install failed' }

    $fixture = if ($Feature -eq 'graphics') {
        'GraphicsConsumer'
    } elseif ($Feature -eq 'test-library') {
        'TestLibraryConsumer'
    } else {
        'CoreConsumer'
    }
    $workspace = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
    $fixtureSource = Join-Path $workspace "tests/Packaging/$fixture"
    $fixtureBuild = Join-Path $dir "fixture-$fixture"
    $installedPrefix = Join-Path $dir "installed/$Triplet"
    $cmakeArgs = @(
        '-S', $fixtureSource,
        '-B', $fixtureBuild,
        '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Release',
        "-DCMAKE_PREFIX_PATH=$installedPrefix"
    )
    if ($env:RUNNER_OS -eq 'Windows') {
        $clangCl = (Get-Command clang-cl).Source
        $cmakeArgs += "-DCMAKE_CXX_COMPILER=$clangCl"
        $cmakeArgs += '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded'
    }
    & cmake @cmakeArgs
    if ($LASTEXITCODE -ne 0) { throw "Consumer configure failed for $fixture" }
    & cmake --build $fixtureBuild --parallel 4
    if ($LASTEXITCODE -ne 0) { throw "Consumer build failed for $fixture" }
    & ctest --test-dir $fixtureBuild --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "Consumer tests failed for $fixture" }
}
finally {
    Pop-Location
}
