#!/bin/sh
# Build the isolated AArch64 graphics tests. This does not connect to a device.
set -e
cd "$(dirname "$0")/../.."
. tools/env.sh
set -u
T=build/o/drivers
P=build/tests/pixel
S=$SYSROOT
need "run sh drivers/build.sh first" "$T/all.vert.h"
need "NDK clang++" "$NDKBIN/aarch64-linux-android31-clang++"
mkdir -p "$P/bin"
glslangValidator -V --target-env vulkan1.1 -Os tests/pixel/attachment.frag --vn sh_attachment -o "$P/attachment.frag.h"
# Build guests against the same stand-ins and startup code as the actual drivers.
program() {
    file=$1
    name=$2
    shift 2
    case $file in
        *.cc) set -- clang++ -nostdinc++ -std=c++20 -fno-exceptions -fno-rtti -fno-threadsafe-statics "$@" ;;
        *.c) set -- clang "$@" ;;
    esac
    "$@" -target aarch64-linux-musl -nostdinc -isystem "$S/cl" -isystem "$S/include" \
        -I"$S/vulkan" -Idrivers -Iprotocol -I"$P" -I"$T" -march=armv8.2-a -mno-outline-atomics \
        -O2 -fPIC -fno-stack-protector -fvisibility=hidden -c "$file" -o "$P/$name.o"
    $LINK -pie -dynamic-linker /lib/ld-musl-aarch64.so.1 \
        "$T/start.o" "$P/$name.o" "$T/libhilog.so" "$S/lib/libc.so" -o "$P/bin/$name"
}
program tests/metadata_test.cc meta-test
program tests/dev.cc subpass-check -DMSH_DDGR_TEST
program tests/gles.c gles-test
program tests/gralloc_guest.cc gralloc-guest
program tests/pixel/arrow.c rsarrow
program tests/pixel/text.c text-check
program tests/pixel/device_check.cc device-check
program tests/pixel/gnss_check.cc gnss-check
glslangValidator -V tests/pixel/yuv.comp -o "$P/yuv.inc" --vn yuv_shader
program tests/pixel/media_check.cc media-check
program tests/pixel/pcm_check.cc pcm-check
program tests/pixel/motion_client.c motion-client
program tests/pixel/touch_client.c touch-client
# Standalone Android helpers have no access to the container or its data.
glslangValidator -V tests/pixel/cache.comp -o "$P/cache.inc" --vn code
for test in host_shared timeline vulkan_probe cache transport; do
    src=tests/pixel/$test.cc
    if [ "$test" = transport ]; then src=tests/transport_test.cc; fi
    "$NDKBIN/aarch64-linux-android31-clang++" -Idrivers/vkbridge -I"$P" -O2 -std=c++17 \
        -static-libstdc++ "$src" -lvulkan -landroid -lz -pthread -o "$P/$test"
done
if [ -f build/bridge/args.inc ]; then
    "$NDKBIN/aarch64-linux-android31-clang++" -std=c++20 -pthread -O2 -static-libstdc++ \
        -Ibuild/bridge -I"$S/vulkan" -Idrivers/vkbridge -Idrivers -Iprotocol -DPIXEL_VK_STATS=0 \
        -Wno-unused -Wno-missing-field-initializers -Wno-parentheses \
        tests/pixel/decode.cc -o "$P/decode" -lvulkan -llog -landroid -lz
    "$NDKBIN/aarch64-linux-android31-clang++" -std=c++20 -pthread -O2 -static-libstdc++ \
        -Ibuild/bridge -I"$S/vulkan" -Idrivers/vkbridge -Idrivers -Iprotocol \
        -Wno-unused -Wno-missing-field-initializers -Wno-parentheses \
        tests/command_record_test.cc -o "$P/record"
fi
if [ -f native/camera_yuv.h ] && [ -f tests/pixel/camera_check.cc ]; then
    "$NDKBIN/aarch64-linux-android31-clang++" -std=c++20 -pthread -O2 -Iprotocol \
        -fno-exceptions -fno-rtti -nostdlib++ -fsanitize=undefined -fsanitize-trap=undefined \
        tests/pixel/camera_check.cc -o "$P/camera-check"
fi
for pair in pixel_allocator:pixel-allocator pixel_buffers:pixel-buffers pixel_render:pixel-render pixel/frameclock:frame-clock pixel/spots:spots pixel/workload:workload; do
    "$NDKBIN/aarch64-linux-android31-clang++" -O2 -std=c++17 -fno-exceptions -fno-rtti -nostdlib++ \
        "tests/${pair%:*}.cc" -o "$P/${pair#*:}" -lnativewindow -landroid -ldl
done
echo "Guest test programs in $P/bin, Android helpers in $P"
