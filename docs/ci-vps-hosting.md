# CI pipeline and VPS hosting

`.github/workflows/ci.yml` is the Sparkle CI pipeline for the `v0.1.6` branch. It is organised in stages:

1. `Static Analysis`:
   - `Clang format` checks the pinned formatting rules and Python helper syntax.
   - `Impact analysis` inspects the changed paths and decides whether Core tests, Graphics tests, or both are needed. It is the single place to extend with additional static checks such as `clang-tidy`.
2. `Build` has two independent groups:
   - Standard build: `Debug`, `Debug Graphics`, `Release`, `Release Graphics` build and publish CMake install artifacts.
   - Test build: `Test Release` and `Test Release Graphics` build the Release test bundles with LLVM source-based coverage instrumentation. Tests are never built in Debug.
3. `Test` runs after the Test build group:
   - `Core` and `Graphics` restore the matching test bundles, run only the groups selected by `Impact analysis`, and publish the raw LLVM coverage profiles produced by those runs.
4. `Coverage / Release` runs only after the selected test jobs pass. It downloads the matching instrumented test bundles and raw profiles, merges the profiles, and generates the HTML report without rebuilding or re-running tests.
5. `Packaging` runs after coverage and the standard build group:
   - `Vcpkg packages` runs the `headless` and `graphics` variants in parallel. Each variant reuses the matching Debug and Release CMake install artifacts from the standard build group inside the overlay port, then exports the vcpkg packages and populates the vcpkg binary cache. The overlay port still supports building from source with the configured compiler launcher when no prebuilt trees are supplied.
   - `Deploy VPS` publishes the validated artifacts, coverage report, exported vcpkg packages and vcpkg binary cache over SSH.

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
      sparkle-debug.zip
      sparkle-debug-graphics.zip
      sparkle-release.zip
      sparkle-release-graphics.zip
      coverage/index.html
  vcpkg/
    <abi-hash>.zip
    exports/
      erelia-sparkle-debug.zip
      erelia-sparkle-debug-graphics.zip
      erelia-sparkle-release.zip
      erelia-sparkle-release-graphics.zip
```

Each build zip contains the CMake install tree under `install/` plus `build-info.json`. Test binaries are built and executed only in the Release test jobs and are not published.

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
