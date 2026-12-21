[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Core', 'Graphics')][string]$Suite,
    [ValidateSet('All', 'core', 'core-benchmarks', 'engine-physics-benchmarks', 'application', 'gpu', 'widget', 'engine')][string]$Layer = 'All',
    [string]$BuildDirectory = 'build/standard-test',
    [string]$ResultsDirectory = 'build/test-results',
    [string]$CoverageDirectory = 'build/coverage-profiles'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repo = (Resolve-Path "$PSScriptRoot/../..").Path
$build = if ([System.IO.Path]::IsPathRooted($BuildDirectory)) {
    $BuildDirectory
}
else {
    Join-Path $repo $BuildDirectory
}
$results = if ([System.IO.Path]::IsPathRooted($ResultsDirectory)) {
    $ResultsDirectory
}
else {
    Join-Path $repo $ResultsDirectory
}
$coverageRoot = if ([System.IO.Path]::IsPathRooted($CoverageDirectory)) {
    $CoverageDirectory
}
else {
    Join-Path $repo $CoverageDirectory
}
$coreLayers = @('core', 'core-benchmarks', 'engine-physics-benchmarks')
$graphicsLayers = @('application', 'gpu', 'widget', 'engine')
if ($Layer -ne 'All') {
    if ($Suite -eq 'Core' -and $Layer -notin $coreLayers) {
        throw "Layer $Layer is not valid for the Core suite."
    }
    if ($Suite -eq 'Graphics' -and $Layer -notin $graphicsLayers) {
        throw "Layer $Layer is not valid for the Graphics suite."
    }
}
$coverageGroup = if ($Layer -ne 'All') { $Layer.ToLower() } else { $Suite.ToLower() }
$coverage = Join-Path $coverageRoot $coverageGroup
New-Item -ItemType Directory -Force -Path $results | Out-Null
New-Item -ItemType Directory -Force -Path $coverage | Out-Null

$failures = [System.Collections.Generic.List[string]]::new()
function Invoke-TestCommand([string]$Label, [string]$Program, [string[]]$Arguments) {
    Write-Host "=== $Label ==="
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) {
        $failures.Add("$Label (exit $LASTEXITCODE)")
    }
}

function Merge-CoverageProfiles([string]$Directory, [string]$Group) {
    $profiles = @(Get-ChildItem -LiteralPath $Directory -File -Filter '*.profraw' -ErrorAction SilentlyContinue)
    if ($profiles.Count -eq 0) {
        return
    }
    $llvmProfdata = Get-Command llvm-profdata -ErrorAction SilentlyContinue
    if ($null -eq $llvmProfdata) {
        throw 'Required command llvm-profdata was not found in PATH.'
    }
    $mergedPath = Join-Path $Directory "$Group.profdata"
    $temporaryPath = Join-Path (Split-Path -Parent $Directory) "$Group.profdata.tmp"
    Remove-Item -LiteralPath $mergedPath, $temporaryPath -Force -ErrorAction SilentlyContinue
    & $llvmProfdata.Source merge -sparse $Directory "-o=$temporaryPath"
    if ($LASTEXITCODE -ne 0) {
        throw "llvm-profdata merge failed with exit code $LASTEXITCODE."
    }
    foreach ($profile in $profiles) {
        Remove-Item -LiteralPath $profile.FullName -Force
    }
    Move-Item -LiteralPath $temporaryPath -Destination $mergedPath
    Write-Host "Merged $($profiles.Count) raw profile(s) into $mergedPath"
}

