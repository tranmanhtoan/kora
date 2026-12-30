#!/usr/bin/env bash
set -euo pipefail

# Prefer Homebrew OpenSSL 3 on macOS (macOS /usr/bin/openssl is LibreSSL without Ed25519 keygen/rawin)
if [[ -d "/opt/homebrew/opt/openssl@3/bin" ]]; then
  export PATH="/opt/homebrew/opt/openssl@3/bin:${PATH}"
elif [[ -d "/usr/local/opt/openssl@3/bin" ]]; then
  export PATH="/usr/local/opt/openssl@3/bin:${PATH}"
fi

# Helper to create and sign Noza update manifest (Remind or Force Update).
# Usage:
#   Remind update (users can dismiss):
#     bash scripts/make-update-manifest.sh \
#       --key ~/keys/noza-update.pem \
#       --sequence 1 \
#       --version 1.0.1 \
#       --min-version 1.0.0 \
#       --page https://github.com/tranmanhtoan/noza/releases/tag/v1.0.1 \
#       --notes-vi "Cập nhật giao diện và sửa lỗi" \
#       --notes-en "UI update and bug fixes" \
#       --win-exe dist-win/Noza-1.0.1-windows-x86_64-setup.exe \
#       --win-url https://github.com/tranmanhtoan/noza/releases/download/v1.0.1/Noza-1.0.1-windows-x86_64-setup.exe \
#       --mac-zip dist/Noza-1.0.1-macos-arm64.zip \
#       --mac-url https://github.com/tranmanhtoan/noza/releases/download/v1.0.1/Noza-1.0.1-macos-arm64.zip
#
#   Force update (blocks older versions until updated):
#     Set --min-version equal to --version (e.g., --version 1.0.1 --min-version 1.0.1)

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
KEY=""
SEQ=""
VER=""
MIN_VER=""
PAGE=""
NOTES_VI=""
NOTES_EN=""
WIN_EXE=""
WIN_URL=""
MAC_ZIP=""
MAC_URL=""
MAC_ARCH="aarch64"
DAYS="90"
OUT_DIR="${ROOT}/dist-manifest"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --key) KEY="$2"; shift 2 ;;
    --sequence) SEQ="$2"; shift 2 ;;
    --version) VER="$2"; shift 2 ;;
    --min-version) MIN_VER="$2"; shift 2 ;;
    --page) PAGE="$2"; shift 2 ;;
    --notes-vi) NOTES_VI="$2"; shift 2 ;;
    --notes-en) NOTES_EN="$2"; shift 2 ;;
    --win-exe) WIN_EXE="$2"; shift 2 ;;
    --win-url) WIN_URL="$2"; shift 2 ;;
    --mac-zip) MAC_ZIP="$2"; shift 2 ;;
    --mac-url) MAC_URL="$2"; shift 2 ;;
    --mac-arch) MAC_ARCH="$2"; shift 2 ;;
    --days) DAYS="$2"; shift 2 ;;
    --out-dir) OUT_DIR="$2"; shift 2 ;;
    *) echo "Unknown arg: $1" >&2; exit 1 ;;
  esac
done

if [[ -z "$KEY" || -z "$SEQ" || -z "$VER" || -z "$MIN_VER" ]]; then
  echo "Required: --key <pem> --sequence <N> --version <X.Y.Z> --min-version <X.Y.Z>" >&2
  exit 1
fi

mkdir -p "$OUT_DIR"
MANIFEST="${OUT_DIR}/manifest.json"

CMD=(
  python3 "${ROOT}/scripts/update_manifest.py" create
  --out "$MANIFEST"
  --sequence "$SEQ"
  --days "$DAYS"
  --version "$VER"
  --minimum-version "$MIN_VER"
)
[[ -n "$PAGE" ]] && CMD+=(--page "$PAGE")
[[ -n "$NOTES_VI" ]] && CMD+=(--notes-vi "$NOTES_VI")
[[ -n "$NOTES_EN" ]] && CMD+=(--notes-en "$NOTES_EN")
if [[ -n "$WIN_EXE" && -z "$WIN_URL" ]] || [[ -z "$WIN_EXE" && -n "$WIN_URL" ]]; then
  echo "Error: --win-exe and --win-url must be provided together" >&2
  exit 1
fi
if [[ -n "$MAC_ZIP" && -z "$MAC_URL" ]] || [[ -z "$MAC_ZIP" && -n "$MAC_URL" ]]; then
  echo "Error: --mac-zip and --mac-url must be provided together" >&2
  exit 1
fi
if [[ -n "$WIN_EXE" && -n "$WIN_URL" ]]; then
  CMD+=(--file "windows:x86_64:${WIN_EXE}:${WIN_URL}")
fi
if [[ -n "$MAC_ZIP" && -n "$MAC_URL" ]]; then
  CMD+=(--file "macos:${MAC_ARCH}:${MAC_ZIP}:${MAC_URL}")
fi

"${CMD[@]}"
python3 "${ROOT}/scripts/update_manifest.py" sign --key "$KEY" --manifest "$MANIFEST"

echo ""
echo "Ready to upload to your NOZA_UPDATE_MANIFEST_URL host:"
echo "  - ${MANIFEST}"
echo "  - ${MANIFEST}.sig"
