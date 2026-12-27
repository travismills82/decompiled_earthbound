#!/usr/bin/env bash
# No Gradle repositories or app permissions. Use only the installed SDK/NDK and JDK.
set -euo pipefail
cd "$(dirname "$0")/.."
export ANDROID_HOME="${ANDROID_HOME:-$HOME/Android/Sdk}"
if [[ -n "${JAVA_HOME:-}" ]]; then export PATH="$JAVA_HOME/bin:$PATH"; fi
sdk="$ANDROID_HOME"
tools="${BUILD_TOOLS:-$sdk/build-tools/36.0.0}"
jar="$sdk/platforms/android-36/android.jar"
ndk="${ANDROID_NDK_HOME:-$sdk/ndk}"
if [[ ! -f "$ndk/build/cmake/android.toolchain.cmake" ]]; then
  ndk="$(find "$ndk" -mindepth 1 -maxdepth 1 -type d -name '[0-9]*'|sort -V|tail -1)"
fi
bin="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin"
scripts/native-android.sh
out="$PWD/build/apk"
rm -rf "$out"
mkdir -p "$out"/{classes,dex,src,staging} dist
"$tools/aapt2" compile --dir android/res -o "$out/resources.zip"
"$tools/aapt2" link -I "$jar" --manifest android/AndroidManifest.xml -o "$out/unsigned.apk" \
    --java "$out/src" --min-sdk-version 26 --target-sdk-version 36 "$out/resources.zip"
find android/src "$out/src" -name '*.java' -print0 | xargs -0 javac -encoding UTF-8 \
    --release 11 -classpath "$jar" -d "$out/classes"
(cd "$out/classes"; jar cf "$out/app.jar" .)
"$tools/d8" --release --min-api 26 --lib "$jar" --output "$out/dex" "$out/app.jar"
cp "$out"/dex/*.dex "$out/staging/"
scripts/notices.sh "$out/staging/assets/notices"
for abi in arm64-v8a x86_64; do
  mkdir -p "$out/staging/lib/$abi"
  "$bin/llvm-strip" --strip-all -o "$out/staging/lib/$abi/libearthbound_us.so" "build/android/$abi/libearthbound_us.so"
done
(cd "$out/staging"; zip -q -0 -X -r "$out/unsigned.apk" classes.dex lib assets)
"$tools/zipalign" -P 16 -f 4 "$out/unsigned.apk" "$out/aligned.apk"
# Private local signing identity, reused on later builds. Never put these files in dist.
keys="${EB_SIGNING_DIR:-$PWD/private/signing}"
(
  umask 077
  mkdir -p "$keys"
  if [[ ! -f "$keys/player.p12" && ! -f "$keys/pass" ]]; then
    openssl rand -hex 32 > "$keys/pass"
    keytool -genkeypair -alias earthbound -keyalg RSA -keysize 3072 -validity 10000 \
      -keystore "$keys/player.p12" -storetype PKCS12 -storepass:file "$keys/pass" \
      -dname "CN=EarthBound US local player"
  fi
)
apk="$PWD/dist/EarthBound-android.apk"
"$tools/apksigner" sign --ks "$keys/player.p12" --ks-pass "file:$keys/pass" \
    --ks-key-alias earthbound --v4-signing-enabled false --out "$apk" "$out/aligned.apk"
"$tools/apksigner" verify --verbose --print-certs "$apk"
"$tools/zipalign" -c -P 16 4 "$apk"
"$tools/aapt2" dump permissions "$apk"
sha256sum "$apk"
