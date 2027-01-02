#!/bin/sh
# Linux host tests, without the Android SDK, HarmonyOS or a device.
# Optional compiler flags, for example: sh tests/video.sh -fsanitize=address,undefined
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
for test in video_yuv video_decoder omx_worker; do
    "${CXX:-clang++}" -std=c++17 -O2 -Wall -Wextra -pthread -DSYSTEM_NEW -Iprotocol -Idrivers \
        -Wno-unused-function -Wno-unused-variable -Wno-missing-field-initializers \
        "$@" "tests/${test}_test.cc" -o "$out/$test"
    "$out/$test"
done
