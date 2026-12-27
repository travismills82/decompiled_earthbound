#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
export ANDROID_HOME="${ANDROID_HOME:-$HOME/Android/Sdk}"
ndk="${ANDROID_NDK_HOME:-$ANDROID_HOME/ndk}"
if [[ ! -f "$ndk/build/cmake/android.toolchain.cmake" ]]; then
  ndk="$(find "$ndk" -mindepth 1 -maxdepth 1 -type d -name '[0-9]*' | sort -V | tail -1)"
fi
[[ -f "$ndk/build/cmake/android.toolchain.cmake" ]] || { echo 'Set ANDROID_NDK_HOME to an NDK root.' >&2; exit 1; }
python3 scripts/sources.py
for abi in ${ABIS:-arm64-v8a x86_64}; do
  cmake -G Ninja -S . -B "build/android/$abi" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-26 \
    -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DEB_PLAYER="${EB_PLAYER:-ON}" \
    -DEB_BUILD_TESTS="${EB_BUILD_TESTS:-ON}"
  cmake --build "build/android/$abi" --parallel "${JOBS:-4}"
done
