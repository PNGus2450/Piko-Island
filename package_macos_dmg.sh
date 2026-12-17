#!/bin/bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
APP_PATH="$ROOT_DIR/build/PikoIsland.app"
STAGE_DIR="$ROOT_DIR/build/dmg_stage"
DMG_OUT="$ROOT_DIR/build/PikoIsland-4.0.0-macOS.dmg"

if [ ! -d "$APP_PATH" ]; then
    echo "Error: $APP_PATH not found. Run ./build_macos.sh first."
    exit 1
fi

rm -rf "$STAGE_DIR" "$DMG_OUT"
mkdir -p "$STAGE_DIR"

ditto "$APP_PATH" "$STAGE_DIR/PikoIsland.app"
ln -s /Applications "$STAGE_DIR/Applications"

hdiutil create \
    -volname "Piko Island" \
    -srcfolder "$STAGE_DIR" \
    -ov \
    -format UDZO \
    "$DMG_OUT"

rm -rf "$STAGE_DIR"
echo "Created DMG: $DMG_OUT"
