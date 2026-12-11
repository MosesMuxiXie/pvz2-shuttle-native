#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

if [[ $# -gt 1 ]]; then
    echo "Usage: bash $0 [path-to-ScarletNX-source]" >&2
    exit 1
fi

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d "${TMPDIR:-/tmp}/shuttle-intel.XXXXXXXX")"
trap 'rm -rf "$out"' EXIT

if [[ $# == 1 ]]; then
    source_dir="$1"
else
    # The fixed ScarletNX source and archive digest used by build-probe.sh for these fixtures.
    revision=f5c2fa84d52f75744739c3ad8edef79217f5a42c
    digest=8665421a3e8cc2c3794e1934d820047c6b62332865e6d95abfa3006d4aa460c9
    curl --fail --silent --show-error --location --retry 3 \
        "https://codeload.github.com/scarletnx/ScarletNX/tar.gz/$revision" -o "$out/scarlet.tgz"
    (cd "$out" && printf '%s  scarlet.tgz\n' "$digest" | shasum -a 256 --check)
    source_dir="$out/ScarletNX-$revision"
    tar -xzf "$out/scarlet.tgz" -C "$out" \
        "ScarletNX-$revision/src/common/cpu/aarch64/cpu.h" \
        "ScarletNX-$revision/src/common/runtime/interface.h" \
        "ScarletNX-$revision/src/common/utilities/bits.h"
fi

# Retarget the emitted leaf IR and drop the redundant GEP flag for older LLVM parsers.
for name in code_000.ll module.ll; do
    sed -e '/^target datalayout = /d' -e '/^target triple = /d' \
        -e 's/define dllexport ptr /define ptr /' -e 's/ "probe-stack"="snx_stack_probe"//' \
        -e 's/getelementptr inbounds nuw /getelementptr inbounds /g' \
        "$here/fixtures/intel-translation/$name" > "$out/$name"
done

clang=(xcrun --sdk macosx clang -target x86_64-apple-macos14.0 -O2)
"${clang[@]}" -Wno-override-module -dynamiclib "$out/code_000.ll" "$out/module.ll" \
    -Wl,-exported_symbol,_snx_lib_module -Wl,-install_name,@rpath/translated.dylib \
    -o "$out/translated.dylib"
"${clang[@]}" -Wall -Wextra -Werror -I "$source_dir/src" "$here/test_intel_translation.c" -o "$out/intel-probe"
for file in "$out/intel-probe" "$out/translated.dylib"; do
    test "$(lipo -archs "$file")" = x86_64
    codesign --force --sign - "$file"
done
printf 'Darwin host architecture: %s\n' "$(uname -m)"
/usr/bin/arch -x86_64 "$out/intel-probe" "$out/translated.dylib"
