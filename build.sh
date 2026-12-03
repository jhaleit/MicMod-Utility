#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
VERSION="${1:-1.0.0}"
STAGE_DIR="$(mktemp -d /tmp/micmod_build.XXXXXX)"
trap 'rm -rf "$STAGE_DIR"' EXIT

APP_DIR="$STAGE_DIR/MicMod Utility.app"
mkdir -p "$APP_DIR/Contents/MacOS" "$APP_DIR/Contents/Resources"
cp "$ROOT_DIR/assets/Info.plist" "$APP_DIR/Contents/Info.plist"
cp "$ROOT_DIR/assets/AppIcon.icns" "$APP_DIR/Contents/Resources/AppIcon.icns"

CFLAGS=(-Wall -Wextra -O2 -fobjc-arc -mmacosx-version-min=12.0 -I"$ROOT_DIR/core")
FRAMEWORKS=(-framework Cocoa -framework IOKit -framework Security -framework IOUSBHost -framework UniformTypeIdentifiers)

clang -arch arm64 "${CFLAGS[@]}" "$ROOT_DIR"/core/*.c "$ROOT_DIR"/macos/*.c "$ROOT_DIR"/macos/*.m "${FRAMEWORKS[@]}" -o "$STAGE_DIR/arm64_bin"
clang -arch x86_64 "${CFLAGS[@]}" "$ROOT_DIR"/core/*.c "$ROOT_DIR"/macos/*.m "$ROOT_DIR"/macos/*.c "${FRAMEWORKS[@]}" -o "$STAGE_DIR/x86_64_bin"
lipo -create "$STAGE_DIR/arm64_bin" "$STAGE_DIR/x86_64_bin" -output "$APP_DIR/Contents/MacOS/MicModUtility"

xattr -cr "$APP_DIR"
codesign --force --sign - "$APP_DIR"
codesign --verify --deep --strict --verbose=2 "$APP_DIR"

mkdir -p "$ROOT_DIR/release" "$ROOT_DIR/build"
ZIP_NAME="MicMod-Utility-v${VERSION}-macOS-universal.zip"
rm -f "$ROOT_DIR/release/$ZIP_NAME"
ditto -ck --norsrc --keepParent "$APP_DIR" "$ROOT_DIR/release/$ZIP_NAME"
(cd "$ROOT_DIR/release" && shasum -a 256 "$ZIP_NAME" > SHA256SUMS.txt)

rm -rf "$ROOT_DIR/build/MicMod Utility.app"
ditto --norsrc "$APP_DIR" "$ROOT_DIR/build/MicMod Utility.app"
echo "Built release/$ZIP_NAME"
