#!/bin/sh
# Linux host tests, with an optional check against the exact Pixel APK assets.
set -eu
cd "$(dirname "$0")/../.."
case ${1:-} in ''|--payload) ;; *) echo "usage: sh tests/pixel/check.sh [--payload]" >&2; exit 2 ;; esac
out=build/tests/pixel-host
mkdir -p "$out"
python3 tests/pixel/frames.py --test
python3 -B tests/pixel/present.py --test
python3 -B tests/pixel/gestures.py --test
python3 -B tests/pixel/report_test.py
python3 -B tests/pixel/motion_report_test.py
python3 -B tests/pixel/android_app_baseline_test.py
python3 -B tests/pixel/guest_bench_test.py
python3 -B tests/pixel/mesa_recycle_test.py
"${CXX:-clang++}" -std=c++17 -O2 -Wall -Wextra tests/pixel/spots.cc -o "$out/spots"
"$out/spots" --check
"${CXX:-clang++}" -std=c++17 -O2 -Wall -Wextra tests/pixel/scroll_test.cc -o "$out/scroll"
"$out/scroll"
for test in gpu_backend present fence_copies metadata kv_retry bytes transport cadence handles latch_window game_phase boot_media; do
    "${CXX:-clang++}" -std=c++17 -pthread -Wall -Wextra -O2 "tests/${test}_test.cc" -o "$out/$test"
    "$out/$test"
done
for test in devices gnss composer_window; do
    "${CXX:-clang++}" -std=c++17 -pthread -O2 -Wall -Wextra -Wno-unused-function -Wno-unused-variable \
        -Wno-missing-field-initializers -DSYSTEM_NEW -Iprotocol -Idrivers "tests/${test}_test.cc" -o "$out/$test"
    "$out/$test"
done
"$out/composer_window" --timeout
if [ -f build/sysroot/vulkan/vulkan/vulkan.h ]; then
    "${CXX:-clang++}" -std=c++17 -O2 -Wall -Wextra -Ibuild/sysroot/vulkan tests/recycle_test.cc -o "$out/recycle"
    "$out/recycle"
    "${CXX:-clang++}" -std=c++20 -O2 -pthread -Wall -Wextra -Wno-missing-field-initializers \
        -Ibuild/sysroot/vulkan tests/pixel/cache_idle.cc -lz -o "$out/cache_idle"
    "$out/cache_idle"
    if [ -f build/o/drivers/all.vert.h ]; then
        for test in image_import release_device orientation; do
            "${CXX:-clang++}" -std=c++17 -O2 -Wall -Wno-unused -Wno-missing-field-initializers \
                -Wno-parentheses -fno-exceptions -fno-rtti -DSYSTEM_NEW -ffunction-sections -fdata-sections \
                -Ibuild/sysroot/vulkan -Ibuild/o/drivers -Idrivers -Iprotocol \
                tests/pixel/$test.cc -Wl,--gc-sections -ldl -pthread -o "$out/$test"
            "$out/$test"
        done
    elif [ "${1:-}" = --payload ]; then
        echo 'Build the Vulkan driver before testing image import' >&2
        exit 1
    fi
    if [ -f build/bridge/args.inc ]; then
        "${CXX:-clang++}" -std=c++20 -pthread -O2 -fno-exceptions -fno-rtti \
            -Ibuild/bridge -Ibuild/sysroot/vulkan -Idrivers/vkbridge -Idrivers -Iprotocol \
            -Wno-unused -Wno-missing-field-initializers -Wno-parentheses \
            tests/command_record_test.cc -o "$out/record"
        "$out/record"
    elif [ "${1:-}" = --payload ]; then
        echo 'Generate the Android Vulkan bridge before running --payload' >&2
        exit 1
    fi
elif [ "${1:-}" = --payload ]; then
    echo 'Prepare Vulkan headers for the renderer pool tests' >&2
    exit 1
fi
if [ "${1:-}" = --payload ]; then
    d=vendor/lib64
    # Use a fresh directory so that omitted drivers cannot pass from an older build.
    scratch=$(mktemp -d "$out/payload.XXXXXXXX")
    trap 'rm -rf "$scratch"' EXIT
    tar -xzf build/assets/msh.bin -C "$scratch" \
        phone/system/etc/vulkan/implicit_layer.d/VkLayer_Droidmony_orientation.json \
        phone/system/lib64/libmsh_orientation.so \
        phone/$d/libhdi_sensor_impl.z.so phone/$d/vendorGnssAdapter.so \
        root/$d/libhdi_vibrator_impl.z.so \
        root/$d/libdisplay_composer_vdi_impl.z.so \
        root/$d/passthrough/indirect/libdisplay_buffer_vdi_impl.z.so \
        root/$d/passthrough/vulkan.msh.so root/$d/passthrough/vulkan.lvp.so root/$d/passthrough/vulkan.g4.so
    cp "$scratch"/phone/$d/libhdi_sensor_impl.z.so "$scratch"/phone/$d/vendorGnssAdapter.so "$scratch/root/$d/"
    javac -d "$scratch" tests/pixel/GuestLivenessTest.java app/src/main/java/moe/n4tsu/ash/GuestLiveness.java
    java -cp "$scratch" moe.n4tsu.ash.GuestLivenessTest "$scratch"
    javac -d "$scratch" tests/pixel/PixelPanelTest.java app/src/main/java/moe/n4tsu/ash/PixelPanel.java
    java -cp "$scratch" moe.n4tsu.ash.PixelPanelTest
    javac -d "$scratch" tests/pixel/PixelTouchTest.java app/src/main/java/moe/n4tsu/ash/PixelTouch.java
    java -cp "$scratch" moe.n4tsu.ash.PixelTouchTest
    javac -d "$scratch" tests/pixel/PixelGraphicsTest.java app/src/main/java/moe/n4tsu/ash/PixelGraphics.java
    java -cp "$scratch" moe.n4tsu.ash.PixelGraphicsTest "$scratch/root" build/assets/msh.bin.pixel
fi
