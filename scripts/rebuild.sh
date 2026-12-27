#!/usr/bin/env bash
# Fresh local reconstruction or a deliberate rebuild of the existing source.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ -d build/tools/usr/bin ]]; then export PATH="$PWD/build/tools/usr/bin:$PATH";fi
for tool in ca65 ld65 cmake ninja python3 nm addr2line;do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2;exit 1; }
done
if [[ ! -x build/recovery-env/bin/python ]]; then
    python3 -m venv build/recovery-env
fi
python=build/recovery-env/bin/python
if ! cmp -s scripts/requirements.txt build/recovery-env/installed; then
    "$python" -m pip install --disable-pip-version-check -r scripts/requirements.txt
    cp scripts/requirements.txt build/recovery-env/installed
fi
work="${WORK:-$PWD/private/recovered}"
rom="${ROM:-$PWD/EarthBound.smc}"
"$python" scripts/recover.py --work "$work" "$rom" "$@"
"$python" scripts/make_registry.py --work "$work" --output "$work/build/verified-layout"
diff -qr native/layout "$work/build/verified-layout"
WORK="$work" scripts/source-map.sh "$rom"
echo "Cartridge, native resource layout, and source index verified."
