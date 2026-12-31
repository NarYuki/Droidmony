#!/usr/bin/env python3
"""Inspect a local recording with FFmpeg and ffprobe, using only the video track.

Choose a single interaction, for example --start 2.4 --end 4 --roi 240,0,864,360.
Times are seconds from the first video frame. ROI coordinates are encoded pixels
before any rotation. Use an area that should move, excluding clocks and counters.
For a fixed cadence comparison, choose the same --gap-ms across windows, e.g.
12.5 for 1.5 periods at 120 Hz. Otherwise the cutoff adapts to each window.
"""
import argparse
import json
import math
from pathlib import Path
import subprocess


def samples(path, start, end, roi):
    if not path.is_file():
        raise ValueError("expected a local video file")
    source = ["-protocol_whitelist", "file", "-i", str(path.resolve())]
    probe = subprocess.check_output(["ffprobe", "-v", "error", *source, "-select_streams", "V:0",
                                     "-show_entries", "stream=width,height", "-of", "json"])
    streams = json.loads(probe)["streams"]
    if not streams:
        raise ValueError("no video stream")
    width, height = streams[0]["width"], streams[0]["height"]
    if roi is None:
        roi = (0, 0, width, height)
    x, y, w, h = roi
    if min(x, y) < 0 or min(w, h) <= 0 or x + w > width or y + h > height:
        raise ValueError("ROI exceeds the encoded image")
    # Measure time and pixel differences in the same filter chain, before
    # muxing. A second timestamp pass could get out of step on a damaged clip.
    trim = f"trim=start={start:.6f}" + (f":end={end:.6f}" if end is not None else "")
    filters = ["settb=AVTB", "setpts=PTS-STARTPTS", trim, f"crop={w}:{h}:{x}:{y}:exact=1",
               "scale=256:144:flags=area", "format=yuv444p", "metadata=delete",
               "signalstats", "metadata=print:file=-"]
    cmd = ["ffmpeg", "-nostdin", "-v", "error", "-xerror", "-filter_threads", "1",
           "-noautorotate", *source,
           "-map", "0:V:0", "-vf", ",".join(filters), "-an", "-sn", "-dn",
           # The null output must also preserve the filter time base. Using an
           # average rate here can round consecutive VFR timestamps together.
           "-fps_mode", "passthrough", "-enc_time_base", "1:1000000", "-f", "null", "-"]
    frames, diff = [], []
    pts = None
    with subprocess.Popen(cmd, stdout=subprocess.PIPE) as proc:
        for line in proc.stdout:
            if line.startswith(b"frame:"):
                if pts is not None or b"pts:" not in line:
                    raise ValueError("incomplete frame metadata")
                pts = int(line.split(b"pts:", 1)[1].split()[0])
                diff = []
            elif line.startswith((b"lavfi.signalstats.YDIF=", b"lavfi.signalstats.UDIF=",
                                  b"lavfi.signalstats.VDIF=")):
                diff.append(float(line.split(b"=")[1]))
                if len(diff) == 3:
                    if pts is None or not all(0 <= x <= 255 for x in diff):
                        raise ValueError("invalid frame metadata")
                    frames.append((pts, max(diff)))
                    pts = None
        if proc.wait() or pts is not None:
            raise ValueError("video decode failed")
    return roi, frames


def stats(times):
    values = sorted(times)
    if not values:
        return None
    return {name: values[math.ceil(q * len(values)) - 1] / 1000
            for name, q in (("p50", .50), ("p95", .95), ("p99", .99), ("max", 1))}


