#!/bin/sh
# Build the software Vulkan driver for aarch64 musl. See docs/pixel.md.
set -e
cd "$(dirname "$0")/../.."
. tools/env.sh
set -u
: "${LVP_MESA:?Mesa git repository}" "${LVP_DRM:?libdrm source directory}" "${LVP_LIBS:?AArch64 musl usr/lib directory}"
B=${LVP_BUILD:-"$PWD/build/lavapipe"}
mkdir -p "$B"
B=$(cd "$B" && pwd)
M="$B/mesa"
python3 drivers/mesa/prepare-lavapipe.py "$B" "$SYSROOT" "$LVP_MESA" "$LVP_LIBS" "${LVP_EXTRA:-$LVP_LIBS}"
export PKG_CONFIG_PATH=''
if [ ! -e "$B/drm-build/build.ninja" ]; then
    meson setup "$B/drm-build" "$LVP_DRM" --cross-file "$B/cross.ini" --prefix "$B/drm" --libdir lib --wrap-mode=nodownload \
        -Dbuildtype=release -Ddefault_library=static -Dauto_features=disabled -Dtests=false -Dinstall-test-programs=false
fi
ninja -C "$B/drm-build" -j"${JOBS:-8}" install
if [ ! -e "$B/out/build.ninja" ]; then
    meson setup "$B/out" "$M" --cross-file "$B/cross.ini" --wrap-mode=nodownload -Dforce_fallback_for=llvm \
        -Dbuildtype=release -Dcpp_eh=none -Db_ndebug=true -Dplatforms= -Dvulkan-drivers=swrast -Dgallium-drivers= -Dopengl=false -Dglx=disabled -Dgbm=disabled \
        -Dgles1=disabled -Dgles2=disabled -Degl=disabled -Dglvnd=disabled -Dllvm=enabled -Dshared-llvm=disabled -Dshader-cache=enabled \
        -Dshader-cache-max-size=256M -Dzstd=disabled -Dzlib=disabled -Dexpat=disabled -Dxmlconfig=disabled \
        -Dlibunwind=disabled -Dvalgrind=disabled -Dbuild-tests=false -Dvideo-codecs= -Dtools= -Dvulkan-icd-dir=x
fi
SO=src/gallium/targets/lavapipe/libvulkan_lvp.so
ninja -C "$B/out" -j"${JOBS:-8}" "$SO"
llvm-strip --strip-unneeded -o "$B/vulkan.lvp.so" "$B/out/$SO"
llvm-nm -D --defined-only "$B/vulkan.lvp.so" | grep -q ' T vk_icdGetInstanceProcAddr$'
needed=$(llvm-readelf -d "$B/vulkan.lvp.so" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p')
case "$needed" in libc.musl-aarch64.so.1|libc.so) ;; *) echo "Unexpected dependencies: $needed" >&2; exit 1 ;; esac
mkdir -p build
cp "$B/vulkan.lvp.so" build/vulkan.lvp.so
sha256sum build/vulkan.lvp.so
