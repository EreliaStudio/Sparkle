param([string]$Destination = 'build/testRelease/tests/Graphics')
$ErrorActionPreference = 'Stop'

$version = '23.3.4'
$root = Join-Path $env:RUNNER_TEMP "mesa-$version"
curl.exe -L -sSf "https://github.com/pal1000/mesa-dist-win/releases/download/$version/mesa3d-$version-release-msvc.7z" -o "$root.7z"
7z x "$root.7z" "-o$root" -y | Out-Null
New-Item -ItemType Directory -Force $Destination | Out-Null
Copy-Item "$root/x64/*.dll" $Destination -Force
