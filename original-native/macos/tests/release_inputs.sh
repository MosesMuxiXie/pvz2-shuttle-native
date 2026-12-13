#!/usr/bin/env bash
set -euo pipefail
test "${GITHUB_ACTIONS:-}" = true
dest="${1:?absolute destination}"
[[ "$dest" = /* ]]
mkdir -p "$dest"
cd "$(mktemp -d "$RUNNER_TEMP/shuttle-inputs.XXXXXXXX")"
url='https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r5'
curl -fsSL --retry 3 "$url/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-arm64.pkg" -o inputs.pkg
echo 'e7398d0e86fb891d39393ec7b6c536df6995760a783a8dc68cb44b433a4ccbf7  inputs.pkg' | shasum -a 256 -c
pkgutil --expand-full inputs.pkg unpacked
cp unpacked/Payload/*.app/Contents/Resources/{shuttle.apk,main.460.com.ea.game.pvz2_shu.obb} "$dest/"
cd "$dest"
shasum -a 256 -c <<'EOF'
003f08210bbe737ffa5315dda2d5b8aed836aa59ebd52ada0dfa5c9dcedc716a  shuttle.apk
93d92e784e9d8e7ff6d006cec1245ca7305a47462efd0ab727b7bf1e3e1496be  main.460.com.ea.game.pvz2_shu.obb
EOF
