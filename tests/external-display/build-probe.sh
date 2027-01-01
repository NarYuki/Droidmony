#!/usr/bin/env bash
# Build only the independent display probe (no Droidmony native code or guest firmware).
set -eu -o pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
: "${ANDROID_JAR:?absolute path to android.jar (API 34+)}" "${BUILD_TOOLS:?absolute build-tools path}"
cd "$ROOT"
OUT="${OUT:-$ROOT/build/output-probe}"; mkdir -p "$OUT/java" "$OUT/dex"
java -m jdk.compiler/com.sun.tools.javac.Main -encoding UTF-8 -source 8 -target 8 -Xlint:-options \
 -bootclasspath "$ANDROID_JAR:$BUILD_TOOLS/core-lambda-stubs.jar" -d "$OUT/java" \
 app/src/main/java/moe/n4tsu/ash/{DesktopGeometry,GuestOutput,GuestTrackpad}.java tests/external-display/probe/OutputProbeActivity.java
(cd "$OUT/java" && zip -qr "$OUT/probe.jar" .)
D8=("$BUILD_TOOLS/d8"); if [[ -n "${R8_JAR:-}" ]]; then D8=(java -cp "$R8_JAR" com.android.tools.r8.D8); fi
"${D8[@]}" --release --min-api 31 --lib "$ANDROID_JAR" --output "$OUT/dex" "$OUT/probe.jar"
"$BUILD_TOOLS/aapt2" link -I "$ANDROID_JAR" --manifest tests/external-display/probe/AndroidManifest.xml \
 --min-sdk-version 31 --target-sdk-version 34 --version-code 2 --version-name 0.3.0-display.2 -o "$OUT/resources.apk"
cp "$OUT/resources.apk" "$OUT/unsigned.apk"; (cd "$OUT/dex" && zip -q -0 "$OUT/unsigned.apk" classes.dex)
"$BUILD_TOOLS/zipalign" -f 4 "$OUT/unsigned.apk" "$OUT/aligned.apk"
if [[ ! -f "$OUT/probe-test.p12" ]]; then
 keytool -genkeypair -noprompt -storetype PKCS12 -keystore "$OUT/probe-test.p12" -alias display-probe -storepass android -keypass android -keyalg RSA -keysize 2048 -validity 3650 -dname "CN=Display Probe Test"
fi
"$BUILD_TOOLS/apksigner" sign --ks "$OUT/probe-test.p12" --ks-pass pass:android --key-pass pass:android --out "$OUT/Droidmony-DisplayProbe.apk" "$OUT/aligned.apk"
"$BUILD_TOOLS/apksigner" verify --verbose --print-certs "$OUT/Droidmony-DisplayProbe.apk"
"$BUILD_TOOLS/aapt" dump badging "$OUT/Droidmony-DisplayProbe.apk" | head -7
sha256sum "$OUT/Droidmony-DisplayProbe.apk"
