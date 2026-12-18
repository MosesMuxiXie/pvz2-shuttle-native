#!/usr/bin/env bash
# Build and inspect the public Intel package on a clean macOS CI runner.
set -euo pipefail
test "$(uname -m)" = x86_64
test -n "${RUNNER_TEMP:?use a clean macOS runner for the installation check}"
cd "$(dirname "$0")/../.."
app="$RUNNER_TEMP/intel-expanded/Payload/PvZ 2 SHUTTLE.app"
test ! -e "$app"
mkdir -p build/macos-toolchain
zip=electron-v38.0.0-darwin-x64.zip
if [[ ! -f build/macos-toolchain/$zip ]]; then
    curl -fLsS --retry 3 "https://github.com/electron/electron/releases/download/v38.0.0/$zip" \
        -o "build/macos-toolchain/$zip"
fi
version=26.11.1
if [[ "${R10_PROBE:-0}" = 1 ]]; then
    python3 -m macos.package --public --arch x86_64 --translation-probe
else
    python3 -m macos.package --public --arch x86_64 --aot "${R10_AOT_DIR:?signed Intel AOT directory required}"
fi
root="$(mktemp -d "$RUNNER_TEMP/shuttle-pkg.XXXXXXXX")"
ditto -x -k "build/installer/PvZ2SHUTTLE-OriginalNative-$version-macOS-x86_64.zip" "$root"
components="$RUNNER_TEMP/shuttle-intel-components.plist"
receipt=org.pvz2shuttle.originalnative.installer
pkg=build/installer/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg
pkgbuild --analyze --root "$root" "$components"
/usr/libexec/PlistBuddy -c 'Set :0:BundleIsRelocatable false' "$components"
minimum="$(/usr/libexec/PlistBuddy -c 'Print :LSMinimumSystemVersion' "$root/PvZ 2 SHUTTLE.app/Contents/Info.plist")"
pkgbuild --min-os-version "$minimum" --compression latest --root "$root" --component-plist "$components" --install-location /Applications \
    --identifier "$receipt" --version "26.11.1.${GITHUB_RUN_NUMBER:-0}" "$pkg"
pkgutil --expand-full "$pkg" "$RUNNER_TEMP/intel-expanded"
/usr/libexec/PlistBuddy -c 'Print :LSMinimumSystemVersion' "$app/Contents/Info.plist"
diff -qr "$root/PvZ 2 SHUTTLE.app" "$app"
codesign --verify --deep --strict "$app"
for bin in "$app/Contents/MacOS/ShuttleNative" "$app"/Contents/Frameworks/*.dylib; do
    test "$(lipo -archs "$bin")" = x86_64
    otool -L "$bin"
    otool -l "$bin" | awk -v binary="$bin" '
        ($1 == "name" || $1 == "path") && $2 ~ /^\// && $2 !~ /^\/(System\/Library|usr\/lib)\// {
            print "Non-portable load command in " binary ": " $0 > "/dev/stderr"
            invalid = 1
        }
        END { exit invalid }
    '
done
stat -f 'package bytes=%z' "$pkg"
shasum -a 256 "$pkg"
