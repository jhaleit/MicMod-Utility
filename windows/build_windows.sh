#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="${1:-1.0.0}"
mkdir -p "$ROOT_DIR/build" "$ROOT_DIR/release"

windres -I "$ROOT_DIR/windows" "$ROOT_DIR/windows/app.rc" -O coff -o "$ROOT_DIR/build/app.res"
gcc -Wall -Wextra -O2 -mwindows -static-libgcc -I"$ROOT_DIR/core" -I"$ROOT_DIR/windows" \
  "$ROOT_DIR"/core/*.c "$ROOT_DIR"/windows/*.c "$ROOT_DIR/build/app.res" \
  -lcomctl32 -lcomdlg32 -lhid -lsetupapi -lwinhttp -lshell32 -lole32 -luuid -lgdi32 -luser32 \
  -o "$ROOT_DIR/build/MicModUtility.exe"

ZIP_NAME="MicMod-Utility-v${VERSION}-Windows-x64.zip"
rm -f "$ROOT_DIR/release/$ZIP_NAME"
python3 -c '
import sys, zipfile
with zipfile.ZipFile(sys.argv[1], "w", zipfile.ZIP_DEFLATED) as zf:
    zf.write(sys.argv[2], arcname="MicModUtility.exe")
    zf.write(sys.argv[3], arcname="README.md")
    zf.write(sys.argv[4], arcname="LICENSE")
' "$ROOT_DIR/release/$ZIP_NAME" "$ROOT_DIR/build/MicModUtility.exe" "$ROOT_DIR/README.md" "$ROOT_DIR/LICENSE"
echo "Built release/$ZIP_NAME"
