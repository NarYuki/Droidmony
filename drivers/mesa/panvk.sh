#!/bin/sh
# builds PanVK, Mesa's Vulkan driver for Mali and Immortalis, with what panvk.patch adds: it talks to Arm's own kernel driver (/dev/mali0, kbase with a command stream frontend), the one phones have
#   MESA=GIT_CHECKOUT sh drivers/mesa/panvk.sh host        for this computer: build/vulkan.panvk.host.so, and the shader tools that the other needs
#   MESA=GIT_CHECKOUT sh drivers/mesa/panvk.sh android     for Android's C library, for tests/gpu: build/vulkan.panvk.android.so. Needs the NDK and DRM=, a source tree of libdrm 2.4.133
# mesa.sh calls it for HarmonyOS' (sh drivers/mesa/panvk.sh ohos): build/vulkan.mali.so. Needs DRM= too
# Mesa as for mesa.sh. Needed besides: LLVM with clang and libclc, SPIRV-LLVM-Translator, SPIRV-Tools, libdrm, glslangValidator
set -e; cd "$(dirname "$0")"; H=$PWD; R=$(cd "$H/../.." && pwd); cd "$R"; . tools/env.sh; mkdir -p build/panvk; W=${PANVK_BUILD:-$R/build/panvk}; COMMIT=3942883ac0861246d0e275082177530b51612afc
if [ ! -d "$W/mesa" ]; then [ -n "$MESA" ] || { echo "MESA= names a git checkout of Mesa"; exit 1; }; rm -rf "$W/mesa.new"; mkdir -p "$W/mesa.new"; git -C "$MESA" archive $COMMIT | tar -xf - -C "$W/mesa.new"; cat "$H/mesa.patch" "$H/panvk.patch" | patch -s -p1 -d "$W/mesa.new"; mv "$W/mesa.new" "$W/mesa"; fi
setup() { d=$1; shift; [ -f "$W/$d/build.ninja" ] || meson setup "$W/$d" "$W/mesa" --wrap-mode=nodownload -Dbuildtype=release -Dplatforms= -Dgallium-drivers= -Dvulkan-drivers=panfrost -Dpanfrost-rust=false -Dopengl=false -Dglx=disabled -Degl=disabled -Dgbm=disabled -Dgles1=disabled -Dgles2=disabled -Dzstd=disabled -Dvalgrind=disabled -Dlibunwind=disabled -Dbuild-tests=false -Dvideo-codecs= -Dtools= "$@" > "$W/setup.log" 2>&1 || { tail -5 "$W/setup.log"; exit 1; }; }
make() { d=$1; shift; ninja -C "$W/$d" "$@" > "$W/make.log" 2>&1 || { grep -E 'error|FAILED' "$W/make.log" | cut -c1-300 | head; exit 1; }; }
# libdrm as a static library, with the pkg-config file that Mesa looks for
drm() { [ -d "$W/drm.$1" ] && return; [ -d "$DRM" ] || { echo "DRM= names a source tree of libdrm 2.4.133"; exit 1; }; rm -rf "$W/drm.build"; off=; for x in intel radeon amdgpu nouveau vmwgfx freedreno vc4 etnaviv man-pages cairo-tests valgrind; do off="$off -D$x=disabled"; done; meson setup "$W/drm.build" "$DRM" --cross-file "$2" --prefix="$W/drm.$1" --libdir=lib -Ddefault_library=static -Dbuildtype=release -Dtests=false $off > "$W/drm.log" 2>&1 && ninja -C "$W/drm.build" install >> "$W/drm.log" 2>&1 || { rm -rf "$W/drm.$1"; tail -5 "$W/drm.log"; exit 1; }; }
SO=src/panfrost/vulkan/libvulkan_panfrost.so; TOOLS="src/compiler/clc/mesa_clc src/compiler/spirv/vtn_bindgen2 src/panfrost/clc/panfrost_compile"
setup host -Dllvm=enabled -Dshared-llvm=enabled -Dmesa-clc=enabled -Dinstall-mesa-clc=true -Dprecomp-compiler=enabled -Dinstall-precomp-compiler=true -Dstatic-libclc=all; make host $TOOLS; mkdir -p "$W/bin"; for x in $TOOLS; do ln -sf "$W/host/$x" "$W/bin/"; done; export PATH="$W/bin:$PATH"
case $1 in
host) make host $SO; cp "$W/host/$SO" build/vulkan.panvk.host.so; ls -la build/vulkan.panvk.host.so;;
android) need "the Android NDK" "$NDKBIN"
  cat > "$W/android.ini" <<I
[binaries]
c = ['$NDKBIN/aarch64-linux-android31-clang']
cpp = ['$NDKBIN/aarch64-linux-android31-clang++']
ar = '$NDKBIN/llvm-ar'
strip = '$NDKBIN/llvm-strip'
pkg-config = 'pkg-config'
[properties]
pkg_config_libdir = '$W/drm.android/lib/pkgconfig'
[built-in options]
c_args = ['-Wno-everything','-DMESA_OWN_LIBSYNC','-idirafter','$W/mesa/include/android_stub']
cpp_args = ['-Wno-everything','-DMESA_OWN_LIBSYNC','-idirafter','$W/mesa/include/android_stub']
c_link_args = ['-Wl,--build-id=sha1','-Wl,-z,max-page-size=16384','-static-libstdc++','-llog']
cpp_link_args = ['-Wl,--build-id=sha1','-Wl,-z,max-page-size=16384','-static-libstdc++','-llog']
[host_machine]
system = 'android'
cpu_family = 'aarch64'
cpu = 'armv8'
endian = 'little'
I
  drm android "$W/android.ini"
  setup android --cross-file "$W/android.ini" -Db_ndebug=false -Dllvm=disabled -Dmesa-clc=system -Dprecomp-compiler=system -Dexpat=disabled -Dxmlconfig=disabled -Dshader-cache=disabled; make android $SO; cp "$W/android/$SO" build/vulkan.panvk.android.so; ls -la build/vulkan.panvk.android.so;;
ohos) [ -f "$W/cross.ini" ] || { echo "mesa.sh calls this"; exit 1; }
  { sed "s|^pkg-config = .*|pkg-config = 'pkg-config'|" "$W/cross.ini"; printf "[properties]\npkg_config_libdir = '%s'\n" "$W/drm.ohos/lib/pkgconfig"; } > "$W/mali.ini"; drm ohos "$W/mali.ini"
  setup outmali --cross-file "$W/mali.ini" -Db_ndebug=true -Dllvm=disabled -Dmesa-clc=system -Dprecomp-compiler=system -Dexpat=disabled -Dxmlconfig=disabled -Dzlib=disabled -Dshader-cache=enabled -Dshader-cache-max-size=256M; make outmali $SO; cp "$W/outmali/$SO" build/vulkan.mali.so; ls -la build/vulkan.mali.so;;
*) echo "host or android"; exit 1;;
esac
