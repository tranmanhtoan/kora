#!/usr/bin/env bash
set -euo pipefail

release=RELEASE.2025-09-07T16-13-09Z
archive="$(mktemp)"
curl -fsSL --retry 5 "https://github.com/minio/minio/releases/download/$release/minio.linux-amd64.$release" -o "$archive"
echo "7c5bd8512c6e966455b1d198209358b2d191c77a83ab377c4073281065fb855f  $archive" | sha256sum -c -
sudo install -m755 "$archive" /usr/local/bin/minio
rm "$archive"
