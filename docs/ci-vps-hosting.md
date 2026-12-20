# CI pipeline and VPS hosting

`.github/workflows/ci.yml` is the Sparkle CI pipeline for the `v0.1.6` branch. It is deliberately linear:

1. `Static checks` runs the pinned `clang-format` check, `git diff --check` and Python syntax validation.
2. `Build` runs a Windows matrix that produces Debug and Release artifacts both with and without tests:
   - `sparkle-Debug-OFF`
   - `sparkle-Debug-ON`
   - `sparkle-Release-OFF`
   - `sparkle-Release-ON`
3. `Unit tests / Release` downloads the Release-with-tests artifact, verifies its CTest inventory and runs the Core and Graphics suites, including the benchmarks.
4. `Coverage / Release` runs only after `Unit tests / Release` succeeds and publishes the LLVM coverage report.
5. `Vcpkg packages` builds and validates the `erelia-sparkle` overlay port and populates the vcpkg binary package cache.
6. `Export to VPS` runs only for validated pushes or manual dispatches on `v0.1.6`. It downloads the validated build artifacts, coverage report and vcpkg packages, then publishes them over SSH.

Pull requests run stages 1-4 and the vcpkg validation job, but never publish to the VPS.

## Published layout

The VPS serves `/srv/sparkle` through nginx:

```text
/srv/sparkle/
  index.html
  latest -> artifacts/<commit>
  artifacts/
    <commit>/
      build-info.json
      sparkle-debug-without-tests.zip
      sparkle-debug-with-tests.zip
      sparkle-release-without-tests.zip
      sparkle-release-with-tests.zip
      coverage/index.html
  vcpkg/
    <abi-hash>.zip
```

Each build zip contains the CMake install tree under `install/`. Builds with tests also contain the exported Release or Debug test bundle at the archive root (`tests/Core`, `tests/Graphics`, `CTestTestfile.cmake`, `build-origin.json`).

## vcpkg binary cache

The packages under `/vcpkg/<abi-hash>.zip` are vcpkg binary-cache entries produced while validating the `erelia-sparkle` overlay port. Consume the VPS as a read-only HTTP binary cache:

```powershell
$env:VCPKG_BINARY_SOURCES = 'clear;http,http://<vps-host>/vcpkg/{sha}.zip,read'
```

The vcpkg `http` provider downloads a package with `GET` using the expanded `{sha}` URL template. nginx serves the files read-only with a long-lived immutable cache header.

## GitHub configuration

The deployment job expects these repository secrets:

- `VPS_HOST`: VPS address.
- `VPS_PORT`: SSH port; defaults to `22` when empty.
- `VPS_USER`: unprivileged deployment user.
- `VPS_SSH_KEY`: private OpenSSH key for that user.
- `VPS_KNOWN_HOSTS`: pinned SSH host key line for the VPS.
- `VPS_ROOT`: remote root directory; defaults to `/srv/sparkle` when empty.
- `VPS_PUBLIC_URL`: optional public base URL used in the generated index page.

No secret may be exposed to pull requests. The workflow only publishes on `refs/heads/v0.1.6`.

## Provisioning the VPS

Run `tools/ci/provision-vps.sh` on the VPS with a path to the CI public key. The script is idempotent and:

- installs nginx and rsync;
- creates the unprivileged `sparkle-ci` account and installs the supplied public key;
- prepares `/srv/sparkle` for that account;
- configures nginx to serve `/srv/sparkle` on port 80 with directory listings and zip content types for `/vcpkg/`.

The deployment account owns `/srv/sparkle`; publishing uses `rsync --chmod` so nginx can read every published file.
