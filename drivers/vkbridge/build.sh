#!/bin/sh
# Build both ends from the same registry and arm64 Vulkan headers.
set -eu
cd "$(dirname "$0")/../.."
. tools/env.sh
S=$SYSROOT
G=drivers/vkbridge
T=build/bridge
mkdir -p "$T" build/lib
VK_XML=${VK_XML:-"$SYSROOT/vulkan/registry/vk.xml"}
need "Vulkan registry 1.4.341" "$VK_XML"
python3 "$G/generate.py" "$VK_XML" "$T"
I="-I$T -I$S/vulkan -I$G -Idrivers -Iprotocol"
C="-O2 -fPIC -fno-exceptions -fno-rtti -fno-threadsafe-statics -fvisibility=hidden -std=c++20 -Wall -Wno-unused -Wno-missing-field-initializers -Wno-parentheses"
if [ "${1:-all}" != host ]; then
  clang++ -target aarch64-linux-musl -nostdinc -nostdinc++ -isystem "$S/cl" -isystem "$S/include" \
    -march=armv8.2-a -mno-outline-atomics -fno-stack-protector $I $C -c "$G/guest.cc" -o "$T/guest.o"
  $LINK -shared -Bsymbolic --eh-frame-hdr -z max-page-size=16384 -soname vulkan.g4.so --no-undefined \
    "$T/guest.o" "$S/lib/libc.so" -o build/vulkan.g4.so
fi
if [ "${1:-all}" != guest ]; then
  N="$NDKBIN/aarch64-linux-android31-clang++"
  "$N" $I $C -shared "$G/spawn.cc" -nostdlib++ -ldl -llog -lvulkan -Wl,--no-undefined -Wl,-soname,libpixelspawn.so -o build/lib/libpixelspawn.so
  "$N" $I $C -DPIXEL_VK_STATS=${PIXEL_VK_STATS:-0} -pie "$G/host.cc" -static-libstdc++ -lvulkan -llog -landroid -lz -pthread -o build/lib/libpixelvk.so
fi