def analyze(frames, threshold=.5, target_hz=120, trace=False, gap_ms=None):
    """Use microsecond PTS. Each interval is either unsampled, similar, or changed."""
    if len(frames) < 2:
        raise ValueError("need at least two frames in the selected window")
    intervals = [b[0] - a[0] for a, b in zip(frames, frames[1:])]
    if min(intervals) <= 0:
        raise ValueError("expected strictly increasing video PTS")
    spacing = stats(intervals)
    if gap_ms is not None and not 0 < gap_ms < math.inf:
        raise ValueError("invalid sampling gap cutoff")
    gap_us = spacing["p50"] * 1500 if gap_ms is None else gap_ms * 1000
    span = sum(intervals)
    gaps, holds, motion, changes, timeline = [], [], [], [], []
    changed = repeated = zero = gap_changes = 0
    last_change = hold_start = None
    for (pts, diff), delta in zip(frames[1:], intervals):
        gap = delta > gap_us
        same = not gap and diff <= threshold
        if hold_start is not None and not same:
            holds.append((hold_start, pts - delta, last_change is not None and not gap))
            hold_start = None
        if gap:
            gaps.append((pts - delta, pts))
            gap_changes += diff > threshold
            last_change = None
        elif same:
            repeated += 1
            zero += diff == 0
            if hold_start is None:
                hold_start = pts - delta
        else:
            changed += 1
            if motion and motion[-1][1] == pts - delta:
                motion[-1] = (motion[-1][0], pts)
            else:
                motion.append((pts - delta, pts))
            if last_change is not None:
                changes.append(pts - last_change)
            last_change = pts
        if trace:
            timeline.append([pts / 1000, delta / 1000, diff,
                             "gap" if gap else "similar" if same else "changed"])
    if hold_start is not None:
        holds.append((hold_start, frames[-1][0], False))

    def runs(items):
        longest = sorted(items, key=lambda pair: pair[1] - pair[0], reverse=True)[:10]
        return dict(count=len(items), total_ms=sum(b - a for a, b, *_ in items) / 1000,
                    longest_ms=(longest[0][1] - longest[0][0]) / 1000 if longest else 0,
                    top=[dict(start_ms=a / 1000, end_ms=b / 1000, duration_ms=(b - a) / 1000)
                         for a, b, *_ in longest])

    gap_summary = runs(gaps)
    gap_summary["span_pct"] = round(100 * sum(b - a for a, b in gaps) / span, 3)
    gap_summary["different_endpoints"] = gap_changes
    report = dict(samples=len(frames), start_ms=frames[0][0] / 1000, span_ms=span / 1000,
                  sample_hz=round(len(intervals) * 1e6 / span, 3), sample_interval_ms=spacing,
                  target_hz=target_hz, below_target_sampling=spacing["p50"] > 1050 / target_hz,
                  gap_above_ms=gap_us / 1000, sampling_gaps=gap_summary,
                  threshold=threshold, changed_pairs=changed, similar_pairs=repeated,
                  zero_diff_pairs=zero, similar_runs=runs(holds), changed_runs=runs(motion),
                  similar_runs_between_changes=runs([run for run in holds if run[2]]),
                  change_intervals=len(changes), change_interval_ms=stats(changes),
                  notes=[
                      "Recording PTS sets the time resolution. Sample Hz cannot establish display FPS.",
                      "Below-target sampling means median spacing exceeds the target period by over 5%.",
                      "Differences are max(YDIF, UDIF, VDIF), mean absolute changes on 256x144 8-bit planes.",
                      "Crop to the moving region. Small motions can be diluted, and camera noise can hide repeats.",
                      "Similar pairs include still content and slow motion. Durations span observed samples only.",
                      "Gaps break runs. Different endpoints cannot tell us what happened in between.",
                      ("Gap cutoff is 1.5x median sample spacing." if gap_ms is None
                       else "Gap cutoff is fixed by --gap-ms."),
                      "Change intervals include stillness between changes. Use a known continuous-motion window."
                  ])
    if trace:
        report["columns"] = ["pts_ms", "interval_ms", "difference", "classification"]
        report["trace"] = timeline
    return report


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("video", type=Path)
    p.add_argument("--start", type=float, default=0, help="inclusive seconds")
    p.add_argument("--end", type=float, help="exclusive seconds")
    p.add_argument("--roi", help="X,Y,W,H in encoded pixels")
    p.add_argument("--threshold", type=float, default=.5, help="maximum similar difference (0-255)")
    p.add_argument("--target-hz", type=float, default=120, help="sampling comparison only")
    p.add_argument("--gap-ms", type=float, help="break runs above this spacing (default 1.5x median)")
    p.add_argument("--trace", action="store_true", help="include one row per observed pair")
    args = p.parse_args()
    if not 0 <= args.start < math.inf or (args.end is not None and not args.start < args.end < math.inf):
        p.error("invalid time window")
    if not 0 <= args.threshold <= 255 or not 0 < args.target_hz < math.inf:
        p.error("invalid threshold or target frequency")
    if args.gap_ms is not None and not 0 < args.gap_ms < math.inf:
        p.error("invalid sampling gap cutoff")
    try:
        region = tuple(map(int, args.roi.split(","))) if args.roi is not None else None
        region, frames = samples(args.video, args.start, args.end, region)
        print(json.dumps(dict(roi_xywh=region, **analyze(frames, args.threshold, args.target_hz,
                                                        args.trace, args.gap_ms)), indent=2))
    except (OSError, subprocess.CalledProcessError, ValueError) as exc:
        p.error(str(exc))
