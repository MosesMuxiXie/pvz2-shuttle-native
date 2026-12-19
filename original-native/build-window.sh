#!/usr/bin/env bash
# Build after build-probe.sh in the same CLANG64 environment.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
cd "${SHUTTLE_BUILD_DIR:-$here/build}"
r="$(pwd)/Reflourished-Darwin-9e78183476ededd1f14e5ae83b96f906c4d1052f/runtime"
s="$(pwd)/ScarletNX-f5c2fa84d52f75744739c3ad8edef79217f5a42c"
if ! grep -q '^SNX_PORTABLE_AOT_TARGET:BOOL=ON$' "$s/build/lib/CMakeCache.txt"; then
    echo "Build the recompiler with build-probe.sh and SNX_PORTABLE_AOT_TARGET=ON first." >&2
    exit 1
fi
python "$here/apply-window-overlays.py" "$r/.."
python "$here/prepare_content.py" "$r/src/translation-layer-next"
python "$here/aot_indirect_targets.py" --apk "${SHUTTLE_APK:-$PWD/shuttle.apk}" --out "$PWD"
if ! cmp -s shuttle-indirect.h "$r/win/x64/shuttle-indirect.h"; then
    cp shuttle-indirect.h "$r/win/x64/"
    touch "$r/win/x64/husk-tl-x64.c"
fi
same_file() {
    PYTHONUTF8=1 python - "$1" "$2" <<'PY'
from pathlib import Path
import sys
sys.exit(0 if Path(sys.argv[1]).read_bytes() == Path(sys.argv[2]).read_bytes() else 1)
PY
}
for name in shuttle-platform.inc shuttle-form.inc shuttle-locale.inc consent-host.h; do
    target="$r/src/translation-layer-next/$name"
    if [[ ! -f "$target" ]] || ! same_file "$here/$name" "$target"; then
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
# Keep paths in __FILE__ relative and isolate host objects from the debug probe.
SHUTTLE_SOURCE_ROOT="$r"
if command -v cygpath >/dev/null; then SHUTTLE_SOURCE_ROOT="$(cygpath -m "$r")"; fi
export SHUTTLE_SOURCE_ROOT
sed -e 's|\$X/x64-starttest.c|$X/shuttle-window.c $X/consent-host.c $N/husk-tl-pvz2.c $N/husk-tl-pvz2-picker.c $N/husk-tl-opensles.c $H/husk-tl-audio-win.c $H/husk-tl-cdn-win.c $H/husk-tl-pvz2-level-win.c $T/husk-tl-sound.c $H/../tools/vendor/zstd/zstddeclib.c|' \
    -e 's|OBJ="$OUT/obj"|OBJ="$OUT/obj-window"|' \
    -e 's|-std=gnu11 -g -O1|-std=gnu11 -ffile-prefix-map=$SHUTTLE_SOURCE_ROOT=runtime -O1|' \
    -e 's|rfl-x64-starttest.exe|shuttle-window.exe|' "$r/win/x64/build-x64.sh" > build-window-local.sh
bash "$here/build-textures.sh"
python "$here/aot_contract.py" Windows-x64 --header "$(pwd)/bin/aot-format.h"
clang -std=gnu11 -O2 -Wall -Wextra -Werror -I"$(pwd)/bin" -c "$here/shuttle-aot.c" -o "$(pwd)/bin/shuttle-aot.o"
clang -std=gnu11 -O2 -Wall -Wextra -Werror -D_WIN32_WINNT=0x0A00 -c "$here/shuttle-session.c" -o "$(pwd)/bin/shuttle-session.o"
LDX="$(pwd)/bin/shuttle-session.o $(pwd)/bin/shuttle-aot.o $(pwd)/bin/astc-decode.o $(pwd)/bin/shuttle-astc.o $(pwd)/bin/windows-icon.o $(pwd)/webp-x64/libwebpdecoder.a -l:libcrypto.a -lbcrypt -lcrypt32 -ladvapi32 -lgdi32 -lwinmm -lole32 -luuid -lwinhttp -lshell32 -lcomdlg32 -lpsapi" \
    bash build-window-local.sh "$r" "$s" "$(pwd)/zlib" "$(pwd)/bin" starttest
llvm-strip --strip-debug "$(pwd)/bin/shuttle-window.exe"
