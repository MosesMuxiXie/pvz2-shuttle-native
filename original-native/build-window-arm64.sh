#!/usr/bin/env bash
# Build the Windows ARM64 host with llvm-mingw from the verified SHUTTLE build inputs.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "${SHUTTLE_BUILD_DIR:-$here/build}"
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
cd "$build"
fetch() {
    local url="$1" file="$2" digest="$3"
    if ! echo "$digest  $file" | sha256sum --check --status 2>/dev/null; then
        curl -fL --retry 3 "$url" -o "$file.part"
        echo "$digest  $file.part" | sha256sum --check --status
        mv "$file.part" "$file"
    fi
}
revision=9e78183476ededd1f14e5ae83b96f906c4d1052f
fetch "https://codeload.github.com/oenderg/Reflourished-Darwin/tar.gz/$revision" upstream.tgz 26a6a183585d81cc55f82bba1aabacf855ba4046f165074b7c84c26ee9a17800
if [[ ! -f "$root/runtime/win/sources.sh" ]]; then tar xzf upstream.tgz; fi
fetch https://files.pythonhosted.org/packages/d8/25/603483a6c5f0fcd694732cbb079c83a026aa4ff153278a1f400c2bdf65e7/texture2ddecoder-1.0.6.tar.gz astc-source.tgz 88f04d8951018ac13b8dacd07e57e8adad4a6f1cfe5509646e8a1020346a81ca
if [[ ! -f "$build/texture2ddecoder-1.0.6/src/Texture2DDecoder/astc.cpp" ]]; then tar xzf astc-source.tgz; fi
if [[ ! -x "$cc" && ! -x "$cc.exe" && -z "${LLVM_MINGW:-}" ]]; then
    package=llvm-mingw-20261020-ucrt-x86_64
    fetch "https://github.com/mstorsjo/llvm-mingw/releases/download/20261020/$package.zip" "$out/$package.zip" fd5462b7f5d93b2ff981fcd3f9c7e427e47f3203c64ea91c27bcc444eebd74cd
    unzip -qo "$out/$package.zip" -d "$out"
fi
bash "$root/runtime/win/fetch-zlib.sh" "$build/zlib"
bash "$here/build-webp.sh" "$build" arm64 "$cc.exe"
python "$here/apply-window-overlays.py" "$root"
python "$here/prepare_content.py" "$N"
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
"$cc" -std=gnu11 -O2 -Wall -Wextra -Werror -include win/compat/win-compat.h \
    -I"$T" -I"$build/libwebp-1.6.0/src" \
    -c "$here/windows-icon.c" -o "$obj/windows-icon.o"
objects+=("$obj/windows-icon.o")
for source in "$decoder/astc.cpp" "$here/shuttle-astc.cpp"; do
    object="$obj/$(basename "$source").o"
    "$cxx" -O2 -std=c++17 "-I$decoder" -c "$source" -o "$object"
    objects+=("$object")
done
"$cc" -O2 -D_WIN32_WINNT=0x0A00 -c "$here/shuttle-session.c" -o "$obj/shuttle-session.o"
objects+=("$obj/shuttle-session.o")
"$cc" -O2 -c "$N/yyjson.c" -o "$obj/yyjson.o"
objects+=("$obj/yyjson.o")
for unit in adler32 compress crc32 deflate gzclose gzlib gzread gzwrite infback inffast inflate inftrees trees uncompr zutil; do
    "$cc" -O2 -c "$build/zlib/zlib-1.3.1/$unit.c" -o "$obj/z-$unit.o"
    "$cc" -O2 -DZ_PREFIX -Dz_errmsg=tl_guestz_errmsg -c "$build/zlib/zlib-guest/$unit.c" -o "$obj/guest-z-$unit.o"
    objects+=("$obj/z-$unit.o" "$obj/guest-z-$unit.o")
done
"$cxx" -static -o "$out/shuttle-window.exe" "${objects[@]}" "$build/webp-arm64/libwebpdecoder.a" -lcrypt32 -ladvapi32 -lgdi32 -lwinmm -lole32 -luuid -lwinhttp -lshell32 -lcomdlg32 -lpsapi -lws2_32 -lbcrypt -lsynchronization -lpthread
"$tool/aarch64-w64-mingw32-windres" -I "$here/installer" -i "$here/installer/settings.rc" -O coff -o "$obj/settings-resource.o"
"$cc" -std=c11 -O2 -Wall -Wextra -Werror -municode -mwindows \
    "$here/installer/launch.c" "$here/installer/settings.c" "$obj/settings-resource.o" \
    "$here/installer/saves.c" "$here/save-profile.c" -o "$out/ShuttleNative.exe" \
    -lcomdlg32 -lshell32 -lgdi32
