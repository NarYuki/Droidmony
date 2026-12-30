#!/usr/bin/env python3
"""Summarize one or more independent SurfaceFlinger --latency samples.

One file per motion interval. The file must contain the rows after the
baseline snapshot. Overlapping polls may repeat rows. Do not concatenate
unrelated gestures or layers into one interval. An optional WINDOW_NS pair
restricts the analysis without discarding the full history needed to verify
continuity. Both bounds are inclusive and use the same monotonic clock.
"""
import argparse
import json
import math
from pathlib import Path


def read_capture(lines):
    """Read raw rows or one marked capture, preserving overlaps for validation."""
    rows = set()
    start = last_poll = previous = window = None
    finished = False
    current = set()

    def finish_poll():
        if not current:
            raise ValueError("empty display history, repeat this sample")
        if previous is not None and previous.isdisjoint(current):
            raise ValueError("non-overlapping display histories, repeat this sample")
        return set(current)

    for line in lines:
        cols = line.split()
        if not cols:
            continue
        if finished:
            raise ValueError("unexpected data after capture")
        if cols[0] == "WINDOW_NS":
            if window or start is None or len(cols) != 3 or not all(s.isdecimal() for s in cols[1:]):
                raise ValueError("expected one pair of monotonic window timestamps")
            window = tuple(map(int, cols[1:]))
            if not start <= window[0] < window[1]:
                raise ValueError("empty window or earlier than capture")
            continue
        if cols[0] in {"START_NS", "POLL_NS", "END_NS"}:
            if len(cols) != 2 or not cols[1].isdecimal():
                raise ValueError("expected monotonic timestamp")
            stamp = int(cols[1])
            if cols[0] == "START_NS":
                if start is not None or rows:
                    raise ValueError("use one capture interval per file")
                start = last_poll = stamp
            elif cols[0] == "POLL_NS":
                if last_poll is None or not 0 < stamp - last_poll <= 500_000_000:
                    raise ValueError("poll gap may exceed the display history, repeat this sample")
                if last_poll != start:
                    previous = finish_poll()
                current.clear()
                last_poll = stamp
            else:
                if last_poll == start or stamp <= last_poll:
                    raise ValueError("expected an end timestamp after polling")
                finish_poll()
                if window and window[1] > stamp:
                    raise ValueError("window later than capture")
                if any(t > stamp for _, t in rows):
                    raise ValueError("display time later than capture end")
                finished = True
            continue
        if len(cols) != 3 or not all(n.isdecimal() for n in cols):
            if start is not None and not (len(cols) == 1 and cols[0].isdecimal()):
                raise ValueError("unexpected data in marked display trace")
            continue
        if start is not None and last_poll == start:
            raise ValueError("missing poll marker")
        requested, actual, _ = map(int, cols)
        if not 0 < actual < 2**63 - 1:
            continue
        # Include the history from before the measured window for overlap
        # checks only. Never count a timestamp twice or join disjoint bursts.
        current.add((requested, actual))
        if start is None or actual >= start:
            rows.add((requested, actual))
    if start is not None and not finished:
        raise ValueError("incomplete capture")
    if window:
        rows = {(r, a) for r, a in rows if window[0] <= a <= window[1]}
    times = sorted({actual for _, actual in rows})
    if len(times) < 2:
        raise ValueError("sample needs at least two distinct display timestamps")
    return start, times, len(rows) - len(times)


def parse(lines):
    _, times, merged = read_capture(lines)
    return merged, [b - a for a, b in zip(times, times[1:])]


def summarize(samples, hz=120):
    if hz < 1:
        raise ValueError("positive refresh rate required")
    merged = sum(count for count, _ in samples)
    gaps = sorted(delta for _, values in samples for delta in values)
    elapsed = sum(gaps)
    if not elapsed:
        raise ValueError("empty sample")
    q = lambda fraction: round(gaps[math.ceil(fraction * len(gaps)) - 1] / 1e6, 3)
    return dict(samples=len(samples), distinct=len(gaps) + len(samples), merged=merged,
                duration_ms=round(elapsed / 1e6, 2), fps=round(len(gaps) * 1e9 / elapsed, 2),
                median_ms=q(.5), p95_ms=q(.95), p99_ms=q(.99), maximum_ms=q(1),
                long_intervals=sum(x > 1.5e9 / hz for x in gaps))


def self_test():
    first = parse(["8333333", "0 0 0", "1 1000 1", "1 1000 1", "2 1000 0",
                   "3 8334333 5", "4 25001000 0", "5 9223372036854775807 1"])
    assert first == (1, [8333333, 16666667])
    r = summarize([first, (0, [8333333])])
    assert r["distinct"] == 5 and r["merged"] == 1 and r["fps"] == 90
    assert r["long_intervals"] == 1 and r["maximum_ms"] == 16.667
    marked = ["START_NS 9000", "POLL_NS 10400", "1 8000 1", "2 10000 2", "3 18000 3", "END_NS 19000"]
    assert parse(marked) == (0, [8000])
    tail = ["POLL_NS 20500", "1 8000 1", "3 18000 3", "4 28000 4", "END_NS 31000"]
    assert parse(marked[:-1] + tail) == (0, [8000, 10000])
    assert parse(marked[:-1] + ["WINDOW_NS 18000 28000"] + tail) == (0, [10000])
    for bad in (marked[:-1] + ["WINDOW_NS 0 20000"] + tail,
                marked[:-1] + ["WINDOW_NS 9000 32000"] + tail,
                marked[:-1] + ["WINDOW_NS 20000 28000"] + tail,
                marked[:-1] + ["WINDOW_NS 9000 28000"] * 2 + tail,
                marked[:-1], marked[:1] + ["POLL_NS 510000000"] + marked[2:],
                marked[:-1] + [tail[0]] + tail[-2:], marked[:1] + marked[2:],
                marked[:-1] + ["END_NS 17999"], marked * 2, marked[:2] + marked[-1:],
                marked[:-1] + ["layer unavailable", marked[-1]]):
        try:
            parse(bad)
        except ValueError:
            continue
        raise AssertionError("partial capture accepted")
    print("Presentation timing OK: overlaps, merges, pending rows, gaps, weighting")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--hz", type=int, default=120)
    parser.add_argument("--test", action="store_true")
    parser.add_argument("files", type=Path, nargs="*")
    args = parser.parse_args()
    if args.test:
        self_test()
    if args.files:
        result = summarize([parse(f.read_text(encoding="utf-8-sig").splitlines())
                            for f in args.files], args.hz)
        print(json.dumps(result))
    elif not args.test:
        parser.error("provide at least one input file")
