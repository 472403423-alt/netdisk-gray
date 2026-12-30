#!/bin/bash
# Compile and test the local architecture. No login items are installed.
set -euo pipefail
cd "$(dirname "$0")"
out="$PWD/../build/macos"
mkdir -p "$out"
temp=$(mktemp -d "$out/.build.XXXXXXXX")
trap 'rm -rf "$temp"' EXIT
app="$temp/网盘中性灰.app"
helper="$app/Contents/Helpers/NetdiskGrayLauncher"
flags=(-swift-version 5 -target "$(uname -m)-apple-macosx13.0" -module-cache-path "$out/modules")

swiftc "${flags[@]}" app/Geometry.swift app/Tests.swift -o "$temp/geometry"
"$temp/geometry"
swiftc "${flags[@]}" -parse-as-library -D TESTING launcher/Launcher.swift launcher/Tests.swift -o "$temp/lifecycle"
"$temp/lifecycle"

mkdir -p "$app/Contents/Helpers" "$app/Contents/MacOS" "$app/Contents/Resources"
cp app/Info.plist "$app/Contents/Info.plist"
plutil -lint "$app/Contents/Info.plist"
swiftc "${flags[@]}" app/Icon.swift -o "$temp/icon"
"$temp/icon" "$app/Contents/Resources/CloudGray.icns"
swiftc "${flags[@]}" -O app/Geometry.swift app/main.swift -o "$app/Contents/MacOS/NetdiskGray"

swiftc "${flags[@]}" -parse-as-library -O launcher/Launcher.swift -o "$helper"
codesign --force -s - -i studio.4t.netdisk-gray-launch "$helper"
codesign --verify --strict "$helper"
codesign --force --sign - "$app"
codesign --verify --strict --deep "$app"
if [[ -e "$out/网盘中性灰.app" ]]; then
    mv "$out/网盘中性灰.app" "$temp/previous.app"
fi
mv "$app" "$out/"
echo "构建通过，输出在 build/macos。"
