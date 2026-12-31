#!/usr/bin/env python3
"""Synthetic timing checks. When FFmpeg is present, exercise the real decoder too."""
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from motion_report import analyze, samples


def check_timing():
    # Adjacent repeats, a camera PTS hole, then a run cut off by the window.
    rows = [(0, 0), (8000, 3), (16000, 0), (24000, .5), (32000, 1),
            (72000, 0), (80000, 1), (88000, 0)]
    r = analyze(rows, trace=True)
    assert r["sample_interval_ms"]["p99"] == 40
    assert r["sampling_gaps"]["total_ms"] == 40
    assert r["sampling_gaps"]["span_pct"] == 45.455
    assert r["sampling_gaps"]["different_endpoints"] == 0
    assert r["similar_runs"]["total_ms"] == 24 and r["similar_pairs"] == 3
    assert r["zero_diff_pairs"] == 2 and r["changed_pairs"] == 3
    assert r["changed_runs"]["total_ms"] == 24 and r["changed_runs"]["count"] == 3
    assert r["similar_runs_between_changes"]["longest_ms"] == 16
    assert r["change_intervals"] == 1 and r["change_interval_ms"]["p95"] == 24
    assert r["trace"][4] == [72, 40, 0, "gap"]
    assert analyze(rows, threshold=0)["similar_pairs"] == 2
    idle = analyze([(i * 16667, 0) for i in range(61)])
    assert idle["below_target_sampling"] and idle["similar_runs"]["count"] == 1
    assert idle["similar_runs_between_changes"]["count"] == 0
    assert idle["change_interval_ms"] is None
    continuous = analyze([(i * 8333, 5) for i in range(121)])
    assert not continuous["below_target_sampling"]
    assert continuous["changed_runs"]["longest_ms"] == continuous["span_ms"]
    assert continuous["change_interval_ms"]["p99"] == 8.333
    # A sparse recording can have changing endpoints on every frame but
    # cannot establish whether 120 Hz motion occurred between those samples.
    sparse = analyze([(i * 40000, 5) for i in range(11)], gap_ms=12.5)
    assert sparse["sampling_gaps"]["span_pct"] == 100
    assert sparse["sampling_gaps"]["different_endpoints"] == 10
    assert sparse["changed_pairs"] == sparse["similar_pairs"] == 0
    assert sparse["change_interval_ms"] is None
    fixed = analyze([(0, 0), (12500, 1), (25001, 1)], gap_ms=12.5)
    assert fixed["changed_pairs"] == fixed["sampling_gaps"]["count"] == 1
    for bad_gap in (0, -1, float("inf"), float("nan")):
        try:
            analyze(rows, gap_ms=bad_gap)
        except ValueError:
            continue
        raise AssertionError("accepted invalid gap cutoff")
    for bad in ([], rows[:1], rows[:2][::-1], rows + rows[-1:]):
        try:
            analyze(bad)
        except ValueError:
            continue
        raise AssertionError("accepted invalid timestamps")


def check_decoder():
    with TemporaryDirectory() as tmp:
        path = Path(tmp) / "sample.nut"
        # Chroma-only movement on the left, static right. Insert a PTS hole.
        data = b"".join(bytes([128]) * 128 + (bytes([u]) * 8 + bytes([128]) * 8) * 8
                        + bytes([128]) * 128 for u in [128, 160, 160, 160, 128, 160, 128, 160])
        subprocess.run(["ffmpeg", "-v", "error", "-f", "rawvideo", "-pixel_format", "yuv444p",
                        "-video_size", "16x8", "-framerate", "120", "-i", "-",
                        "-vf", r"setpts=PTS+3*gte(N\,5)", "-fps_mode", "passthrough",
                        "-c:v", "ffv1", str(path)], input=data, check=True)
        _, left = samples(path, 0, None, (0, 0, 8, 8))
        r = analyze(left)
        assert len(left) == 8 and r["sampling_gaps"]["count"] == 1
        assert r["changed_pairs"] == 4 and r["similar_pairs"] == 2
        assert r["similar_runs_between_changes"]["longest_ms"] == 16.667
        _, right = samples(path, .008, .03, (8, 0, 8, 8))
        assert len(right) == 3 and analyze(right)["zero_diff_pairs"] == 2


if __name__ == "__main__":
    check_timing()
    print("Motion timing: repeats, sampling gaps, static scenes, boundaries and invalid PTS OK")
    if shutil.which("ffmpeg") and shutil.which("ffprobe"):
        check_decoder()
        print("FFmpeg: chroma-only motion, ROI, time window and variable PTS OK")
