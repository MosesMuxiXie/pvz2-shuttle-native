#!/usr/bin/env bash
# Build a static WebP decoder for Windows. No system or Store codec is needed.
set -euo pipefail
build="$1"
arch="$2"
cc="$3"
source="$build/libwebp-1.6.0"
archive="$source.tar.gz"
sha256=e4ab7009bf0629fd11982d4c2aa83964cf244cffba7347ecd39019a9e38c4564
if ! echo "$sha256  $archive" | sha256sum --check --status; then
    curl -fL --retry 3 https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-1.6.0.tar.gz -o "$archive.part"
    echo "$sha256  $archive.part" | sha256sum --check --status
    mv -f "$archive.part" "$archive"
fi
if [[ ! -f "$source/CMakeLists.txt" ]]; then tar xzf "$archive" -C "$build"; fi
out="$build/webp-$arch"
cmake -S "$source" -B "$out" -G Ninja -DCMAKE_C_COMPILER="$cc" -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_SHARED_LIBS=OFF -DWEBP_ENABLE_SIMD=OFF -DWEBP_USE_THREAD=OFF \
    -DWEBP_BUILD_ANIM_UTILS=OFF -DWEBP_BUILD_CWEBP=OFF -DWEBP_BUILD_DWEBP=OFF -DWEBP_BUILD_GIF2WEBP=OFF \
    -DWEBP_BUILD_IMG2WEBP=OFF -DWEBP_BUILD_VWEBP=OFF -DWEBP_BUILD_WEBPINFO=OFF \
    -DWEBP_BUILD_LIBWEBPMUX=OFF -DWEBP_BUILD_WEBPMUX=OFF -DWEBP_BUILD_EXTRAS=OFF
cmake --build "$out" --target webpdecoder
