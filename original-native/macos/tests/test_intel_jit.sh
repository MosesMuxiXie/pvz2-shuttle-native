#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

if [[ $# -gt 1 ]]; then
    echo "Usage: bash $0 [path-to-pinned-ScarletNX-tarball]" >&2
    exit 2
fi
if [[ $(uname -s) != Darwin || $(uname -m) != x86_64 ]]; then
    echo "Run this test on an x86_64 macOS runner." >&2
    exit 2
fi

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d "${TMPDIR:-/tmp}/shuttle-intel-jit.XXXXXXXX")"
trap 'rm -rf "$out"' EXIT

revision=f5c2fa84d52f75744739c3ad8edef79217f5a42c
digest=8665421a3e8cc2c3794e1934d820047c6b62332865e6d95abfa3006d4aa460c9
if [[ $# == 1 ]]; then
    cp "$1" "$out/scarlet.tgz"
else
    curl --fail --silent --show-error --location --retry 3 \
        "https://codeload.github.com/scarletnx/ScarletNX/tar.gz/$revision" -o "$out/scarlet.tgz"
fi
(cd "$out" && printf '%s  scarlet.tgz\n' "$digest" | shasum -a 256 --check)
tar -xzf "$out/scarlet.tgz" -C "$out"
source_dir="$out/ScarletNX-$revision"
(cd "$source_dir" && patch -f -p1 < "$here/../scarletnx-intel-jit.patch")

llvm_config="${SNX_LLVM_CONFIG:-llvm-config}"
llvm_config="$(command -v "$llvm_config")"
llvm_bin="$("$llvm_config" --bindir)"
sdk="$(xcrun --sdk macosx --show-sdk-path)"

cat > "$out/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.25)
project(ShuttleIntelJitTest LANGUAGES C CXX)
add_subdirectory("${SCARLET_SOURCE}" scarlet)
add_executable(intel-jit-smoke "${SMOKE_SOURCE}")
target_include_directories(intel-jit-smoke PRIVATE "${SCARLET_SOURCE}/src")
target_compile_options(intel-jit-smoke PRIVATE -Wall -Wextra -Werror)
target_link_libraries(intel-jit-smoke PRIVATE snx_llvm)
set_target_properties(intel-jit-smoke PROPERTIES LINKER_LANGUAGE CXX)
CMAKE

cmake -S "$out" -B "$out/build" \
    -DCMAKE_C_COMPILER="$llvm_bin/clang" -DCMAKE_CXX_COMPILER="$llvm_bin/clang++" \
    -DCMAKE_OSX_ARCHITECTURES=x86_64 -DCMAKE_OSX_SYSROOT="$sdk" -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0 \
    -DSNX_LLVM_CONFIG="$llvm_config" -DSNX_BUILD_TESTING=OFF -DSNX_DEPLOY=OFF -DSNX_TOOLS_ONLY=ON \
    -DSNX_BUILD_GUI=OFF -DSNX_BUILD_NX=OFF -DSNX_BUILD_GNUABI=OFF -DSNX_BUILD_ANDROID=OFF \
    -DSNX_BUILD_AGB=OFF -DSNX_BUILD_3DS=OFF -DSNX_BUILD_VITA=OFF \
    -DSCARLET_SOURCE="$source_dir" -DSMOKE_SOURCE="$here/test_intel_jit.c"
cmake --build "$out/build" --target intel-jit-smoke --parallel 4
test "$(lipo -archs "$out/build/intel-jit-smoke")" = x86_64
"$out/build/intel-jit-smoke"
