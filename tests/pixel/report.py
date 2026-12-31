#!/usr/bin/env python3
"""Build a self-contained, offline, interactive report from local trace files."""
import argparse
import json
import re
from pathlib import Path

from frames import read_capture, summarize
from gestures import extract, read


def series(root, group):
    traces = group["traces"]
    kind = group["source"]
    if not traces or kind not in ("surface", "fence"):
        raise ValueError("specify a source and at least one trace")
    stats, segments = [], []
    for stem in traces:
        if not re.fullmatch("[a-zA-Z0-9_-]+", stem):
            raise ValueError("expected a relative trace name without an extension")
        if kind == "surface":
            data = (root / (stem + ".sf")).read_text(encoding="utf-8-sig")
            start, times, merged = read_capture(data.splitlines())
            if start is None:
                raise ValueError("use a marked trace from measure.sh")
            gaps = [b - a for a, b in zip(times, times[1:])]
            samples = [(None, 0, merged, gaps)]
        else:
            samples = extract(*read(root / stem), tolerate=True)
        for i, (delay, missing, merged, gaps) in enumerate(samples):
            stats.append((merged, gaps))
            segments.append(dict(id="%s · %02d" % (stem, i+1) if kind == "fence" else stem,
                                 delay=delay, missing=missing, merged=merged, gaps=gaps))
    result = summarize(stats, 120)
    result["unknown"] = sum(x["missing"] for x in segments)
    delays = [s["delay"] for s in segments if s["delay"] is not None]
    result["delay"] = round(sum(delays)/len(delays)/1e6, 2) if delays else None
    return dict(label=group["label"], scope=group["scope"], source=kind,
                stats=result, segments=segments)


def build(root):
    manifest = json.loads((root / "report.json").read_text(encoding="utf-8"))
    data = dict(device=manifest["device"], build=manifest["build"],
                groups=[series(root, x) for x in manifest["groups"]])
    if not data["groups"]:
        raise ValueError("missing groups")
    template = Path(__file__).with_name("report.html.in").read_text(encoding="utf-8")
    if template.count("@@TRACE_DATA@@") != 1:
        raise ValueError("invalid report template")
    encoded = json.dumps(data, ensure_ascii=False, separators=(",", ":"), allow_nan=False)
    return template.replace("@@TRACE_DATA@@", encoded.replace("<", r"\u003c"))


if __name__ == "__main__":
    cmd = argparse.ArgumentParser(description=__doc__)
    cmd.add_argument("directory", type=Path, help="directory with report.json and numeric traces")
    cmd.add_argument("html", type=Path, help="output file")
    args = cmd.parse_args()
    args.html.write_text(build(args.directory), encoding="utf-8")
