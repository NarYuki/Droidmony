#!/usr/bin/env python3
"""Exercise both data sources used by report.py with an isolated set of traces."""
from pathlib import Path
from tempfile import TemporaryDirectory
import json

from report import build, series


def check():
    with TemporaryDirectory() as name:
        root = Path(name)
        def put(file, text):
            (root / file).write_text(text + "\n", encoding="utf-8")
        untrusted = "</script><script>1</script>"
        doc = dict(device=untrusted, build="unit", groups=[
            dict(source="surface", label=untrusted, scope="SF", traces=["release"]),
            dict(source="fence", label="probe", scope="gestures", traces=["probe"])
        ])
        put("report.json", json.dumps(doc))
        put("release.sf", "START_NS 100\nPOLL_NS 1000\n8333333\n10 150 20\n20 9000000 80\n"
            "POLL_NS 22000000\n20 9000000 80\n30 29000000 95\n40 37000000 90\n"
            "WINDOW_NS 500 29000000\nEND_NS 39000000")
        put("probe.windows", "100 39000000")
        put("probe.frames", "1 3 1 21\n1 4 155 9000000\n1 5 0 0\n1 6 9250000 29000000\n1 7 39000000 42000000")
        html = build(root)
        assert untrusted not in html and "@@TRACE_DATA@@" not in html
        data = html.split('id="data">')[1].split("</script>")[0]
        dataset = json.loads(data)
        assert dataset["device"] == untrusted
        release, diagnostic = dataset["groups"]
        for group in [release, diagnostic]:
            assert group["stats"]["fps"] == 50 and group["stats"]["long_intervals"] == 1
            assert group["segments"][0]["gaps"] == [20000000]
        assert diagnostic["stats"]["unknown"] == 1 and diagnostic["stats"]["delay"] == 9
        assert release["stats"]["delay"] is None and release["stats"]["unknown"] == 0
        for part in ({"traces": ["../p"]}, {"traces": []}, {"source": "unknown"}):
            try:
                series(root, {**doc["groups"][0], **part})
            except ValueError:
                continue
            raise AssertionError("invalid report source accepted")
    print("Offline report: restricted window, missing timestamps, summary and escaping OK")


if __name__ == "__main__":
    check()
