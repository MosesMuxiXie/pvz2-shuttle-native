#!/usr/bin/env bash
# Build the Windows ARM64 host with llvm-mingw from the verified SHUTTLE build inputs.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
build="$(cd "${SHUTTLE_BUILD_DIR:-$here/build}" && pwd)"
root="$build/Reflourished-Darwin-9e78183476ededd1f14e5ae83b96f906c4d1052f"
H="$root/runtime/win"
T="$root/runtime/src/translation-layer"
N="$root/runtime/src/translation-layer-next"
out="$build/win-arm64"
tool="${LLVM_MINGW:-$out/llvm-mingw-20261020-ucrt-x86_64}/bin"
cc="$tool/aarch64-w64-mingw32-clang"
cxx="$tool/aarch64-w64-mingw32-clang++"
obj="$out/obj"
mkdir -p "$obj"
python "$here/apply-window-overlays.py" "$root"
cp "$here"/shuttle-{platform,form,locale}.inc "$here/consent-host.h" "$N/"
decoder="$build/texture2ddecoder-1.0.6/src/Texture2DDecoder"
sources=()
# The upstream source list uses unquoted paths. Read it relative to its runtime directory.
cd "$root/runtime"
H=win; T=src/translation-layer; N=src/translation-layer-next
source win/sources.sh
for source in $WIN_CORE; do sources+=("$source"); done
sources+=("$N/husk-tl-pvz2.c" "$N/husk-tl-pvz2-picker.c" "$N/husk-tl-opensles.c"
          "$H/husk-tl-audio-win.c" "$H/husk-tl-cdn-win.c" "$H/husk-tl-pvz2-level-win.c"
          "$T/husk-tl-sound.c" "tools/vendor/zstd/zstddeclib.c" "$here/window.c" "$here/consent-host.c")
flags=(-std=gnu11 -O1 -D_GNU_SOURCE -DTL_WINDOWS=1 -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00
       -include win/compat/win-compat.h -Iwin/compat "-I$T" "-I$N" -Itools "-I$build/zlib/include")
objects=()
for source in "${sources[@]}"; do
    object="$obj/$(basename "$source").o"
    "$cc" "${flags[@]}" -c "$source" -o "$object"
    objects+=("$object")
done
for source in "$decoder/astc.cpp" "$here/shuttle-astc.cpp"; do
    object="$obj/$(basename "$source").o"
    "$cxx" -O2 -std=c++17 "-I$decoder" -c "$source" -o "$object"
    objects+=("$object")
done
for unit in adler32 compress crc32 deflate gzclose gzlib gzread gzwrite infback inffast inflate inftrees trees uncompr zutil; do
    "$cc" -O2 -c "$build/zlib/zlib-1.3.1/$unit.c" -o "$obj/z-$unit.o"
    "$cc" -O2 -DZ_PREFIX -Dz_errmsg=tl_guestz_errmsg -c "$build/zlib/zlib-guest/$unit.c" -o "$obj/guest-z-$unit.o"
    objects+=("$obj/z-$unit.o" "$obj/guest-z-$unit.o")
done
"$cxx" -static -o "$out/shuttle-window.exe" "${objects[@]}" -lcrypt32 -lwinmm -lole32 -luuid -lwinhttp -lshell32 -lcomdlg32 -lpsapi -lws2_32 -lbcrypt -lsynchronization -lpthread
"$cc" -municode -mwindows -O2 "$here/installer/launch.c" -o "$out/ShuttleNative.exe"
