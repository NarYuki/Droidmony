#!/bin/sh
# pack.sh OUT: Droidmony's own files for the app (tar, packed): root/ for both kinds of HarmonyOS, phone/ and pc/ for one, recovery/, and the numbers the C library's patch needs. Read by Firmware.kt
set -e; cd "$(dirname "$0")/.."; X=$(mktemp -d); trap 'rm -rf "$X"' EXIT; for k in phone pc; do sh tools/stage.sh $X/s$k $k; mv $X/s$k/root $X/$k; done; mkdir -p $X/root $X/recovery/lib64 $X/numbers
(cd $X/phone; find . -type f -o -type l) | while read -r f; do if [ -L "$X/phone/$f" ]; then [ "$(readlink "$X/phone/$f")" = "$(readlink "$X/pc/$f" 2>/dev/null)" ] || continue; else cmp -s "$X/phone/$f" "$X/pc/$f" || continue; fi; mkdir -p "$X/root/$(dirname "$f")"; mv "$X/phone/$f" "$X/root/$f"; rm "$X/pc/$f"; done
cp build/libmsh_recovery.so $X/recovery/lib64/; cp build/msh.entry $X/numbers/entry; cp runtime/calls.h $X/numbers/calls
# The app checks the actual files after an upgrade and before starting init.
# Keep this outside the guest tree. Order matches PixelGraphics.java.
if [ "${PIXEL:-0}" = 1 ]; then
  (cd "$X" && python3 - <<'PY'
import hashlib, os
for name in ('libdisplay_composer_vdi_impl.z.so',
             'passthrough/indirect/libdisplay_buffer_vdi_impl.z.so',
             'passthrough/vulkan.msh.so', 'passthrough/vulkan.lvp.so', 'passthrough/vulkan.g4.so',
             'libhdi_sensor_impl.z.so', 'libhdi_vibrator_impl.z.so', 'vendorGnssAdapter.so'):
    rel = 'vendor/lib64/' + name
    path = ('phone/' + rel) if os.path.isfile('phone/' + rel) else ('root/' + rel)
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(131072), b''):
            h.update(chunk)
    print(h.hexdigest())
PY
  ) > "$1.pixel"
else
  rm -f "$1.pixel"
fi
# the same files give the same archive: a container is upgraded when it differs
(cd $X && find . -name .DS_Store -delete; find . -exec touch -h -t 202001010000 {} +; find root phone pc recovery numbers | LC_ALL=C sort | COPYFILE_DISABLE=1 "$(command -v bsdtar || echo tar)" -cf - --format ustar --uid 0 --gid 0 --uname '' --gname '' -n -T - | gzip -9n) > "$1"; ls -la "$1"
