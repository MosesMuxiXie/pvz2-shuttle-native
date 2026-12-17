#!/usr/bin/env bash
# Run only in a fresh CI account. Never start the game against a player's saves.
set -euo pipefail
test "${GITHUB_ACTIONS:-}" = true
app="${SHUTTLE_TEST_APP:-/Applications/PvZ 2 SHUTTLE.app}"
data="$HOME/Library/Application Support/PvZ2SHUTTLE-OriginalNative"
test ! -e "$data"
codesign --verify --deep --strict "$app"
test "$(lipo -archs "$app/Contents/MacOS/ShuttleNative")" = "$(uname -m)"
scratch="$(mktemp -d "$RUNNER_TEMP/shuttle-startup.XXXXXXXX")"
clang -fobjc-arc -framework AppKit "$(dirname "$0")/window_pixels.m" -o "$scratch/check-window"
if [[ "$(/usr/libexec/PlistBuddy -c 'Print :ShuttlePublicBuild' "$app/Contents/Info.plist")" = true ]]; then
    mkdir -p "$data/game-inputs-26.10.1"
    cp "$GITHUB_WORKSPACE"/original-native/build/release-inputs/{shuttle.apk,*.obb} "$data/game-inputs-26.10.1/"
elif [[ "$(uname -m)" = x86_64 ]]; then
    # Exercise the <=8 GiB translation profile even on a larger hosted machine.
    export TL_X64_JOBS=2
fi
cd "$scratch"
snapshot() {
    (cd "${1:-$data/translated}" && find . -type f -print | LC_ALL=C sort | while read -r file; do
        shasum -a 256 "$file"
    done)
}
if [[ "${R10_PORTABLE_MODE:-}" = generate ]]; then export SHUTTLE_BUILD_AOT=1; fi
if [[ "${R10_PORTABLE_MODE:-}" = load ]]; then
    cp -R "$RUNNER_TEMP/seed/translated" "$data/"
    snapshot > before.sha256
    test -s before.sha256
    export TL_X64_CACHE_ONLY=1
fi

# Test builds run directly from the installed bundle with the native Play path.
# Other branches have no test hook. Automate only a disposable copy there.
if [[ "$GITHUB_REF_NAME" = codex/r10-intel-stub-flush && "${R10_CANDIDATE:-0}" != 1 ]]; then
    export SHUTTLE_TEST_AUTOPLAY=1
else
    installed="$app"
    host="$installed/Contents/MacOS/ShuttleNative"
    if LC_ALL=C grep -aEq 'SHUTTLE test: launcher view mounted|SHUTTLE_TEST_(MODULE_RX|UNITS_RX|ANON|SEAL)_FAIL' "$host"; then
        echo 'Release host contains a test hook'
        exit 1
    fi
    shasum -a 256 "$host" "$installed/Contents/Resources/Launcher.html" > installed.sha256
    echo "Release host verified without test hooks. Installed size in KiB:"
    du -sk "$installed"
    cp -R "$app" Test.app
    app="$PWD/Test.app"
    page="$app/Contents/Resources/Launcher.html"
    chmod u+w "$page"
    grep -Fq 'inputsReady = data.ready;' "$page"
    sed -i '' "s/inputsReady = data.ready;/inputsReady = data.ready; if (inputsReady) setTimeout(() => window.webkit.messageHandlers.launcher.postMessage({action:'play', high:false, fps:30}), 300);/" "$page"
    grep -Fq "if (inputsReady) setTimeout(() => window.webkit.messageHandlers.launcher.postMessage({action:'play', high:false, fps:30}), 300);" "$page" || {
        echo 'The disposable launcher did not receive the Play automation.'
        exit 1
    }
    codesign --force --sign - "$app"
    codesign --verify --deep --strict "$app"
    echo 'Only the disposable copy clicks Play. Installed files are unchanged.'
fi
if [[ "${R10_PORTABLE_MODE:-}" = signed ]]; then
    aot="$app/Contents/Resources/aot"
    snapshot "$aot" > before.sha256
    test -s before.sha256
    test ! -e "$data/translated"
    unset TL_X64_CACHE_ONLY SHUTTLE_AOT_DIR SHUTTLE_AOT_STRICT
