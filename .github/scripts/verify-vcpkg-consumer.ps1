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
}
finally {
    Pop-Location
}
