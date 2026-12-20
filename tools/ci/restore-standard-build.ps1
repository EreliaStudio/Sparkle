[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Debug', 'Release')][string]$Configuration,
    [ValidateSet('Core', 'Graphics', 'Both')][string]$Suite = 'Both',
    [string]$BuildDirectory = 'build/standard-test'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$build = if ([System.IO.Path]::IsPathRooted($BuildDirectory)) {
    $BuildDirectory
}
else {
    Join-Path (Resolve-Path .).Path $BuildDirectory
}
$originPath = Join-Path $build 'build-origin.json'
if (-not (Test-Path -LiteralPath $originPath -PathType Leaf)) {
    throw "The test bundle metadata was not found: $originPath"
}
$origin = Get-Content -LiteralPath $originPath -Raw | ConvertFrom-Json

# Compiled resource paths and frozen CTest commands refer to the original workspace.
if ($origin.workspace -ne (Resolve-Path .).Path -or
    $origin.commit -ne $env:GITHUB_SHA -or
    $origin.os -ne $env:RUNNER_OS -or
    $origin.architecture -ne $env:RUNNER_ARCH -or
    $origin.configuration -ne $Configuration) {
    throw 'The downloaded test bundle is incompatible with this checkout or configuration'
}
if ($origin.image -ne $env:ImageVersion) {
    Write-Warning "Runner image changed from $($origin.image) to $env:ImageVersion; validating executable inventory"
}

$selectedSuites = if ($Suite -eq 'Both') { @('Core', 'Graphics') } else { @($Suite) }
foreach ($suiteName in $selectedSuites) {
    $suiteData = $origin.suites.$suiteName
    if ($null -eq $suiteData) { throw "The test bundle does not contain the $suiteName suite" }
    foreach ($name in $suiteData.executables) {
        $executable = Join-Path $build "tests/$suiteName/$name"
        if (-not (Test-Path -LiteralPath $executable -PathType Leaf)) {
            throw "Missing $name"
        }
    }
}

$inventoryJson = & ctest --test-dir $build --show-only=json-v1
if ($LASTEXITCODE -ne 0) { throw 'Downloaded CTest registration is invalid' }
$inventory = ($inventoryJson -join [Environment]::NewLine) | ConvertFrom-Json
$prefixes = @($selectedSuites | ForEach-Object { "$_." })
$names = @(
    $inventory.tests |
        Where-Object {
            $name = $_.name
            @($prefixes | Where-Object { $name -like "$_*" }).Count -gt 0
        } |
        ForEach-Object { $_.name } |
        Sort-Object
)
$expected = @(
    $selectedSuites |
        ForEach-Object { $origin.suites.$_.tests } |
        Sort-Object
)
if ($names.Count -eq 0 -or $names.Count -ne $expected.Count -or
    @(Compare-Object $expected $names -SyncWindow 0).Count -ne 0) {
    throw "Downloaded test inventory differs from the producer ($($names.Count) versus $($expected.Count))"
}

$executableCount = @($selectedSuites | ForEach-Object { $origin.suites.$_.executables }).Count
Write-Host "Verified $($selectedSuites -join '/') $Configuration bundle: $($names.Count) tests, $executableCount executables; $($origin.compilerVersion)"
