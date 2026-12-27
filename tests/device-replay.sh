#!/usr/bin/env bash
# Runs only the test executable in an isolated temporary folder. No package changes.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${DEVICE:?Set DEVICE to one adb serial}"
adb_command() { adb -s "$DEVICE" "$@"; }
[[ "$(adb_command get-state)" = device ]]
abi=$(adb_command shell getprop ro.product.cpu.abi | tr -d '\r')
device=$(adb_command shell getprop ro.product.device | tr -d '\r')
[[ "$device" =~ ^[a-zA-Z0-9._-]+$ && "$device" == "${EXPECT_DEVICE:-$device}" ]]
case "$abi" in arm64-v8a|x86_64) ;; *) exit 1 ;; esac
case "${1:-story}" in
    opening) route=opening; command=(python3 tests/run_opening.py) ;;
    story) route=story; command=(python3 tests/route.py --story) ;;
    scenes) route=scenes; command=(python3 tests/scenes.py) ;;
    *) echo 'Use story, opening or scenes' >&2; exit 2 ;;
esac
rom="${ROM:-EarthBound.smc}"
check="build/android/$abi/eb-check"
log="build/proof/$device-$route.log"
local_run="build/$route/run.log"
[[ -r "$rom" && -x "$check" && -r "$local_run" ]]
mkdir -p build/proof
dir=$(adb_command shell 'umask 077; mktemp -d /data/local/tmp/eb-proof.XXXXXXXX' | tr -d '\r')
[[ "$dir" =~ ^/data/local/tmp/eb-proof\.[A-Za-z0-9]{8}$ ]] || exit 1
cleanup_device_test() {
  adb_command shell "rm -rf '$dir' && test ! -e '$dir'" || {
      echo "Check temporary folder $dir" >&2
      exit 2
  }
}
trap cleanup_device_test EXIT
adb_command push "$check" "$dir/check" >/dev/null
adb_command push "$rom" "$dir/cart" >/dev/null
adb_command shell "chmod 700 '$dir/check'; cd '$dir'; getprop ro.product.model; getconf PAGE_SIZE"
diff -u <(sha256sum "$check" "$rom"|cut -d' ' -f1) \
  <(adb_command shell "cd '$dir'; sha256sum check cart" |tr -d '\r' |cut -d' ' -f1)
"${command[@]}" | adb_command shell -T "cd '$dir'; ./check data cart" |tr -d '\r' >"$log"
patterns='^(location=|frame=|pcm=|All six)'
grep -q '^pcm=' "$log" && grep -q '^pcm=' "$local_run"
diff -u <(grep -E "$patterns" "$local_run") <(grep -E "$patterns" "$log")
adb_command shell "cd '$dir/data'; sha256sum retail-v1.ebdata EarthBound.srm" | tr -d '\r' \
  |tee "$log.hashes"
diff -u <(cd "build/$route/data"; sha256sum retail-v1.ebdata EarthBound.srm) "$log.hashes"
echo "$route matches Linux on $device ($abi), including every audio block and the final battery save"
