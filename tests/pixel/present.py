#!/usr/bin/env python3
"""Read PixelPresent raw logcat lines from a PIXEL_PRESENT_TRACE=1 test build."""
import argparse
import json
from pathlib import Path

from frames import summarize


def parse(lines, start=None, stop=None):
    """Use one complete, contiguous window from one presentation session."""
    records = {}
    for line in lines:
        if not line.strip() or line.startswith("---------"):
            continue
        for item in line.split():
            fields = item.split(",")
            if len(fields) != 4 or not all(s.isdecimal() for s in fields):
                raise ValueError("need raw PixelPresent log lines")
            epoch, seq, latched, shown = map(int, fields)
            key = epoch, seq
            if key in records and records[key] != (latched, shown):
                raise ValueError("conflicting records for a frame")
            records[key] = latched, shown
    # Validate the requested window. A dropped splash-screen transaction
    # must not poison a later, complete capture. For a missing timestamp
    # require another known frame to put it outside the window.
    before, after = {}, {}
    for (epoch, seq), (latched, shown) in records.items():
        if start is not None and shown and shown < start:
            before[epoch] = max(before.get(epoch, seq), seq)
        if stop is not None and latched and latched > stop:
            after[epoch] = min(after.get(epoch, seq), seq)
    keys = []
    for key in sorted(records):
        epoch, seq = key
        latched, shown = records[key]
        if start is not None and 0 < latched < start:
            continue
        if stop is not None and shown > stop:
            continue
        if not latched or not shown:
            if seq <= before.get(epoch, -1) or seq >= after.get(epoch, seq + 1):
                continue
            raise ValueError("present fence timestamp unavailable")
        if latched > shown:
            raise ValueError("latch after presentation")
        keys.append(key)
    if len(keys) < 2:
        raise ValueError("need at least two frames")
    if keys[0][0] != keys[-1][0] or keys[-1][1] - keys[0][1] + 1 != len(keys):
        raise ValueError("missing frames or session change, repeat the capture")
    times = [records[k][1] for k in keys]
    if any(t < prev for prev, t in zip(times, times[1:])):
        raise ValueError("out of order presentation")
    gaps = [b - a for a, b in zip(times, times[1:]) if b != a]
    if not gaps:
        raise ValueError("need at least two distinct presentation timestamps")
    return len(times) - 1 - len(gaps), gaps


def self_test():
    rows = ["1,7,200,500 1,8,300,500", "1,9,505,700 1,10,710,2400"]
    assert parse(rows[::-1]) == (1, [200, 1700])
    assert parse(rows + rows) == (1, [200, 1700])
    assert parse(rows, 251, 701) == (0, [200])
    assert parse(["1,6,0,0"] + rows, 501, 2500) == (0, [1700])
    assert parse(rows + ["1,11,0,0"], None, 701) == (1, [200])
    for bad in ["1,11,0,0", "1,11,2500,0", "1,11,0,2600", "1,11,2800,2500"]:
        try:
            parse(["1,6,0,0"] + rows + [bad], 501, 3000)
        except ValueError:
            continue
        raise AssertionError("incomplete window accepted")
    for last in ["1,12,2410,3000", "2,11,2410,3000", "1,8,300,650", "1,11,3000,0",
                 "1,11,100,2000", "1,12,bad,3000"]:
        try:
            parse(rows + [last])
        except ValueError:
            continue
        raise AssertionError("invalid fence data accepted")
    print("Present fences OK: duplicates, chronology, timed window, gaps and missing data")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--hz", type=int, default=120)
    p.add_argument("--start-ns", type=int, help="first allowed latch, CLOCK_MONOTONIC")
    p.add_argument("--stop-ns", type=int, help="last allowed presentation, CLOCK_MONOTONIC")
    p.add_argument("--test", action="store_true")
    p.add_argument("files", type=Path, nargs="*")
    args = p.parse_args()
    if args.test:
        self_test()
    if args.files:
        result = summarize([parse(f.read_text(encoding="utf-8-sig").splitlines(),
                                  args.start_ns, args.stop_ns) for f in args.files], args.hz)
        print(json.dumps(result))
    elif not args.test:
        p.error("provide at least one log file")
