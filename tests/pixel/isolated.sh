#!/system/bin/sh
# Run in a disposable Android shell directory with a matching library-only
# fixture. Do not point this at an installed app's files or a bootable root.
set -eu
usage() {
    echo 'usage: sh isolated.sh [--renderer] gralloc-guest|subpass-check|gles-test|text-check|rsarrow|media-check [args ...]' >&2
    exit 2
}
here=$(pwd -P)
case "$here" in /data/local/tmp/?*) ;; *) echo 'Use a private subdirectory of /data/local/tmp' >&2;exit 2 ;; esac
[ "$(realpath root)" = "$here/root" ] || exit 2
for name in root/data root/init root/system/bin/init; do
    if [ -e "$name" ]; then echo 'Refusing a bootable or populated container' >&2; exit 2; fi
done
dir=$here
unset MSH_TEST_RENDERER
if [ "${1:-}" = --renderer ]; then
    shift
    dir=$here/renderer
    [ "$(realpath renderer)" = "$dir" ] || exit 2
    export MSH_TEST_RENDERER=1
fi
case "${1:-}" in gralloc-guest|subpass-check|gles-test|text-check|rsarrow|media-check) ;; *) usage ;; esac
# MediaCodec needs an Android application with an active framework thread pool.
if [ "$1" = media-check ] && [ "${2:-}" != 2 ]; then
    echo 'For an encoder or decoder use the isolated display test APK. Use 2 for synthetic sampling.' >&2
    exit 2
fi
for name in ./pixel-allocator ./msh "root/system/bin/$1" "$dir/libpixelvk.so"; do
    [ -x "$name" ] || { echo "Missing $name" >&2; exit 2; }
done
work=$(mktemp -d "$here/isolated.XXXXXXXX")
trap 'rm -f "$work/result" "$work/guest"; rmdir "$work"' EXIT
(
    sleep 0.3
    code=0
    timeout 22 env MSH_PIXEL_GPU=android MESA_LOG_LEVEL=warning \
        LD_LIBRARY_PATH=/system/lib64:/vendor/lib64/passthrough:/vendor/lib64/passthrough/indirect:/vendor/lib64 \
        ./msh "$here/root" "/system/bin/$1" "$@" >"$work/guest" 2>&1 || code=$?
    echo "$code" >"$work/result"
    echo done
) | env LD_LIBRARY_PATH="$dir" ./pixel-allocator "$dir/libscreen.so"
cat "$work/guest"
test "$(cat "$work/result")" = 0
