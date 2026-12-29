#!/bin/sh
# builds PanVK, Mesa's Vulkan driver for Mali and Immortalis, with this repository's own support for Arm's kernel driver (/dev/mali0, "kbase"): output build/vulkan.mali.so
# mali.sh builds the same with the patches of panvk-kbase-android. This one waits less: work is handed to the GPU together with all that it has to wait for (kernel queues), nothing of that holds up HarmonyOS' renderer.
# Only GPUs with a command stream frontend (Mali-G710 and later), tried on an Immortalis-G925. own.patch has everything it needs, also what HarmonyOS wants from every driver (../mesa/mesa.patch).
#   sh drivers/mali/own.sh        on Linux only, needs the same as mali.sh
set -e; cd "$(dirname "$0")"; H=$PWD; R=$(cd "$H/../.." && pwd); cd "$R"; . tools/env.sh; S=$(cd "$SYSROOT" && pwd); mkdir -p build/own; W=$R/build/own
MESA=bffd91947efc1932da99aca69fc540d6d4201b0c; DRM=libdrm-2.4.133; SO=src/panfrost/vulkan/libvulkan_panfrost.so; TOOLS="src/compiler/clc/mesa_clc src/compiler/spirv/vtn_bindgen2 src/panfrost/clc/panfrost_compile"
OC=$(dirname "$LLD")/rust-objcopy; mkdir -p "$W/bin" "$W/lib"; ln -sf "$LLD" "$W/bin/ld.lld"; cp drivers/mesa/gnuar "$W/bin/"; chmod 755 "$W/bin/gnuar"
again() { for i in 1 2 3; do "$@" && return; sleep 15; done; return 1; }
quiet() { L=$W/$1.log; shift; "$@" > "$L" 2>&1 || { grep -E 'error|ERROR|FAILED|undefined' "$L" | head -40; tail -25 "$L"; exit 1; }; }
if [ ! -d "$W/mesa" ]; then rm -rf "$W/mesa.new"; git init -q "$W/mesa.new"; again git -C "$W/mesa.new" fetch -q --depth 1 https://gitlab.freedesktop.org/mesa/mesa.git $MESA; git -C "$W/mesa.new" checkout -q $MESA; patch -s -p1 -d "$W/mesa.new" < "$H/own.patch"; mv "$W/mesa.new" "$W/mesa"; fi
NONE="--wrap-mode=nodownload -Dbuildtype=release -Dplatforms= -Dgallium-drivers= -Dvulkan-drivers=panfrost -Dopengl=false -Dgles1=disabled -Dgles2=disabled -Degl=disabled -Dglx=disabled -Dgbm=disabled -Dzstd=disabled -Dvalgrind=disabled -Dlibunwind=disabled -Dbuild-tests=false -Dvideo-codecs= -Dtools="
# the compilers for the driver's own shaders, for the computer
if [ ! -x "$W/host/src/panfrost/clc/panfrost_compile" ]; then rm -rf "$W/host"; quiet host-setup meson setup "$W/host" "$W/mesa" $NONE -Dllvm=enabled -Dshared-llvm=enabled -Dmesa-clc=enabled -Dinstall-mesa-clc=true -Dprecomp-compiler=enabled -Dinstall-precomp-compiler=true -Dstatic-libclc=all; quiet host ninja -C "$W/host" $TOOLS; fi
for x in $TOOLS; do ln -sf "$W/host/$x" "$W/bin/"; done
PKG=pkg-config; PKGDIR=$W/drm/lib/pkgconfig; . "$R/drivers/mesa/cross.sh"
# libdrm: only its declarations and a few helpers are wanted, so it becomes a part of the driver
if [ ! -f "$PKGDIR/libdrm.pc" ]; then rm -rf "$W/libdrm" "$W/drmout"; again git -c advice.detachedHead=false clone -q --depth 1 -b $DRM https://gitlab.freedesktop.org/mesa/libdrm.git "$W/libdrm"; off=; for x in intel radeon amdgpu nouveau vmwgfx freedreno vc4 etnaviv man-pages cairo-tests valgrind; do off="$off -D$x=disabled"; done
  quiet drm-setup meson setup "$W/drmout" "$W/libdrm" --cross-file "$W/cross.ini" --prefix="$W/drm" --libdir=lib -Dbuildtype=release -Ddefault_library=static -Dtests=false $off; quiet drm ninja -C "$W/drmout" install; fi
export PATH="$W/bin:$PATH"
[ -f "$W/out/build.ninja" ] || quiet setup meson setup "$W/out" "$W/mesa" --cross-file "$W/cross.ini" $NONE -Db_ndebug=true -Dmesa-clc=system -Dprecomp-compiler=system -Dllvm=disabled -Dshader-cache=enabled -Dshader-cache-max-size=256M -Dzlib=disabled -Dexpat=disabled -Dxmlconfig=disabled -Dvulkan-icd-dir=x
quiet link ninja -C "$W/out" $SO
DYLD_LIBRARY_PATH=${OC%/lib/rustlib*}/lib LD_LIBRARY_PATH=${OC%/lib/rustlib*}/lib "$OC" --strip-unneeded "$W/out/$SO" "$R/build/vulkan.mali.so"; ls -la "$R/build/vulkan.mali.so"
# musl's library, which it was linked against, has these and HarmonyOS' has not: with one of them missing the driver is not loaded at all
N=$(ls /usr/bin/llvm-nm /usr/lib/llvm-*/bin/llvm-nm 2>/dev/null | head -1); if "$N" -D --undefined-only "$R/build/vulkan.mali.so" | grep -E ' pthread_(cancel|setcancel)'; then echo "HarmonyOS' C library does not have these"; rm "$R/build/vulkan.mali.so"; exit 1; fi