$previousProfilePattern = $env:LLVM_PROFILE_FILE
try {
    $env:LLVM_PROFILE_FILE = Join-Path $coverage 'sparkle-%p-%m.profraw'

    if ($Suite -eq 'Core') {
        $core = Join-Path $build 'tests/Core'
        $selectedLayers = if ($Layer -eq 'All') { @('core', 'core-benchmarks', 'engine-physics-benchmarks') } else { @($Layer) }
        if ('core' -in $selectedLayers) {
            Invoke-TestCommand 'Core fast tests' ctest @(
                '--test-dir', $core, '-L', '^Fast$',
                '--output-on-failure', '--no-tests=error', '--timeout', '120',
                '--parallel', '2', '--output-junit', (Join-Path $results 'core-fast.xml')
            )
            Invoke-TestCommand 'Core memory-safety tests' ctest @(
                '--test-dir', $core, '-LE', '^(Fast|Golden|Benchmark|Performance|Stress)$',
                '--output-on-failure', '--no-tests=error', '--timeout', '120',
                '--parallel', '1', '--output-junit', (Join-Path $results 'core-memory-safety.xml')
            )
            Invoke-TestCommand 'Core stress tests' ctest @(
                '--test-dir', $core, '-L', '^Stress$',
                '--verbose', '--output-on-failure', '--no-tests=error', '--timeout', '120',
                '--parallel', '1', '--output-junit', (Join-Path $results 'core-stress.xml')
            )
            Invoke-TestCommand 'Core concurrency repetitions' ctest @(
                '--test-dir', $core, '-L', '^RepeatConcurrency$',
                '--repeat', 'until-fail:20', '--output-on-failure', '--no-tests=error', '--timeout', '120'
            )
            Invoke-TestCommand 'Core randomized repetitions' ctest @(
                '--test-dir', $core, '-L', '^RepeatRandomized$',
                '--repeat', 'until-fail:5', '--output-on-failure', '--no-tests=error', '--timeout', '120'
            )
        }
        if ('core-benchmarks' -in $selectedLayers) {
            Invoke-TestCommand 'Core benchmarks' ctest @(
                '--test-dir', $core, '-L', '^Benchmark$', '-E', 'PhysicsMotionBenchmark\.',
                '--verbose', '--output-on-failure', '--no-tests=error', '--timeout', '120',
                '--parallel', '1', '--output-junit', (Join-Path $results 'core-benchmark.xml')
            )
        }
        if ('engine-physics-benchmarks' -in $selectedLayers) {
            Invoke-TestCommand 'Engine physics benchmarks' ctest @(
                '--test-dir', $core, '-L', '^Benchmark$', '-R', 'PhysicsMotionBenchmark\.',
                '--verbose', '--output-on-failure', '--no-tests=error', '--timeout', '120',
                '--parallel', '1', '--output-junit', (Join-Path $results 'engine-physics-benchmark.xml')
            )
        }
    }
    else {
        $graphics = Join-Path $build 'tests/Graphics'
        $selectedLayers = if ($Layer -eq 'All') { @('application', 'gpu', 'widget', 'engine') } else { @($Layer) }
        if ('application' -in $selectedLayers) {
            Invoke-TestCommand 'Graphics Application and Native tests' ctest @(
                '--test-dir', $graphics, '-R', '^Graphics\.(Application|Native|TestLibrary)\.',
                '--output-on-failure', '--no-tests=error', '--timeout', '120',
                '--parallel', '1', '--output-junit', (Join-Path $results 'graphics-application.xml')
            )
        }
        if ('gpu' -in $selectedLayers) {
            Invoke-TestCommand 'Graphics Gpu tests' ctest @(
                '--test-dir', $graphics, '-R', '^Graphics\.Gpu\.',
                '--output-on-failure', '--no-tests=error', '--timeout', '120',
                '--parallel', '1', '--output-junit', (Join-Path $results 'graphics-gpu.xml')
            )
        }
        if ('widget' -in $selectedLayers) {
            Invoke-TestCommand 'Graphics Widget tests' ctest @(
                '--test-dir', $graphics, '-R', '^Graphics\.Widget\.',
                '--output-on-failure', '--no-tests=error', '--timeout', '120',
                '--parallel', '1', '--output-junit', (Join-Path $results 'graphics-widget.xml')
            )
        }
        if ('engine' -in $selectedLayers) {
            $engineExecutables = @(
                'SparkleEngineLightingTestSuite.exe',
                'SparkleEngineShadowMapTestSuite.exe',
                'SparkleRenderingTestSuite.exe',
                'SparkleModel3DRenderingTestSuite.exe',
                'SparkleVoxelRenderingTestSuite.exe',
                'SparkleEngineRuntimeTestSuite.exe',
                'SparkleEngineWidgetTestSuite.exe'
            )
            foreach ($engineExecutable in $engineExecutables) {
                $suiteName = [System.IO.Path]::GetFileNameWithoutExtension($engineExecutable)
                Write-Host "=== Graphics Engine tests: $suiteName (isolated per GTest suite) ==="
                & "$PSScriptRoot/run-gtest-suites.ps1" `
                    -Executable (Join-Path $graphics $engineExecutable) `
                    -ResultsDirectory (Join-Path (Join-Path $results 'graphics-engine') $suiteName)
                if ($LASTEXITCODE -ne 0) {
                    $failures.Add("Graphics Engine tests: $suiteName (exit $LASTEXITCODE)")
                }
            }
        }
    }
}
finally {
    if ($null -eq $previousProfilePattern) {
        Remove-Item Env:\LLVM_PROFILE_FILE -ErrorAction SilentlyContinue
    }
    else {
        $env:LLVM_PROFILE_FILE = $previousProfilePattern
    }
}

Merge-CoverageProfiles -Directory $coverage -Group $coverageGroup

if ($failures.Count -gt 0) {
    throw "$Suite test failures: $($failures -join ', ')"
}
Write-Host "All $Suite tests passed. Coverage profiles: $coverage"
