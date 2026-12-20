# Runs each GoogleTest suite in its own process to isolate global OpenGL/test
# state while avoiding one llvmpipe startup per individual test case.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Executable,

    [Parameter(Mandatory = $true)]
    [string]$ResultsDirectory
)

$ErrorActionPreference = 'Stop'

$resolvedExecutable = (Resolve-Path -LiteralPath $Executable).Path
$resolvedResultsDirectory = [System.IO.Path]::GetFullPath($ResultsDirectory)
New-Item -ItemType Directory -Force -Path $resolvedResultsDirectory | Out-Null

$listOutput = & $resolvedExecutable --gtest_list_tests
if ($LASTEXITCODE -ne 0) {
    throw "Failed to list GoogleTest cases from $resolvedExecutable (exit code $LASTEXITCODE)."
}

$suites = @(
    $listOutput |
        ForEach-Object { $_.Trim() } |
        Where-Object { $_ -match '^\S+\.$' } |
        ForEach-Object { $_.TrimEnd('.') }
)
if ($suites.Count -eq 0) {
    throw "No GoogleTest suites found in $resolvedExecutable."
}

Write-Host "Running $($suites.Count) GoogleTest suites from $resolvedExecutable in isolated processes..."

$workingDirectory = Split-Path -Parent $resolvedExecutable
$exitCode = 0
Push-Location -LiteralPath $workingDirectory
try {
    foreach ($suite in $suites) {
        $safeName = $suite -replace '[^A-Za-z0-9_.-]', '_'
        $xmlPath = Join-Path $resolvedResultsDirectory "results-$safeName.xml"
        Write-Host "=== $suite ==="
        & $resolvedExecutable "--gtest_filter=$suite.*" --gtest_brief=1 "--gtest_output=xml:$xmlPath"
        if ($LASTEXITCODE -ne 0) {
            $exitCode = $LASTEXITCODE
        }
    }
}
finally {
    Pop-Location
}

exit $exitCode
