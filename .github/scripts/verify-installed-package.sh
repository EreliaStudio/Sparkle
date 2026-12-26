#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
work_root="$(mktemp -d "${TMPDIR:-/tmp}/sparkle-package-check.XXXXXX")"
trap 'rm -rf "$work_root"' EXIT

vcpkg_root="${VCPKG_ROOT:-${VCPKG_INSTALLATION_ROOT:-}}"
if [ -z "$vcpkg_root" ]; then
    echo "VCPKG_ROOT or VCPKG_INSTALLATION_ROOT must be set" >&2
    exit 1
fi
triplet="${VCPKG_TARGET_TRIPLET:-x64-linux}"
toolchain="$vcpkg_root/scripts/buildsystems/vcpkg.cmake"
cache="$work_root/vcpkg-cache"

if [ -n "${VCPKG_BINARY_SOURCES:-}" ]; then
    export VCPKG_BINARY_SOURCES="${VCPKG_BINARY_SOURCES};files,$cache,readwrite"
else
    export VCPKG_BINARY_SOURCES="clear;files,$cache,readwrite"
fi

configure_and_install() {
    local name="$1"
    shift
    local build_dir="$work_root/$name-build"
    local install_dir="$work_root/$name-install"
    cmake -S "$root" -B "$build_dir" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$toolchain" \
        -DVCPKG_TARGET_TRIPLET="$triplet" \
        -DCMAKE_INSTALL_PREFIX="$install_dir" \
        -DBUILD_TESTING=OFF \
        "$@"
    cmake --build "$build_dir" --parallel 4
    cmake --install "$build_dir"
}

run_fixture() {
    local fixture="$1"
    local name="$2"
    local install_dir="$3"
    local vcpkg_build="$4"
    local build_dir="$work_root/fixture-$fixture-$name"
    local prefix_path="$install_dir"
    if [ -d "$work_root/$vcpkg_build/vcpkg_installed/$triplet" ]; then
        prefix_path="$prefix_path;$work_root/$vcpkg_build/vcpkg_installed/$triplet"
    fi
    cmake -S "$root/tests/Packaging/$fixture" -B "$build_dir" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_PREFIX_PATH="$prefix_path"
    cmake --build "$build_dir" --parallel 4
    ctest --test-dir "$build_dir" --output-on-failure
}

expect_no_gpu_rejection() {
    local build_dir="$work_root/fixture-negative-no-gpu"
    local log="$work_root/fixture-negative-no-gpu.log"
    if cmake -S "$root/tests/Packaging/GraphicsConsumer" -B "$build_dir" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_PREFIX_PATH="$work_root/no-gpu-install" >"$log" 2>&1; then
        echo "GraphicsConsumer unexpectedly configured against a no-GPU installation" >&2
        exit 1
    fi
    if ! grep -q "missing required component" "$log"; then
        echo "GraphicsConsumer failed without reporting the missing component" >&2
        cat "$log" >&2
        exit 1
    fi
}

configure_and_install no-gpu \
    -DSPARKLE_BUILD_GRAPHICS=OFF \
    -DVCPKG_MANIFEST_NO_DEFAULT_FEATURES=ON
configure_and_install graphics \
    -DSPARKLE_BUILD_GRAPHICS=ON \
    -DSPARKLE_BUILD_TEST_LIBRARY=OFF
configure_and_install test-library \
    -DSPARKLE_BUILD_GRAPHICS=ON \
    -DSPARKLE_BUILD_TEST_LIBRARY=ON

run_fixture CoreConsumer no-gpu "$work_root/no-gpu-install" no-gpu-build
expect_no_gpu_rejection
run_fixture GraphicsConsumer graphics "$work_root/graphics-install" graphics-build
run_fixture TestLibraryConsumer test-library "$work_root/test-library-install" test-library-build
