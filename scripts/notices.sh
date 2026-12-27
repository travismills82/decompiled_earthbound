#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
dest="${1:?Pass a destination directory}"
mkdir -p "$dest"
cp docs/CREDITS.md "$dest/"
cp third_party/sha256/LICENSE.md "$dest/SHA-256.md"
cp upstream/earthbound/src/vendor/tamp/LICENSE "$dest/Tamp.txt"
cp upstream/earthbound/src/vendor/lakesnes/LICENSE.txt "$dest/LakeSnes.txt"
if [[ "${2:-}" == linux ]]; then
    tar xOf build/download/SDL2-2.32.10.tar.gz SDL2-2.32.10/LICENSE.txt >"$dest/SDL2.txt"
fi
