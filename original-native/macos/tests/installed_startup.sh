#!/usr/bin/env bash
# Run only in a fresh CI account. Never start the game against a player's saves.
set -euo pipefail
test "${GITHUB_ACTIONS:-}" = true
app='/Applications/PvZ 2 SHUTTLE.app'
data="$HOME/Library/Application Support/PvZ2SHUTTLE-OriginalNative"
test ! -e "$data"
codesign --verify --deep --strict "$app"
test "$(lipo -archs "$app/Contents/MacOS/ShuttleNative")" = "$(uname -m)"
scratch="$(mktemp -d "$RUNNER_TEMP/shuttle-startup.XXXXXXXX")"
clang -fobjc-arc -framework AppKit "$(dirname "$0")/window_pixels.m" -o "$scratch/check-window"
cd "$scratch"
if [[ "$(/usr/libexec/PlistBuddy -c 'Print :ShuttlePublicBuild' "$app/Contents/Info.plist")" = true ]]; then
    # Both packages use these same pinned inputs. Only the two data files are imported.
    url='https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r5'
    curl -fsSL --retry 3 "$url/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-arm64.pkg" -o inputs.pkg
    echo 'e7398d0e86fb891d39393ec7b6c536df6995760a783a8dc68cb44b433a4ccbf7  inputs.pkg' | shasum -a 256 -c
    pkgutil --expand-full inputs.pkg unpacked
    inputs="$data/game-inputs-26.10.1"
    mkdir -p "$inputs"
    cp unpacked/Payload/*.app/Contents/Resources/*.{apk,obb} "$inputs/"
fi

# Automate the Play click in a disposable copy. The installed host is unchanged.
cp -R "$app" Test.app
page=Test.app/Contents/Resources/Launcher.html
chmod u+w "$page"
sed -i '' "s/inputsReady = data.ready;/inputsReady = data.ready; if (inputsReady) setTimeout(() => element('play').click(), 300);/" "$page"
codesign --force --sign - Test.app
ulimit -c 0
passes=(cold warm)
if [[ "$(uname -m)" = x86_64 ]]; then passes+=(warm2 warm3); fi
for pass in "${passes[@]}"; do
    echo "Checking $pass startup on $(uname -m)"
    log="$pass.log"
    Test.app/Contents/MacOS/ShuttleNative >"$log" 2>&1 &
    pid=$!
    trap 'kill "$pid" 2>/dev/null || true' EXIT
    budget=450
    if [[ "$pass" != cold ]]; then budget=60; fi
    for ((step=0; step<budget; ++step)); do
        sleep 3
        kill -0 "$pid" 2>/dev/null || break
        if grep -q 'egl: swap #3,' "$log"; then break; fi
        if grep -Eq 'display startup failed|translation failed' "$log"; then break; fi
    done
    grep -E 'first frame|egl: swap|display startup|translation failed' "$log" || true
    if ! kill -0 "$pid" 2>/dev/null || ! grep -q 'shuttle: first frame presented' "$log" ||
       ! grep -q 'egl: swap #3, actual surface 1280x720' "$log"; then
        tail -30 "$log"
        exit 1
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
    # Require visible content in the compositor as well as a guest-side event.
    window_id="$(./check-window "$pid")"
    for attempt in 1 2 3; do
        screencapture -x -o -l "$window_id" window.png
        if ./check-window; then break; fi
        if [[ "$attempt" = 3 ]]; then exit 1; fi
        sleep 12
    done
    echo "$pass reached the first-run form with visible window content"
    kill "$pid"
    wait "$pid" || true
    trap - EXIT
done
