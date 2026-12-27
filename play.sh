#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")" && pwd)"
if [[ ! -x "$root/dist/EarthBound" ]]; then
    echo "Build the player with scripts/linux.sh or extract the Linux package." >&2
    exit 1
fi
cd "$root"
exec ./dist/EarthBound "$@"
