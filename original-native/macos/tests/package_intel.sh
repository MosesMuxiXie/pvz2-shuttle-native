#!/usr/bin/env bash
# Build and install the public Intel package on a clean macOS CI runner.
set -euo pipefail
test "$(uname -m)" = x86_64
test -n "${RUNNER_TEMP:?use a clean macOS runner for the installation check}"
cd "$(dirname "$0")/../.."
app='/Applications/PvZ 2 SHUTTLE.app'
test ! -e "$app"
mkdir -p build/macos-toolchain
zip=electron-v38.0.0-darwin-x64.zip
if [[ ! -f build/macos-toolchain/$zip ]]; then
    curl -fLsS --retry 3 "https://github.com/electron/electron/releases/download/v38.0.0/$zip" \
        -o "build/macos-toolchain/$zip"
fi
python3 -m macos.package --public --arch x86_64
root="$(mktemp -d "$RUNNER_TEMP/shuttle-pkg.XXXXXXXX")"
ditto -x -k build/installer/PvZ2SHUTTLE-OriginalNative-26.11.1-macOS-x86_64.zip "$root"
components="$RUNNER_TEMP/shuttle-intel-components.plist"
receipt=org.pvz2shuttle.originalnative.installer
pkg=build/installer/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg
pkgbuild --analyze --root "$root" "$components"
/usr/libexec/PlistBuddy -c 'Set :0:BundleIsRelocatable false' "$components"
pkgbuild --root "$root" --component-plist "$components" --install-location /Applications \
    --identifier "$receipt" --version "26.11.1.${GITHUB_RUN_NUMBER:-0}" "$pkg"
sudo installer -pkg "$pkg" -target /
pkgutil --pkg-info "$receipt"
/usr/libexec/PlistBuddy -c 'Print :LSMinimumSystemVersion' "$app/Contents/Info.plist"
diff -qr "$root/PvZ 2 SHUTTLE.app" "$app"
codesign --verify --deep --strict "$app"
for bin in "$app/Contents/MacOS/ShuttleNative" "$app"/Contents/Frameworks/*.dylib; do
    test "$(lipo -archs "$bin")" = x86_64
    otool -L "$bin"
    if otool -L "$bin" | tail -n +2 | grep -E '/(usr/local|opt/homebrew|Users|private/tmp)/'; then
        echo "Non-portable library reference in $bin" >&2
        exit 1
    fi
done
shasum -a 256 "$pkg"
