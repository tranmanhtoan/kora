#!/usr/bin/env bash
set -euo pipefail

# Prefer Homebrew OpenSSL 3 on macOS (macOS /usr/bin/openssl is LibreSSL without Ed25519 keygen/rawin)
if [[ -d "/opt/homebrew/opt/openssl@3/bin" ]]; then
  export PATH="/opt/homebrew/opt/openssl@3/bin:${PATH}"
elif [[ -d "/usr/local/opt/openssl@3/bin" ]]; then
  export PATH="/usr/local/opt/openssl@3/bin:${PATH}"
fi

# Helper to create and sign Kora update manifest (Remind or Force Update).
# Usage:
#   Remind update (users can dismiss):
#     bash scripts/make-update-manifest.sh \
#       --key ~/keys/kora-update.pem \
#       --sequence 1 \
#       --version 1.0.1 \
#       --min-version 1.0.0 \
#       --page https://github.com/tranmanhtoan/kora-releases/releases/tag/v1.0.1 \
#       --notes-vi "Cập nhật giao diện Coastal Warm và sửa lỗi" \
#       --notes-en "Coastal Warm UI update and bug fixes" \
#       --win-exe dist-win/Kora-1.0.1-setup.exe \
#       --win-url https://github.com/tranmanhtoan/kora-releases/releases/download/v1.0.1/Kora-1.0.1-setup.exe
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
if [[ -n "$WIN_EXE" && -n "$WIN_URL" ]]; then
  CMD+=(--file "windows:x86_64:${WIN_EXE}:${WIN_URL}")
fi

"${CMD[@]}"
python3 "${ROOT}/scripts/update_manifest.py" sign --key "$KEY" --manifest "$MANIFEST"

echo ""
echo "Ready to upload to your ZALOS_UPDATE_MANIFEST_URL host:"
echo "  - ${MANIFEST}"
echo "  - ${MANIFEST}.sig"
