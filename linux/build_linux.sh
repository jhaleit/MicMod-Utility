#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="${1:-1.0.0}"
STAGE_DIR="$ROOT_DIR/build/linux_pkg"
rm -rf "$STAGE_DIR"
mkdir -p "$STAGE_DIR" "$ROOT_DIR/release"

CFLAGS=(-Wall -Wextra -O2 -I"$ROOT_DIR/core" -I"$ROOT_DIR/linux")
# shellcheck disable=SC2046
gcc "${CFLAGS[@]}" $(pkg-config --cflags gtk+-3.0 libcurl) \
  "$ROOT_DIR"/core/*.c "$ROOT_DIR"/linux/*.c \
  $(pkg-config --libs gtk+-3.0 libcurl) -lpthread -lm \
  -o "$STAGE_DIR/micmod-utility"

cp "$STAGE_DIR/micmod-utility" "$ROOT_DIR/build/micmod-utility"
cp "$ROOT_DIR/linux/99-micmod-dm40.rules" "$STAGE_DIR/"
cp "$ROOT_DIR/linux/micmod-utility.desktop" "$STAGE_DIR/"
cp "$ROOT_DIR/README.md" "$STAGE_DIR/"
cp "$ROOT_DIR/LICENSE" "$STAGE_DIR/"

TAR_NAME="MicMod-Utility-v${VERSION}-Linux-x86_64.tar.gz"
rm -f "$ROOT_DIR/release/$TAR_NAME"
tar -C "$STAGE_DIR" -czf "$ROOT_DIR/release/$TAR_NAME" .
echo "Built release/$TAR_NAME"
