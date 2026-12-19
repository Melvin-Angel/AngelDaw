#!/usr/bin/env bash
set -euo pipefail

SRC_ROOT="/home/mello/ExpanDrive/Google Drive 2"
DST_ROOT="/home/mello/AngelDaw_Samples"

mkdir -p "$DST_ROOT"

for folder in "Cymatics" "samples" "samples 2026"; do
    if [ -d "$SRC_ROOT/$folder" ]; then
        echo "=== Syncing $folder -> $DST_ROOT/$folder ==="
        rsync -av --ignore-existing --progress "$SRC_ROOT/$folder/" "$DST_ROOT/$folder/"
    fi
done

echo "Done! All Google Drive sample libraries synced to $DST_ROOT"
