#!/usr/bin/env bash
# Usage: check-size.sh <limit-MiB> <file-or-dir>...
set -euo pipefail

limit="$1"
shift
[ "$#" -gt 0 ] || { echo "nothing to measure" >&2; exit 2; }

status=0
for path in "$@"; do
    [ -e "$path" ] || { echo "missing: $path" >&2; exit 2; }
    bytes=$(du -sb "$path" | cut -f1)
    printf '%s: %d bytes (limit %d MiB)\n' "$path" "$bytes" "$limit"
    if [ "$bytes" -gt $((limit * 1024 * 1024)) ]; then
        echo "::error::$path is larger than $limit MiB"
        status=1
    fi
done
exit "$status"