fi
ulimit -c 0
passes=(cold warm)
if [[ "$(uname -m)" = x86_64 ]]; then passes+=(warm2 warm3); fi
if [[ "${R10_PORTABLE_MODE:-}" = load || "${R10_PORTABLE_MODE:-}" = signed ]]; then passes=(cold warm); fi
if [[ "${R10_ARENA_CHECKS:-}" = 1 ]]; then passes+=(module units combined); fi
for pass in "${passes[@]}"; do
    unset SHUTTLE_TEST_MODULE_RX_FAIL SHUTTLE_TEST_UNITS_RX_FAIL
    case "$pass" in
        module) export SHUTTLE_TEST_MODULE_RX_FAIL=1 ;;
        units) export SHUTTLE_TEST_UNITS_RX_FAIL=1 ;;
        combined) export SHUTTLE_TEST_MODULE_RX_FAIL=1 SHUTTLE_TEST_UNITS_RX_FAIL=1 ;;
    esac
    echo "Checking $pass startup on $(uname -m)"
    log="$HOME/Library/Logs/PvZ2SHUTTLE-OriginalNative/shuttle-startup.log"
    if [[ "$pass" != cold ]]; then cp "$log" prior.log; fi
    "$app/Contents/MacOS/ShuttleNative" >"$pass-bootstrap.log" 2>&1 &
    pid=$!
    trap 'kill "$pid" 2>/dev/null || true' EXIT
    budget=450
    if [[ "${R10_PORTABLE_MODE:-}" = load || "${R10_PORTABLE_MODE:-}" = signed ]]; then budget=80; fi
    if [[ "$pass" != cold ]]; then budget=60; fi
    for ((step=0; step<budget; ++step)); do
        sleep 3
        kill -0 "$pid" 2>/dev/null || break
        [[ -s "$log" ]] || continue
        if grep -Fq 'stage=04-launcher status=inputs-ready' "$log" &&
           ! grep -Fq 'stage=04-launcher status=play-accepted' "$log" && (( step >= 5 )); then
            echo 'The disposable launcher did not deliver the automated Play action.'
            tail -n 30 "$log"
            exit 1
        fi
        if [[ "$pass" != cold ]] && cmp -s "$log" prior.log; then continue; fi
        if grep -Eq 'egl: swap #3,|SHUTTLE fatal|startup failed|translation failed' "$log"; then break; fi
    done
    grep -E 'first frame|egl: display|egl: swap|display startup|translation failed' "$log" || true
    if ! kill -0 "$pid" 2>/dev/null || ! grep -q 'shuttle: first frame presented' "$log" ||
       ! grep -q 'egl: swap #3, actual surface 1280x720' "$log"; then
        tail -n 30 "$pass-bootstrap.log" "$log" || true
        exit 1
    fi
    grep -Fq 'stage=04-launcher status=play-accepted' "$log"
    grep -m1 'release=original-native-26.11.1-r10 .*build=261214' "$log"
    grep -m1 "architecture=$(uname -m)" "$log"
    grep -m1 'SHUTTLE diagnostics-2 session started' "$log"
    grep -Em1 'environment=processors:[0-9]+ active_processors:[0-9]+ page_size:[0-9]+ physical_memory_mib:[0-9]+' "$log"
    grep -Em1 'environment=disk_(home|application_data|application_bundle|temporary) free_mib=[0-9]+' "$log"
    grep -Em1 'stage=02-environment status=ok duration_ms=[0-9]+' "$log"
    grep -Em1 'stage=03-inputs status=(ready|missing) duration_ms=[0-9]+' "$log"
    grep -Em1 'stage=07-memory-runtime status=ok duration_ms=[0-9]+' "$log"
    grep -Em1 'stage=14-first-frame status=ok elapsed_ms=[0-9]+' "$log"
    if [[ "$(uname -m)" = arm64 ]]; then
        grep -Em1 '^stage=08-translation-runtime status=not-applicable elapsed_ms=[0-9]+ detail=native_arm64$' "$log" || {
            echo 'Missing native ARM64 translation diagnostic'
            grep -F 'stage=08-translation-runtime ' "$log" || true
            exit 1
        }
    fi
    if [[ "$pass" != cold ]]; then cmp prior.log "${log%.log}.previous.log"; fi
    if [[ "$(uname -m)" = x86_64 ]]; then
        grep -m1 'SHUTTLE translation settings:' "$log"
        if [[ "${TL_X64_JOBS:-}" = 2 ]]; then grep -m1 'optimization=0 jobs=2' "$log"; fi
        grep -m1 'Intel core after ctor=40 .*status=valid' "$log"
        grep -m1 'Intel core after ctor=254 .*status=valid' "$log"
        grep -m1 'libczProject.so JNI_OnLoad -> 65542' "$log"
        grep -m1 'Intel module arena' "$log"
        grep -m1 'AOT host stubs=65535/65535 jump helpers=2/2' "$log"
        if [[ -n "${R10_PORTABLE_MODE:-}" ]]; then
            mode=cache-only
            if [[ "$R10_PORTABLE_MODE" = generate ]]; then mode=build; fi
            grep -Em1 "AOT post-init mode=$mode status=ok changed_slots=[1-9][0-9]* lookups=[1-9][0-9]* first_failure=0" "$log"
            grep -Em1 'AOT callback returns=236$' "$log"
            grep -Em1 'AOT offline callbacks=236/236 profile_entries=256/256$' "$log"
        fi
        if [[ "$pass" != cold || "${R10_PORTABLE_MODE:-}" = load ]]; then grep -m1 'loaded cached module' "$log"; fi
        if [[ "${R10_PORTABLE_MODE:-}" = signed ]]; then
            grep -m1 'stage=06-aot status=verified functions=171373' "$log"
            grep -m1 'loaded cached module' "$log"
            if grep -Eq 'preparing development cache|\(compiled\)|x64: translating ' "$log"; then exit 1; fi
        fi
        if [[ "${R10_PORTABLE_MODE:-}" = load || "${R10_PORTABLE_MODE:-}" = signed ]]; then
            grep -m1 'AOT descriptor coverage=' "$log"
            grep -m1 'cache-only mode enabled' "$log"
            grep -Em1 'module ready, [1-9][0-9]+ functions \(cached\)' "$log"
        fi
    fi
    # A deadlocked resource loader can leave a visible progress bar after valid swaps.
    # This fresh account never submits the first-run form.
    for ((step=0; step<60; ++step)); do
        kill -0 "$pid" 2>/dev/null || break
        if grep -Eq 'AGE_GATE_SHOWN|NOTICE_SHOWN' "$log"; then break; fi
        sleep 2
    done
    if ! grep -Em1 'AGE_GATE_SHOWN|NOTICE_SHOWN' "$log"; then
        tail -20 "$log"
        sample "$pid" 1 -file threads.txt || true
        grep -E 'Thread_|b_mutex|b_sem|b_cond|b_nanosleep' threads.txt | head -60 || true
        exit 1
    fi
    if [[ "$(uname -m)" = x86_64 ]]; then
        grep -Em1 'opensl: audio player .* -> playing' "$log"
    else
        grep -Em1 'aaudio: stream opened' "$log"
    fi
    # Require visible content in the compositor as well as a guest-side event.
    window_id="$(./check-window "$pid")"
    for attempt in 1 2 3; do
        screencapture -x -o -l "$window_id" window.png
        if ./check-window; then break; fi
        if [[ "$attempt" = 3 ]]; then exit 1; fi
        sleep 12
    done
    if [[ "$pass" = module || "$pass" = combined ]]; then
        grep -m1 'Intel module: anonymous code RX, rodata R' "$log"
    fi
    if [[ "$pass" = units || "$pass" = combined ]]; then
        grep -m1 'Intel units: sealed first code pages RX' "$log"
    fi
    echo "$pass reached the first-run form with visible window content"
    ps -o rss= -p "$pid" | awk -v pass="$pass" '{print "process sample pass=" pass " rss_kib=" $1}'
    if [[ -n "${R10_PORTABLE_MODE:-}" && "$pass" = cold ]]; then
        for ((i=0; i<61; ++i)); do
            sleep 5
            if ! kill -0 "$pid" 2>/dev/null || grep -Eiq 'undefined instruction|cache-only mode: required|SHUTTLE fatal|AOT-003|MEM-002|CRASH: signal=' "$log"; then
                echo "Observation failed after $((5 * (i+1))) s"
                grep -Ei 'undefined instruction|AOT-003|MEM-002|CRASH:|guest_pc|guest_lr|cache-only mode: required|SHUTTLE fatal|egl: swap #|Intel units:|code changed at' "$log" | tail -28 || true
                exit 1
            fi
        done
    fi
    if grep -Eiq 'undefined instruction|cache-only mode: required|SHUTTLE fatal|AOT-003|MEM-002|CRASH: signal=' "$log"; then exit 1; fi
    if [[ "${TL_PVZ2_CDN:-}" = offline ]]; then
        grep -Fm1 'CDN fallback (forced offline)' "$log"
        if grep -E 'CDN live |CDN cache updated|CDN fallback ' "$log" | grep -Fv 'CDN fallback (forced offline)'; then
            echo 'Unexpected CDN access in offline mode'
            exit 1
        fi
    fi
    awk 'NF { n=0; next } ++n > 1 { exit 1 }' "$log"
    kill "$pid"
    wait "$pid" || true
    trap - EXIT
    if [[ "${R10_PORTABLE_MODE:-}" = load ]]; then
        snapshot > after.sha256
        cmp before.sha256 after.sha256
    elif [[ "${R10_PORTABLE_MODE:-}" = signed ]]; then
        snapshot "$aot" > after.sha256
        cmp before.sha256 after.sha256
        test ! -e "$data/translated"
        codesign --verify --deep --strict "$app"
        echo "Signed installed AOT unchanged after $pass"
    fi
done
if [[ -f installed.sha256 ]]; then
    shasum -a 256 -c installed.sha256
    codesign --verify --deep --strict "$installed"
fi
