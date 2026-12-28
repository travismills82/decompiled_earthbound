#!/usr/bin/env bash
# Synthetic HD tests only. No app, cartridge or player storage is accessed.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${DEVICE:?Set DEVICE to one adb serial}"
adb_command() { adb -s "$DEVICE" "$@"; }
[[ "$(adb_command get-state)" == device ]]
product="$(adb_command shell getprop ro.product.device | tr -d '\r')"
abi="$(adb_command shell getprop ro.product.cpu.abi | tr -d '\r')"
[[ "$product" == "${EXPECT_DEVICE:-$product}" && "$product" =~ ^[A-Za-z0-9._-]+$ ]]
case "$abi" in arm64-v8a|x86_64) ;; *) exit 1 ;; esac
program="build/android/$abi/eb-hd-test"
[[ -x "$program" ]]
local_dir="$(mktemp -d)"
remote=''
cleanup() {
    rm -rf -- "$local_dir"
    if [[ "$remote" =~ ^/data/local/tmp/eb-hd\.[A-Za-z0-9]{8}$ ]]; then
        adb_command shell "rm -rf '$remote' && test ! -e '$remote'"
    fi
}
trap cleanup EXIT
python3 tests/texture_pack.py --fixtures "$local_dir/files"
cp "$program" "$local_dir/files/check"
remote="$(adb_command shell 'umask 077; mktemp -d /data/local/tmp/eb-hd.XXXXXXXX' | tr -d '\r')"
[[ "$remote" =~ ^/data/local/tmp/eb-hd\.[A-Za-z0-9]{8}$ ]]
adb_command push "$local_dir/files/." "$remote/" >/dev/null
(cd "$local_dir/files"; sha256sum check *.ebhd) | adb_command shell -T "cd '$remote' && sha256sum -c -" >/dev/null
printf 'Testing %s (%s)\n' "$product" "$abi"
adb_command shell "cd '$remote' && chmod 700 check && getconf PAGE_SIZE && ./check ."
