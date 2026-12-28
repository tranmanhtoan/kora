#!/usr/bin/env bash
# Usage: build-trial.sh <build-dir> [cmake args...]
set -uo pipefail

build="$1"
shift
logs="${LOG_DIR:-ci-logs}"
mkdir -p "$logs"
: > "$logs/build.log"

cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF "$@" 2>&1 | tee "$logs/configure.log"
status=${PIPESTATUS[0]}

if [ "$status" = 0 ]; then
    cmake --build "$build" -- -k 0 2>&1 | tee "$logs/build.log"
    status=${PIPESTATUS[0]}
fi

{
    grep -A8 'CMake Error' "$logs/configure.log"
    grep -E '^FAILED:|error:|undefined reference|undefined symbol|cannot find -l|library .* not found' "$logs/build.log"
} | awk '!seen[$0]++' > "$logs/errors.txt"

echo "exit status $status, $(wc -l < "$logs/errors.txt") error lines in $logs/errors.txt"
exit "$status"
