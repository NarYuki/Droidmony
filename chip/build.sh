#!/bin/sh
# The security chip as software: HUKS' key engine, PIN storage and user authentication, from OpenHarmony's public sources (chip/fetch.sh). Output build/chip/*.so. Needs Docker, and in build/sysroot/firmware
# seven libraries of the user's own firmware to link against (docs/building.md); none of them is copied into the result.
set -e; cd "$(dirname "$0")/.."; . tools/env.sh; for l in libcrypto_openssl.z.so libsec_shared.z.so libutils.z.so libc++.so libbegetutil.z.so libhilog.so ld-musl-aarch64.so.1; do need "a library of the firmware" "$SYSROOT/firmware/$l"; done
[ -d build/chip/src/libcxx ] || sh chip/fetch.sh
docker build -q -t droidmony-chip chip > /dev/null
docker run --rm -v "$PWD:/src" -v "$(cd "$SYSROOT/firmware" && pwd):/firmware:ro" -w /src droidmony-chip sh -c 'sh chip/gen.sh && sh chip/build_huks.sh && sh chip/build_auth.sh user_auth && sh chip/build_auth.sh pin_auth'
