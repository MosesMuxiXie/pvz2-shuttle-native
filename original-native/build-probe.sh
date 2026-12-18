#!/usr/bin/env bash
# Run from MSYS2 CLANG64 with the packages pinned by runtime/win/x64/msys2-clang64.txt.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
out="${SHUTTLE_BUILD_DIR:-$here/build}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
cd "$out"
upstream=9e78183476ededd1f14e5ae83b96f906c4d1052f
scarlet=f5c2fa84d52f75744739c3ad8edef79217f5a42c

fetch() {
    local url="$1" dest="$2" digest="$3"
    if ! echo "$digest  $dest" | sha256sum --check --status; then
        curl -fL --retry 3 "$url" -o "$dest.part"
        echo "$digest  $dest.part" | sha256sum --check --status
        mv "$dest.part" "$dest"
    fi
}
fetch "https://codeload.github.com/oenderg/Reflourished-Darwin/tar.gz/$upstream" upstream.tgz 26a6a183585d81cc55f82bba1aabacf855ba4046f165074b7c84c26ee9a17800
fetch "https://codeload.github.com/scarletnx/ScarletNX/tar.gz/$scarlet" scarlet.tgz 8665421a3e8cc2c3794e1934d820047c6b62332865e6d95abfa3006d4aa460c9
# Always restore pristine sources before applying the pinned patch. Generated files stay in build/.
tar xzf upstream.tgz
tar xzf scarlet.tgz
r="$out/Reflourished-Darwin-$upstream/runtime"
s="$out/ScarletNX-$scarlet"
(cd "$r/.." && patch --batch --forward -p1 < "$here/shuttle-bionic.patch")
(cd "$s" && patch --batch --forward -p1 < "$r/win/x64/scarletnx/scarletnx.patch")
# The probe and the release host share the exact same recompiler ABI.
(cd "$s" && patch --batch --forward -p1 < "$here/scarletnx-aot.patch")
(cd "$s" && patch --batch --forward -p1 < "$here/scarletnx-readonly-jit-cache.patch")
(cd "$s" && patch --batch --forward -p1 < "$here/scarletnx-portable-x64.patch")
(cd "$s" && patch --batch --forward -p1 < "$here/scarletnx-descriptor-coverage.patch")
(cd "$s" && patch --batch --forward -p1 < "$here/scarletnx-unit-diagnostics.patch")
(cd "$s" && patch --batch --forward -p1 < "$here/scarletnx-post-init.patch")
(cd "$s" && patch --batch --forward -p1 < "$here/scarletnx-portable-runtime.patch")
(cd "$s" && patch --batch --forward -p1 < "$here/scarletnx-jump-table-coverage.patch")
cmake -S "$s" -B "$s/build/lib" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
    -DSNX_PORTABLE_AOT_TARGET=ON \
    -DSNX_TOOLS_ONLY=ON -DBUILD_TESTING=OFF -DSNX_BUILD_TESTING=OFF \
    -DSNX_BUILD_NX=OFF -DSNX_BUILD_GUI=OFF -DSNX_BUILD_ANDROID=OFF \
    -DSNX_BUILD_3DS=OFF -DSNX_BUILD_VITA=OFF -DSNX_BUILD_AGB=OFF -DSNX_BUILD_GNUABI=OFF "$@"
cmake --build "$s/build/lib" --target scarletnx-recompiler --parallel 6
bash "$r/win/fetch-zlib.sh" "$out/zlib"
cp "$here/probe.c" "$r/win/x64/x64-starttest.c"
LDX=-lwinmm bash "$r/win/x64/build-x64.sh" "$r" "$s" "$out/zlib" "$out/bin" starttest
cp "$out/bin/rfl-x64-starttest.exe" "$out/bin/shuttle-probe.exe"
