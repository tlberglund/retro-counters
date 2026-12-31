#!/usr/bin/env bash
set -euo pipefail

BUNDLE_PATH="${1:-build/NixieTube.ofx.bundle}"
DEST_DIR="/Library/OFX/Plugins"

if [[ ! -d "$BUNDLE_PATH" ]]; then
    echo "Error: Bundle not found at '$BUNDLE_PATH'. Build first with: cmake --build build" >&2
    exit 1
fi

mkdir -p "$DEST_DIR" 2>/dev/null || true
if [[ -w "$DEST_DIR" ]]; then
    rm -rf "$DEST_DIR/NixieTube.ofx.bundle"
    cp -R "$BUNDLE_PATH" "$DEST_DIR/"
else
    echo "Installing to $DEST_DIR requires elevated privileges..."
    sudo rm -rf "$DEST_DIR/NixieTube.ofx.bundle"
    sudo cp -R "$BUNDLE_PATH" "$DEST_DIR/"
fi

echo "Installed $DEST_DIR/NixieTube.ofx.bundle"
