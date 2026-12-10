#!/usr/bin/env bash
# Build the x64 CPU decoder used for SHUTTLE ASTC texture uploads.
set -euo pipefail
src="$(cd "$(dirname "$0")" && pwd)"
version=1.0.6
digest=88f04d8951018ac13b8dacd07e57e8adad4a6f1cfe5509646e8a1020346a81ca
archive=astc-source.tgz
if ! echo "$digest  $archive" | sha256sum --check --status 2>/dev/null; then
    curl -fL --retry 3 "https://files.pythonhosted.org/packages/d8/25/603483a6c5f0fcd694732cbb079c83a026aa4ff153278a1f400c2bdf65e7/texture2ddecoder-$version.tar.gz" -o "$archive.part"
    echo "$digest  $archive.part" | sha256sum --check --status
    mv "$archive.part" "$archive"
fi
decoder="texture2ddecoder-$version/src/Texture2DDecoder"
if [[ ! -f bin/astc-decode.o || "$archive" -nt bin/astc-decode.o ]]; then
    tar xzf "$archive"
    mkdir -p bin
    clang++ -O2 -std=c++17 -I"$decoder" -c "$decoder/astc.cpp" -o bin/astc-decode.o
fi
clang++ -O2 -std=c++17 -I"$decoder" -c "$src/shuttle-astc.cpp" -o bin/shuttle-astc.o
