#!/bin/sh
# Optional phone drivers. drivers/build.sh prepares the linker stubs.
set -eu
cd "$(dirname "$0")/../.."
. tools/env.sh
need "the driver's stubs" build/o/drivers/libc++.so
mkdir -p build/pixel-devices
S=$SYSROOT; T=build/o/drivers
F="clang++ -target aarch64-linux-musl -nostdinc -nostdinc++ -isystem $S/cl -isystem $S/include -I$S/vulkan -Idrivers -Iprotocol -march=armv8.2-a -mno-outline-atomics -O2 -fPIC -fno-exceptions -fno-rtti -fno-stack-protector -fno-threadsafe-statics -fvisibility=hidden -std=c++20 -Wall -Wno-unused -Wno-missing-field-initializers -Wno-parentheses"
for x in motion:sensor touch:vibrator gnss:gnss;do
 name=${x%:*}
 lib=libhdi_${x#*:}_impl.z.so
 if [ "$name" = gnss ];then lib=vendorGnssAdapter.so;fi
 $F -DSYSTEM_NEW -fno-sized-deallocation -c drivers/devices/$name.cc -o "$T/$name.o"
 $LINK -shared -Bsymbolic --eh-frame-hdr -z max-page-size=16384 -soname "$lib" --no-undefined "$T/$name.o" "$T/libhilog.so" "$T/libc++.so" "$S/lib/libc.so" -o build/pixel-devices/$lib
done
