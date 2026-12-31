#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEST_DIR="$HOME/Library/Application Support/Blackmagic Design/DaVinci Resolve/Fusion/Templates/Edit/Generators"

mkdir -p "$DEST_DIR"
cp "$SCRIPT_DIR/Retro Rotary Counter.setting" \
   "$SCRIPT_DIR/Retro Rotary Clock.setting" \
   "$SCRIPT_DIR/Retro Rotary Date.setting" \
   "$DEST_DIR/"

echo "Installed Retro Rotary generators into:"
echo "  $DEST_DIR"
echo "Open DaVinci Resolve -> Edit -> Effects -> Toolbox -> Generators -> Fusion Generators."
