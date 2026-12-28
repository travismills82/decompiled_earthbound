#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
work="${WORK:-$PWD/private/recovered}"
[[ -f "$work/build/earthbound.dbg" ]] || { echo 'Run scripts/recover.py first' >&2;exit 1; }
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug \
   -DEB_BUILD_TESTS=ON -DEB_PLAYER=OFF -DEB_SOURCE_INDEX=ON -DGAME="$(realpath "$work/src")"
cmake --build build/debug --target eb-check --parallel "${JOBS:-4}"
python3 scripts/index.py --work "$work" "$@"
