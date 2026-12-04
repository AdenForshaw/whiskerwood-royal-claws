#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MOD_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
DIST_DIR="$MOD_ROOT/Dist/RoyalClaws"
GAME_MOD_DIR="$HOME/Library/Application Support/Epic/Whiskerwood/Saved/mods/RoyalClaws"

# Re-generate & validate all .txt / .json payloads first
python3 "$SCRIPT_DIR/generate_mod_data.py"

mkdir -p "$GAME_MOD_DIR"
cp "$DIST_DIR/RoyalClaws.uplugin" "$GAME_MOD_DIR/"
cp "$DIST_DIR/"*.txt "$GAME_MOD_DIR/"

if [[ $# -ge 1 ]]; then
    PAK_SRC="$1"
    if [[ ! -f "$PAK_SRC" ]]; then
        echo "Error: .pak file not found at: $PAK_SRC" >&2
        exit 1
    fi
    cp "$PAK_SRC" "$GAME_MOD_DIR/RoyalClaws.pak"
    echo "Copied and renamed $(basename "$PAK_SRC") -> $GAME_MOD_DIR/RoyalClaws.pak"
fi

echo "Staged RoyalClaws mod files in: $GAME_MOD_DIR"
ls -lh "$GAME_MOD_DIR"
