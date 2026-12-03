#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="${1:-1.0.0}"
PKG_DIR="$ROOT_DIR/build/win_pkg"
rm -rf "$PKG_DIR"
mkdir -p "$PKG_DIR" "$ROOT_DIR/release"

windres -I "$ROOT_DIR/windows" "$ROOT_DIR/windows/app.rc" -O coff -o "$ROOT_DIR/build/app.res"
gcc -Wall -Wextra -O2 -mwindows -static-libgcc -I"$ROOT_DIR/core" -I"$ROOT_DIR/windows" \
  "$ROOT_DIR"/core/*.c "$ROOT_DIR"/windows/*.c "$ROOT_DIR/build/app.res" \
  -lcomctl32 -lcomdlg32 -lhid -lsetupapi -lwinhttp -lshell32 -lole32 -luuid -lgdi32 -luser32 \
  -o "$ROOT_DIR/build/MicModUtility.exe"

cp "$ROOT_DIR/build/MicModUtility.exe" "$PKG_DIR/"
cp "$ROOT_DIR/README.md" "$PKG_DIR/"
cp "$ROOT_DIR/LICENSE" "$PKG_DIR/"

ZIP_NAME="MicMod-Utility-v${VERSION}-Windows-x64.zip"
rm -f "$ROOT_DIR/release/$ZIP_NAME"
W_PKG="$(cygpath -w "$PKG_DIR")"
W_ZIP="$(cygpath -w "$ROOT_DIR/release/$ZIP_NAME")"
powershell.exe -NoProfile -NonInteractive -Command "Compress-Archive -Path '$W_PKG\\*' -DestinationPath '$W_ZIP' -Force"
echo "Built release/$ZIP_NAME"
