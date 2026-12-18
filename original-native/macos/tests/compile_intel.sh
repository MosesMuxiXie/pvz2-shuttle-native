#!/usr/bin/env bash
# Producer / independent cache-only verifier. Never install the app or enter the game loop.
set -euo pipefail
test "$GITHUB_ACTIONS" = true
test "$(uname -m)" = x86_64
cd "$(dirname "$0")/../.."
work="$RUNNER_TEMP/seed"
inputs="$PWD/build/release-inputs"
app="$work/Probe.app"
data="$work/data"
mkdir -p "$data/sdcard/Android/obb/com.ea.game.pvz2_shu"
ln "$inputs/main.460.com.ea.game.pvz2_shu.obb" "$data/sdcard/Android/obb/com.ea.game.pvz2_shu/"
export TL_X64_CACHE_ONLY=0 SHUTTLE_BUILD_AOT=1
case "$1" in
    generate)
        mkdir -p "$work"
        cp -R "$RUNNER_TEMP/intel-expanded/Payload/PvZ 2 SHUTTLE.app" "$app"
        ;;
    verify)
        mv "$work/translated" "$data/translated"
        export TL_X64_CACHE_ONLY=1 SHUTTLE_BUILD_AOT=0
        shasum -a 256 "$data"/translated/*/{*.intel-macos.objs,library-jit.cache} > "$RUNNER_TEMP/cache.before"
        ;;
    *) exit 2 ;;
esac
codesign --verify --deep --strict "$app"
log="$RUNNER_TEMP/compile.log"
if ! "$app/Contents/MacOS/ShuttleNative" "$inputs/shuttle.apk" "$data" >"$log" 2>&1; then
    grep -Ei 'failed|AOT-|error|fault' "$log" | tail -25
    exit 1
fi
if grep -Eqi 'undefined instruction|AOT-00[123]|guest.fault|SHUTTLE fatal|MEM-002' "$log"; then exit 1; fi
grep -F 'Intel AOT build-only initialization complete' "$log"
grep 'AOT indirect mode=' "$log"
if [[ "$1" = generate ]]; then
    mkdir -p "$work/translated"
    cache=("$data"/translated/r10-460.11-*)
    test "${#cache[@]}" = 1
    target="$work/translated/$(basename "${cache[0]}")"
    mkdir "$target"
    cp "${cache[0]}"/*.intel-macos.objs "${cache[0]}"/library-jit.cache "$target/"
    tar cf "$RUNNER_TEMP/r10-intel.tar" -C "$RUNNER_TEMP" seed/Probe.app seed/translated
else
    shasum -a 256 -c "$RUNNER_TEMP/cache.before"
    grep -F 'AOT indirect mode=cache-only' "$log"
    grep -F 'loaded cached module' "$log"
    if grep -Eq '\(compiled\)|x64: translating ' "$log"; then exit 1; fi
    grep -E 'AOT |Intel core after ctor=|loaded cached module|cache-only mode enabled|module ready,|libczProject.so JNI_OnLoad' "$log" > "$RUNNER_TEMP/evidence.txt"
fi
