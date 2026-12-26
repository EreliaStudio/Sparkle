#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
work_root="${TMPDIR:-/tmp}/sparkle-package-check"
vcpkg_root="${VCPKG_ROOT:-${VCPKG_INSTALLATION_ROOT:-}}"
if [ -z "$vcpkg_root" ]; then
    echo "VCPKG_ROOT or VCPKG_INSTALLATION_ROOT must be set" >&2
    exit 1
fi
triplet="${VCPKG_TARGET_TRIPLET:-x64-linux}"
toolchain="$vcpkg_root/scripts/buildsystems/vcpkg.cmake"
cache="$work_root/vcpkg-cache"

rm -rf "$work_root"
mkdir -p "$work_root"
if [ -n "${VCPKG_BINARY_SOURCES:-}" ]; then
    export VCPKG_BINARY_SOURCES="${VCPKG_BINARY_SOURCES};files,$cache,readwrite"
else
    export VCPKG_BINARY_SOURCES="clear;files,$cache,readwrite"
fi

configure_and_install() {
    local build_dir="$1"
    local install_dir="$2"
    shift 2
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
    local install_dir="$2"
    local vcpkg_build="$3"
    local build_dir="$work_root/fixture-$fixture"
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

configure_and_install "$work_root/no-gpu-build" "$work_root/no-gpu-install" \
    -DSPARKLE_BUILD_GRAPHICS=OFF \
    -DVCPKG_MANIFEST_NO_DEFAULT_FEATURES=ON

configure_and_install "$work_root/graphics-build" "$work_root/graphics-test-library-install" \
    -DSPARKLE_BUILD_GRAPHICS=ON \
    -DSPARKLE_BUILD_TEST_LIBRARY=ON

cmake -S "$root" -B "$work_root/graphics-build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$toolchain" \
    -DVCPKG_TARGET_TRIPLET="$triplet" \
    -DCMAKE_INSTALL_PREFIX="$work_root/graphics-install" \
    -DBUILD_TESTING=OFF \
    -DSPARKLE_BUILD_GRAPHICS=ON \
    -DSPARKLE_BUILD_TEST_LIBRARY=OFF
cmake --install "$work_root/graphics-build"

run_fixture CoreConsumer "$work_root/no-gpu-install" no-gpu-build
run_fixture GraphicsConsumer "$work_root/graphics-install" graphics-build
run_fixture TestLibraryConsumer "$work_root/graphics-test-library-install" graphics-build
