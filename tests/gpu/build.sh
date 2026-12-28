#!/bin/sh
# An app that tells whether a phone with a Mali or Immortalis GPU offers what Droidmony would need for it. Output build/gputest.apk. With PANVK=DRIVER.so (drivers/mesa/panvk.sh android) it also tries the Vulkan driver that Droidmony brings for Mali, drawing and all, and then the same with the phone's own.
# It has to be an app: a program started by adb has other rights. Needs the Android SDK (platform, build-tools) and NDK, a JDK, glslangValidator
set -e; cd "$(dirname "$0")/../.."; . tools/env.sh; need "the Android NDK" "$NDKBIN"; G=tests/gpu; T=build/o/gputest; rm -rf $T; mkdir -p $T/lib/arm64-v8a $T/classes
B=$(ls -d "$ANDROID_HOME"/build-tools/* 2>/dev/null | sort -V | tail -1); need "the SDK's build-tools" "$B/aapt2"; P=$(ls -d "$ANDROID_HOME"/platforms/android-* 2>/dev/null | sort -V | tail -1)/android.jar; need "the SDK's platform" "$P"
sh $G/shaders.sh $T/vk.spv.h
"$NDKBIN/aarch64-linux-android31-clang++" -Iprotocol -I$T -std=c++20 -Oz -fPIC -shared -s -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-exceptions -fno-rtti -fno-threadsafe-statics -fvisibility=hidden -nostdlib++ -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-parentheses -Wl,-z,max-page-size=16384 -Wl,--no-undefined,--build-id=none,--hash-style=gnu,--gc-sections $G/test.cc $G/vk.cc -o $T/lib/arm64-v8a/libgputest.so -lnativewindow -ldl
[ -z "$PANVK" ] || "$NDKBIN/llvm-strip" --strip-unneeded -o $T/lib/arm64-v8a/libvulkan.mali.so "$PANVK"
"${JAVA_HOME:+$JAVA_HOME/bin/}javac" --release 17 -g:none -Xlint:-options -cp "$P" -d $T/classes $G/java/moe/n4tsu/gputest/*.java
"$B/d8" --release --min-api 31 --lib "$P" --output $T $(find $T/classes -name '*.class')
"$B/aapt2" link -o $T/a.apk --manifest $G/AndroidManifest.xml -I "$P"
(cd $T; python3 -c "import zipfile,glob; z=zipfile.ZipFile('a.apk','a',zipfile.ZIP_DEFLATED); [z.write(f) for f in ['classes.dex']+sorted(glob.glob('lib/*/*.so'))]")
"$B/zipalign" -f 4 $T/a.apk $T/b.apk
K=build/debug.jks; [ -f $K ] || "${JAVA_HOME:+$JAVA_HOME/bin/}keytool" -genkeypair -keystore $K -storepass android -keypass android -alias msh -keyalg RSA -keysize 2048 -validity 9000 -dname CN=Droidmony > /dev/null 2>&1
"$B/apksigner" sign --v1-signing-enabled false --v2-signing-enabled true --v3-signing-enabled false --ks $K --ks-pass pass:android --ks-key-alias msh --out build/gputest.apk $T/b.apk; rm -f build/gputest.apk.idsig; ls -la build/gputest.apk
