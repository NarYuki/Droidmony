#!/system/bin/sh
# Run as the ADB shell with the Pixel guest visible. No input is injected.
# Begin scrolling a test page before running this and continue until it exits.
# Put the frame-clock binary alongside this script.
set -eu
cd -- "$(dirname "$0")"
count=${1:-12}
case "$count" in *[!0-9]*|'') echo 'expected a poll count from 1 to 240' >&2; exit 1 ;; esac
[ "$count" -ge 1 ] && [ "$count" -le 240 ] || exit 1
focused() {
    dumpsys window | grep 'mCurrentFocus=' | grep -qF 'moe.n4tsu.ash.pixel/moe.n4tsu.ash.Main' &&
        dumpsys window policy | grep -q 'inputRestricted=false'
}
focused || { echo 'Please foreground Droidmony Pixel' >&2; exit 2; }
id=$(dumpsys SurfaceFlinger --list | grep -oE 'msh layer#[0-9]+' | sort -t'#' -k2n | head -1)
[ -n "$id" ] || { echo 'Missing guest layer' >&2; exit 2; }
now=$(./frame-clock)
echo "START_NS $now"
while [ "$count" -gt 0 ]; do
    sleep 0.26
    echo "POLL_NS $(./frame-clock)"
    dumpsys SurfaceFlinger --latency "$id"
    count=$((count-1))
done
focused || { echo 'Guest lost focus' >&2; exit 2; }
echo "END_NS $(./frame-clock)"
