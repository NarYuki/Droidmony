#!/bin/sh
# vk.cc on a computer: with a driver that works here it tests the test (Mesa's software renderer: libvulkan_lvp.so); with MOCK=1 and a PanVK built for this computer (drivers/mesa/panvk.sh host) it tries the way to the kernel, where "FAIL ... wrong" is as it should be
#   [MOCK=1] sh tests/gpu/host.sh DRIVER.so [STAGE]          Needs a C++ compiler, glslangValidator, the Vulkan headers
set -e; cd "$(dirname "$0")/../.."; G=tests/gpu; T=build/o/gpuhost; mkdir -p $T; sh $G/shaders.sh $T/vk.spv.h; c++ -std=c++20 -g -O1 -w -I$T ${VULKAN_HEADERS:+-I"$VULKAN_HEADERS"} $G/vk.cc $G/host.cc -o $T/host -ldl
[ -z "$MOCK" ] || { cc -g -O1 -shared -fPIC -w $G/mock.c -o $T/mock.so -ldl -lpthread; export LD_PRELOAD="$PWD/$T/mock.so" MESA_LOG=file; }
exec $T/host "$@"
