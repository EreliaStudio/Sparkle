param(
    [ValidateSet('windows-default', 'windows-graphics', 'windows-test-library', 'linux-default', 'linux-graphics', 'linux-test-library')][string]$Variant = 'windows-default',
    [string]$Triplet = 'x64-windows-static'
)
$ErrorActionPreference = 'Stop'

$root = $env:VCPKG_INSTALLATION_ROOT
$vcpkg = Join-Path $root $(if ($env:RUNNER_OS -eq 'Windows') { 'vcpkg.exe' } else { 'vcpkg' })
if (-not (Test-Path $vcpkg)) { $vcpkg = 'vcpkg' }
$python = if ($env:RUNNER_OS -eq 'Windows') { 'python' } else { 'python3' }

$cache = Join-Path $env:GITHUB_WORKSPACE '.vcpkg-cache'
$manifest = Join-Path $env:GITHUB_WORKSPACE 'build/manifest'
$overlay = Join-Path $env:GITHUB_WORKSPACE 'build/overlay'
New-Item -ItemType Directory -Force $cache, $manifest | Out-Null

& $python .github/scripts/vcpkg_registry.py generate-port --repo . --ref $env:GITHUB_SHA --output $overlay
if ($LASTEXITCODE -ne 0) { throw 'Port generation failed' }

$features = if ($Variant -in @('windows-graphics', 'linux-graphics')) {
    ',"features":["graphics"]'
} elseif ($Variant -like '*-test-library') {
    ',"features":["test-library"]'
} else {
    ''
}
$json = '{"name":"sparkle-package","version-string":"0","dependencies":[{"name":"erelia-sparkle","default-features":false' + $features + '}]}'
[System.IO.File]::WriteAllText((Join-Path $manifest 'vcpkg.json'), $json)

$env:VCPKG_BINARY_SOURCES = "clear;files,$cache,readwrite"
if ($env:RUNNER_OS -eq 'Windows') {
    $env:SPARKLE_CLANG_CL = (Get-Command clang-cl).Source
    $env:VCPKG_KEEP_ENV_VARS = 'SPARKLE_CLANG_CL'
}

Push-Location $manifest
try {
    & $vcpkg install "--triplet=$Triplet" "--vcpkg-root=$root" "--overlay-ports=$overlay" '--x-install-root=installed' --no-print-usage
    if ($LASTEXITCODE -ne 0) { throw 'vcpkg install failed' }
}
finally {
    Pop-Location
}
