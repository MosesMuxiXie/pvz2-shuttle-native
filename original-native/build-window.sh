#!/usr/bin/env bash
# Build after build-probe.sh in the same CLANG64 environment.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
cd "${SHUTTLE_BUILD_DIR:-$here/build}"
r="$(pwd)/Reflourished-Darwin-9e78183476ededd1f14e5ae83b96f906c4d1052f/runtime"
s="$(pwd)/ScarletNX-f5c2fa84d52f75744739c3ad8edef79217f5a42c"
python "$here/apply-window-overlays.py" "$r/.."
for name in shuttle-platform.inc shuttle-form.inc shuttle-locale.inc consent-host.h; do
    target="$r/src/translation-layer-next/$name"
    if ! cmp -s "$here/$name" "$target"; then
        cp "$here/$name" "$target"
        touch "$r/src/translation-layer-next/husk-tl-pvz2.c"
    fi
done
cp "$here/consent-host.c" "$r/win/x64/consent-host.c"
cp "$here/consent-host.h" "$r/win/x64/consent-host.h"
cp "$here/window.c" "$r/win/x64/shuttle-window.c"
cp "$here/battle-keys.h" "$r/win/x64/battle-keys.h"
cp "$here/windows-icon.h" "$r/win/x64/windows-icon.h"
bash "$here/build-webp.sh" "$(pwd)" x64 clang
clang -std=gnu11 -O2 -Wall -Wextra -Werror -include "$r/win/compat/win-compat.h" \
    -I"$r/src/translation-layer" -I"$(pwd)/libwebp-1.6.0/src" \
    -c "$here/windows-icon.c" -o "$(pwd)/bin/windows-icon.o"
# Retain the upstream compiler/link flags and link only the game driver and platform services.
sed -e 's|\$X/x64-starttest.c|$X/shuttle-window.c $X/consent-host.c $N/husk-tl-pvz2.c $N/husk-tl-pvz2-picker.c $N/husk-tl-opensles.c $H/husk-tl-audio-win.c $H/husk-tl-cdn-win.c $H/husk-tl-pvz2-level-win.c $T/husk-tl-sound.c $H/../tools/vendor/zstd/zstddeclib.c|' \
    -e 's|rfl-x64-starttest.exe|shuttle-window.exe|' "$r/win/x64/build-x64.sh" > build-window-local.sh
bash "$here/build-textures.sh"
LDX="$(pwd)/bin/astc-decode.o $(pwd)/bin/shuttle-astc.o $(pwd)/bin/windows-icon.o $(pwd)/webp-x64/libwebpdecoder.a -lcrypt32 -lgdi32 -lwinmm -lole32 -luuid -lwinhttp -lshell32 -lcomdlg32" \
    bash build-window-local.sh "$r" "$s" "$(pwd)/zlib" "$(pwd)/bin" starttest
