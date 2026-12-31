#!/usr/bin/env python3
"""Summarize distinct presentations between pairs of monotonic timestamps.

For each NAME pass the path prefix common to NAME.frames and NAME.windows.
Both files contain only integers. Each frame row is "session seq latch_ns
present_ns" and each window row is "start_ns stop_ns". Each file pair
represents a single uninterrupted trace. Never use timestamps from different
clocks, activities or reboots in one trace.
"""
import argparse
import json
import math
from pathlib import Path

from frames import summarize


def numbers(lines, width):
    rows = []
    for line in lines:
        fields = line.split()
        if fields:
            if len(fields) != width or any(not s.isdecimal() for s in fields):
                raise ValueError("expected %d unsigned decimal columns" % width)
            rows.append(tuple(map(int, fields)))
    if not rows:
        raise ValueError("empty input")
    return rows


def read(stem):
    def lines(suffix):
        return Path(str(stem) + suffix).read_text(encoding="utf-8-sig").splitlines()
    return numbers(lines(".frames"), 4), numbers(lines(".windows"), 2)


def extract(rows, windows, tolerate=False):
    """Require continuity, even for diagnostics containing unknown timestamps."""
    previous_seq, previous_time = None, 0
    for epoch, seq, latch, shown in rows:
        if epoch != rows[0][0] or (previous_seq is not None and seq != previous_seq + 1):
            raise ValueError("session change or missing sequence number")
        if not latch or not shown:
            if latch != shown:
                raise ValueError("only one timestamp was reported")
        else:
            if shown < latch or shown < previous_time:
                raise ValueError("out-of-order timestamps")
            previous_time = shown
        previous_seq = seq

    previous_stop = 0
    for start, stop in windows:
        if not previous_stop < start < stop:
            raise ValueError("overlapping or empty measurement windows")
        previous_stop = stop
        valid = [i for i, (_, _, latch, shown) in enumerate(rows)
                 if start <= latch <= shown <= stop]
        if len(valid) < 2:
            raise ValueError("window has fewer than two frames")
        first, last = valid[0], valid[-1]
        # A trace cut through a gesture cannot measure its start or end.
        if first == 0 and rows[0][1] > 1:
            raise ValueError("repeat with more history before the gesture")
        if last == len(rows)-1:
            raise ValueError("record at least one later frame to bound the gesture")
        if (first and not rows[first-1][3]) or not rows[last+1][3]:
            raise ValueError("ambiguous missing event at a window boundary")
        subset = rows[first:last+1]
        unknown = sum(latch == shown == 0 for _, _, latch, shown in subset)
        if unknown + len(valid) != len(subset):
            raise ValueError("window is not contiguous")
        if unknown and not tolerate:
            raise ValueError("missing timestamp, use --diagnostic only for analysis")
        times = [rows[i][3] for i in valid]
        gaps = [b-a for a, b in zip(times, times[1:]) if b > a]
        if not gaps:
            raise ValueError("no distinct presentations")
        # Never invent a timestamp or exclude the duration of a stall.
        yield times[0]-start, unknown, len(times)-1-len(gaps), gaps


def report(traces, hz=120, tolerate=False):
    delays, unknown, samples = [], 0, []
    for rows, windows in traces:
        for delay, missing, merged, gaps in extract(rows, windows, tolerate):
            samples.append((merged, gaps))
            unknown += missing
            delays.append(delay)
    result = summarize(samples, hz)
    delays.sort()
    result.update(unconfirmed=unknown,
                  first_mean_ms=round(sum(delays)/len(delays)/1e6, 3),
                  first_p95_ms=round(delays[math.ceil(.95*len(delays))-1]/1e6, 3),
                  first_max_ms=round(delays[-1]/1e6, 3))
    return result


def self_test():
    r = [(1, 1, 10, 20), (1, 2, 30, 10000000), (1, 3, 50, 10000000),
         (1, 4, 10000001, 20000000), (1, 5, 20000001, 30000000),
         (1, 6, 30000001, 40000000)]
    w = [(25, 30000000)]
    a = report([(r, w)] * 2)
    assert (a["fps"], a["samples"], a["distinct"], a["merged"]) == (100, 2, 6, 2)
    lost = r[:3] + [(1, 4, 0, 0)] + r[4:]
    a = report([(lost, w)], tolerate=True)
    assert a["fps"] == 50 and a["unconfirmed"] == 1 and a["long_intervals"] == 1
    for bad, windows, diagnostic in [
        (lost, w, False), (r[:2] + r[3:], w, True), (r[:-1], w, False),
        (r[1:], w, True), (r, w + w, False),
        ([(1, 1, 0, 0)] + r[1:], w, True), (r + [(2, 7, 1, 1)], w, True),
        (r[:4] + [(1, 5, 1, 100)], w, True)
    ]:
        try:
            report([(bad, windows)], tolerate=diagnostic)
        except ValueError:
            continue
        raise AssertionError("invalid trace accepted")
    print("Gesture windows: idle separation, merge, stall, missing data and boundaries OK")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--test", action="store_true")
    p.add_argument("--diagnostic", action="store_true",
                   help="count reported zeros inside a gesture as unconfirmed, retaining the full gap")
    p.add_argument("--hz", type=int, default=120)
    p.add_argument("prefix", nargs="*", type=Path)
    args = p.parse_args()
    if args.test:
        self_test()
    if args.prefix:
        print(json.dumps(report((read(f) for f in args.prefix), args.hz, args.diagnostic)))
    elif not args.test:
        p.error("specify one or more trace names")
