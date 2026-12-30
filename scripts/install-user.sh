#!/usr/bin/env bash
set -eo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"

SOURCE_INPUT="${1:-}"

if [ -z "${SOURCE_INPUT}" ]; then
    if [ -f "${ROOT_DIR}/build/noza" ]; then
        SOURCE_INPUT="${ROOT_DIR}/build/noza"
    else
        SOURCE_INPUT="$(ls -1v "${ROOT_DIR}"/dist/Noza-*-x86_64.AppImage 2>/dev/null | tail -n 1 || true)"
    fi
fi

if [ -z "${SOURCE_INPUT}" ] || [ ! -f "${SOURCE_INPUT}" ]; then
    echo "❌ Executable binary or AppImage not found."
    echo "Please build it first via podman compose or specify path: ./scripts/install-user.sh <path>"
    exit 1
fi

BIN_DIR="${HOME}/.local/bin"
APP_DIR="${HOME}/.local/share/applications"
ICON_DIR="${HOME}/.local/share/icons/hicolor/scalable/apps"

mkdir -p "${BIN_DIR}" "${APP_DIR}" "${ICON_DIR}"

echo "==> Installing Noza executable from ${SOURCE_INPUT} to ${BIN_DIR}/noza..."
cp -f "${SOURCE_INPUT}" "${BIN_DIR}/noza"
chmod +x "${BIN_DIR}/noza"

echo "==> Installing icon to ${ICON_DIR}/noza.svg..."
if [ -f "${ROOT_DIR}/assets/icons/noza.svg" ]; then
    cp -f "${ROOT_DIR}/assets/icons/noza.svg" "${ICON_DIR}/noza.svg"
fi
if [ -f "${ROOT_DIR}/assets/icons/noza-symbolic.svg" ]; then
    cp -f "${ROOT_DIR}/assets/icons/noza-symbolic.svg" "${ICON_DIR}/noza-symbolic.svg"
fi

echo "==> Creating desktop entry at ${APP_DIR}/noza.desktop..."
EXEC_FIELD=$(printf '%s' "${BIN_DIR}/noza" | sed -e 's/[\\"`$]/\\&/g' -e 's/%/%%/g')
cat << EOF > "${APP_DIR}/noza.desktop"
[Desktop Entry]
Name=Noza
Comment=Native Qt6 (C++/QML) messaging client for Zalo
Exec="${EXEC_FIELD}" %u
Icon=noza
Terminal=false
Type=Application
Categories=Network;InstantMessaging;Chat;Qt;
MimeType=x-scheme-handler/zalo;
StartupWMClass=noza
Keywords=noza;zalo;chat;im;messaging;
EOF
chmod +x "${APP_DIR}/noza.desktop"

if command -v update-desktop-database &>/dev/null; then
    update-desktop-database "${APP_DIR}" 2>/dev/null || true
fi

echo "==> Verifying installed executable..."
if "${BIN_DIR}/nola" --help &>/dev/null; then
    echo "✅ Execution self-test verified: ${BIN_DIR}/nola is operational."
else
    echo "⚠️ Note: Host dependencies check warning. You can test run via container if system Qt libraries differ."
fi

echo "=========================================================="
echo "✅ Nola installed successfully for current user!"
echo "📍 Binary: ${BIN_DIR}/nola"
echo "📍 Desktop Entry: ${APP_DIR}/nola.desktop"
echo "You can launch Nola from your application launcher or terminal:"
echo "    ${BIN_DIR}/nola"
echo "=========================================================="
