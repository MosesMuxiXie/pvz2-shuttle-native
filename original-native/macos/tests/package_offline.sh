#!/usr/bin/env bash
# Only use the tested application artifact from this run. Import no code from r5.
set -euo pipefail
test "${GITHUB_ACTIONS:-}" = true
arch="$(uname -m)"
app="$RUNNER_TEMP/offline-expanded/Payload/PvZ 2 SHUTTLE.app"
test ! -e "$app"
pkgutil --expand-full "candidate/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-$arch.pkg" expanded
root="$RUNNER_TEMP/offline-root"
mkdir "$root"
cp -R 'expanded/Payload/PvZ 2 SHUTTLE.app' "$root/"
bundle="$root/PvZ 2 SHUTTLE.app"
codesign --verify --deep --strict "$bundle"
plist="$bundle/Contents/Info.plist"
test "$(/usr/libexec/PlistBuddy -c 'Print :ShuttlePublicBuild' "$plist")" = true
test "$(/usr/libexec/PlistBuddy -c 'Print :ShuttleReleaseTag' "$plist")" = original-native-26.11.1-t3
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
bytes="$(stat -f %z "$pkg")"
echo "Offline package bytes=$bytes"
media="$PWD/candidate/media"
mkdir "$media"
if (( bytes >= 2147483648 )); then
    # Keep a single installer and a single signed application. Finder opens
    # the first disk image alongside its .dmgpart volumes, without a join tool.
    source_dir="$RUNNER_TEMP/image-source"
    mount_dir="$RUNNER_TEMP/offline-mounted"
    mkdir "$source_dir" "$mount_dir"
    ln "$pkg" "$source_dir/"
    hdiutil create -srcfolder "$source_dir" -volname 'PvZ 2 SHUTTLE' -format UDRO "$RUNNER_TEMP/offline.dmg"
    hdiutil convert "$RUNNER_TEMP/offline.dmg" -format UDZO -imagekey zlib-level=9 -o "$RUNNER_TEMP/deflated.dmg"
    image="$RUNNER_TEMP/offline.dmg"
    raw="$(stat -f %z "$image")"
    packed="$(stat -f %z "$RUNNER_TEMP/deflated.dmg")"
    echo "Offline image UDRO=$raw UDZO=$packed"
    if (( packed < raw )); then image="$RUNNER_TEMP/deflated.dmg"; fi
    name="$(basename "$pkg" .pkg)"
    hdiutil segment -segmentSize 1800m -o "$media/$name.dmg" "$image"
    test -s "$media/$name.dmg"
    parts=("$media"/*.dmgpart)
    test -s "${parts[0]}"
    hdiutil attach -readonly -nobrowse -mountpoint "$mount_dir" "$media/$name.dmg"
    trap 'hdiutil detach "$mount_dir"' EXIT
    install_pkg="$mount_dir/$(basename "$pkg")"
    cmp "$pkg" "$install_pkg"
else
    ln "$pkg" "$media/"
    install_pkg="$media/$(basename "$pkg")"
fi
for file in "$media"/*; do
    stat -f 'Offline volume %N bytes=%z' "$file"
    test -s "$file"
    test "$(stat -f %z "$file")" -lt 2147483648
done
(cd "$media" && shasum -a 256 ./* > SHA256SUMS.txt && shasum -a 256 -c SHA256SUMS.txt && cat SHA256SUMS.txt)
pkgutil --expand-full "$install_pkg" "$RUNNER_TEMP/offline-expanded"
codesign --verify --deep --strict "$app"
test "$(lipo -archs "$app/Contents/MacOS/ShuttleNative")" = "$arch"
diff -qr "$bundle" "$app"
