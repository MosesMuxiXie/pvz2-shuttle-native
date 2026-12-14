#!/usr/bin/env bash
# Only use the tested application artifact from this run. Import no code from r5.
set -euo pipefail
test "${GITHUB_ACTIONS:-}" = true
arch="$(uname -m)"
app='/Applications/PvZ 2 SHUTTLE.app'
test ! -e "$app"
pkgutil --expand-full "candidate/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-$arch.pkg" expanded
root="$RUNNER_TEMP/offline-root"
mkdir "$root"
cp -R 'expanded/Payload/PvZ 2 SHUTTLE.app' "$root/"
bundle="$root/PvZ 2 SHUTTLE.app"
codesign --verify --deep --strict "$bundle"
plist="$bundle/Contents/Info.plist"
test "$(/usr/libexec/PlistBuddy -c 'Print :ShuttlePublicBuild' "$plist")" = true
test "$(/usr/libexec/PlistBuddy -c 'Print :ShuttleReleaseTag' "$plist")" = original-native-26.11.1-r9.2
minimum="$(/usr/libexec/PlistBuddy -c 'Print :LSMinimumSystemVersion' "$plist")"
/usr/libexec/PlistBuddy -c 'Set :ShuttlePublicBuild false' "$plist"
rm "$bundle/Contents/Resources/obb-460.9.delta"
bash original-native/macos/tests/release_inputs.sh "$bundle/Contents/Resources"
codesign --force --sign - "$bundle"
codesign --verify --deep --strict "$bundle"
pkgbuild --analyze --root "$root" components.plist
/usr/libexec/PlistBuddy -c 'Set :0:BundleIsRelocatable false' components.plist
pkg="candidate/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-$arch.pkg"
pkgbuild --min-os-version "$minimum" --compression latest --root "$root" \
    --component-plist components.plist --install-location /Applications \
    --identifier org.pvz2shuttle.originalnative.installer --version "26.11.1.$GITHUB_RUN_NUMBER" "$pkg"
test "$(stat -f %z "$pkg")" -lt 2147483648
shasum -a 256 candidate/*.pkg
sudo installer -pkg "$pkg" -target /
codesign --verify --deep --strict "$app"
test "$(lipo -archs "$app/Contents/MacOS/ShuttleNative")" = "$arch"
diff -qr "$bundle" "$app"
