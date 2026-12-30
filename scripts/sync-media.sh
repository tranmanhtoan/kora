#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$ROOT/media/icons" "$ROOT/media/installer"

cp "$ROOT/assets/icons/noza.svg" \
   "$ROOT/assets/icons/noza-symbolic.svg" \
   "$ROOT/assets/icons/noza.ico" \
   "$ROOT/assets/icons/noza.icns" \
   "$ROOT/assets/brand/wordmark.svg" \
   "$ROOT/assets/brand/wordmark-dark.svg" \
   "$ROOT/assets/brand/cat-hello.svg" \
   "$ROOT/assets/brand/cat-asleep.svg" \
   "$ROOT/media/icons/"

cp "$ROOT/packaging/windows/header.bmp" \
   "$ROOT/packaging/windows/wizard.bmp" \
   "$ROOT/media/installer/"

echo "Synced runtime icons and installer artwork into media/."
