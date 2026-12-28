#!/bin/sh
# build.sh [all]: the app, build/droidmony.apk. all: the runtime, the drivers and Android's side first; without it only the app is made from what is there. Mesa and the security chip are built by hand once: docs/building.md
set -e; cd "$(dirname "$0")"; . tools/env.sh
if [ "$1" = all ]; then sh runtime/build.sh; sh drivers/build.sh; sh native/build.sh; fi
need "Turnip, drivers/mesa/mesa.sh" build/vulkan.tu.so; need "the security chip, chip/build.sh" build/chip/libhuks_ca_hdi.z.so; need "the runtime, build.sh all" build/msh
# Android takes a new build only with the key of the one before; with another it wants the app removed first, and every container's data with it. Keep the key.
export DROIDMONY_KEY=${DROIDMONY_KEY:-$PWD/build/debug.jks}; [ -f "$DROIDMONY_KEY" ] || "${JAVA_HOME:+$JAVA_HOME/bin/}keytool" -genkeypair -keystore "$DROIDMONY_KEY" -storepass android -keypass android -alias msh -keyalg RSA -keysize 2048 -validity 9000 -dname CN=Droidmony > /dev/null 2>&1
J=build/jni/arm64-v8a; mkdir -p $J build/assets; sh tools/pack.sh build/assets/msh.bin; cp build/msh $J/libmsh.so; cp build/lib/lib*.so $J/
rm -rf build/gradle/app/outputs/apk build/gradle/app/intermediates/incremental/packageDebug # Gradle otherwise puts changed parts into the old file and leaves holes of many megabytes
./gradlew --console=plain -q :shared:jvmTest :app:assembleDebug; cp build/gradle/app/outputs/apk/debug/app-debug.apk build/droidmony.apk; ls -la build/droidmony.apk
