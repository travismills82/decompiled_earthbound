#!/usr/bin/env bash
# Use a project-owned emulator. Never wipe or start a user's existing AVD.
set -euo pipefail
cd "$(dirname "$0")/.."
export ANDROID_HOME="${ANDROID_HOME:-$HOME/Android/Sdk}"
export ANDROID_AVD_HOME="$PWD/build/avd"
export JAVA_HOME="${JAVA_HOME:-$(dirname "$(dirname "$(readlink -f "$(which javac)")")")}"
mkdir -p "$ANDROID_AVD_HOME"
case "${1:-36}" in
  35) port=5582; api=35; variant=google_apis_ps16k ;;
  36) port=5580; api=36; variant=default ;;
  *) exit 2 ;;
esac
name="EarthBoundTest$api"
if [[ ! -e "$ANDROID_AVD_HOME/$name.ini" ]]; then
  echo no | "$ANDROID_HOME/cmdline-tools/latest/bin/avdmanager" create avd \
    -n "$name" -k "system-images;android-$api;$variant;x86_64" -d pixel_6
  cat >>"$ANDROID_AVD_HOME/$name.avd/config.ini" <<'CONFIG'
hw.lcd.width=1080
hw.lcd.height=2400
hw.lcd.density=420
hw.keyboard=yes
disk.dataPartition.size=4G
showDeviceFrame=no
CONFIG
fi
if [[ "${2:-}" == "--prepare" ]]; then exit 0; fi
exec "$ANDROID_HOME/emulator/emulator" -avd "$name" -port "$port" -no-snapshot -no-window \
    -no-boot-anim -no-audio -no-metrics -gpu swiftshader_indirect -cores 2 -memory 2048
