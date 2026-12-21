# CI pipeline and VPS hosting

`.github/workflows/ci.yml` is the Sparkle CI pipeline for the `v0.1.6` branch. It is organised in stages:

1. `Static Analysis`:
   - `Clang format` checks the pinned formatting rules and Python helper syntax.
   - `Impact analysis` uses `dorny/paths-filter` and GitHub Actions expressions to decide which test and packaging jobs are needed (`Core`, `Gpu`, `Application`, `Widget`, `Engine`, vcpkg packages). Production changes propagate through the layer dependency DAG; test-only filters select only the owning suite (`tests/Core` selects Core, each Graphics test selects its layer, and `tests/SparkleTestLibrary/tests` selects Application). Shared graphical fixtures, resources and TestLibrary sources select the affected graphical jobs. The Graphics test ownership filters live in `.github/workflows/ci.yml` and must be updated with the owning suite when a test file moves or is added. It is the single place to extend with additional static checks such as `clang-tidy`.
2. `Build` has two independent groups:
   - Vcpkg package build: `Vcpkg package / simulation / Debug`, `Vcpkg package / simulation / Release`, `Vcpkg package / graphics / Debug` and `Vcpkg package / graphics / Release` build one variant and one configuration each through the `erelia-sparkle` overlay port with vcpkg (`x64-windows-static`, clang-cl, static CRT, sccache launcher), export the matching vcpkg package and populate the vcpkg binary cache. The Debug and Release jobs run in parallel and are selected only by production or build changes; test-only changes skip them. The exported packages and cache archives are uploaded only for `v0.1.6` pushes and manual dispatches; pull requests skip those uploads. There is no separate standard build: each package job compiles its single configuration once.
   - Test build: `Test Release` and `Test Release Graphics` build the Release test bundles with LLVM source-based coverage instrumentation. Tests are never built in Debug.
3. `Test` runs one job per layer test target, in parallel, after the matching Test build:
   - `Core` (fast, memory-safety, stress and repetition tests), `Core Benchmarks` (all benchmarks except the physics motion suite) and `Engine Physics Benchmarks` (`PhysicsMotionBenchmark`, an Engine physics suite that runs through the simulation Core test bundle), plus `Gpu`, `Application` (with the native clipboard suite), `Widget` and `Engine`. Each job restores the matching test bundle, runs only its layer's tests (including golden image checks) when `Impact analysis` selected them, publishes its JUnit evidence (`test-results-<layer>`), and merges its raw LLVM profiles with `llvm-profdata merge` before uploading `coverage-profiles-<layer>`.
4. `Coverage / Release` runs only after the selected test jobs pass. It downloads the matching instrumented test bundles and indexed profiles, merges the profiles, and generates the HTML report without rebuilding or re-running tests.
5. `Packaging` runs after coverage and the Vcpkg package build group:
   - `Deploy VPS` publishes the validated coverage report, exported vcpkg packages and vcpkg binary cache over SSH. It requires a successful package build, so commits that only change tests skip deployment and leave the previously published artifacts in place.

Pull requests run the pipeline but never publish to the VPS. Pushes only publish from `refs/heads/v0.1.6`; manual dispatches publish the selected ref for maintainers.

## Published layout

The VPS is currently addressed by its IP address because the public hostname is not yet available. nginx serves `/srv/sparkle`:

```text
/srv/sparkle/
  index.html
  latest -> artifacts/<commit>
  artifacts/
    <commit>/
      build-info.json
      coverage/index.html
  vcpkg/
    <abi-hash>.zip
    exports/
      erelia-sparkle-debug.zip
      erelia-sparkle-debug-graphics.zip
      erelia-sparkle-release.zip
      erelia-sparkle-release-graphics.zip
```

Each commit directory contains `build-info.json` and the HTML coverage report. The libraries, headers and CMake configs are published as the vcpkg export archives under `/vcpkg/exports/`. Test binaries are built and executed only in the Release test jobs and are not published.

## vcpkg binary cache

The packages under `/vcpkg/<abi-hash>.zip` are vcpkg binary-cache entries produced for the four package variants. Consume the VPS as a read-only HTTP binary cache:

```powershell
$env:VCPKG_BINARY_SOURCES = 'clear;http,http://<vps-ip>/vcpkg/{sha}.zip,read'
```

The vcpkg `http` provider downloads a package with `GET` using the expanded `{sha}` URL template. nginx serves the files read-only with a long-lived immutable cache header. Standalone `vcpkg export` archives are also available under `/vcpkg/exports/`.

## GitHub configuration

The deployment job expects these repository secrets:

- `VPS_HOST`: VPS address (currently the server IP, not a hostname).
- `VPS_PORT`: SSH port; defaults to `22` when empty.
- `VPS_USER`: unprivileged deployment user.
- `VPS_SSH_KEY`: private OpenSSH key for that user.
- `VPS_KNOWN_HOSTS`: pinned SSH host key line for the VPS.
- `VPS_ROOT`: remote root directory; defaults to `/srv/sparkle` when empty.
- `VPS_PUBLIC_URL`: optional public base URL used in the generated index page.

No secret may be exposed to pull requests. Pushes only publish from `refs/heads/v0.1.6`; manual dispatches publish the selected ref.

## Provisioning the VPS

Run `tools/ci/provision-vps.sh` on the VPS with a path to the CI public key. The script is idempotent and:

- installs nginx and rsync;
- creates the unprivileged `sparkle-ci` account and installs the supplied public key;
- prepares `/srv/sparkle` for that account;
- configures nginx to serve `/srv/sparkle` on port 80 with directory listings and zip content types for `/vcpkg/`.

The deployment account owns `/srv/sparkle`; publishing uses `rsync --chmod` so nginx can read every published file.
