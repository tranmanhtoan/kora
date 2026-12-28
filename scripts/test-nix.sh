#!/usr/bin/env bash
set -eo pipefail

WORKSPACE_DIR="${WORKSPACE_DIR:-/workspace}"
. "${WORKSPACE_DIR}/packaging/common/shell-lib.sh"

zalos_banner
echo "❄️ Testing Nola on Nix / NixOS Container"
zalos_banner

cd "${WORKSPACE_DIR}"

git config --global --add safe.directory "*" || true

mkdir -p ~/.config/nix
cat << 'EOF' > ~/.config/nix/nix.conf
experimental-features = nix-command flakes
substituters = https://cache.nixos.org
trusted-public-keys = cache.nixos.org-1:6NCHdD59X431o0gWypbMrAURkbJ16ZPMQFGspcDShjY=
EOF

echo "==> Validating Nix flake definition (flake.nix)..."
nix flake metadata
nix flake show

echo "==> Building Nola via Nix Flake (nix build .#default)..."
nix build .#default -o /tmp/nix-result

echo "==> Verifying Nix store output..."
NIX_BIN=$(readlink -f /tmp/nix-result/bin/nola)
echo "Resolved binary in /nix/store: ${NIX_BIN}"
test -x /tmp/nix-result/bin/nola || { echo "❌ Missing executable /bin/nola!"; exit 1; }
test -f /tmp/nix-result/share/applications/nola.desktop || { echo "❌ Missing nola.desktop!"; exit 1; }
test -f /tmp/nix-result/share/icons/hicolor/scalable/apps/nola.svg || { echo "❌ Missing nola.svg!"; exit 1; }

echo "==> Verifying Qt6 environment wrap script..."
head -n 20 /tmp/nix-result/bin/nola

echo "==> Running command line parser check (--help)..."
QT_QPA_PLATFORM=offscreen /tmp/nix-result/bin/nola --help

zalos_banner
echo "✅ Nix / NixOS Package Build & Verification Passed!"
zalos_banner
