#!/usr/bin/env python3
"""Replay an interaction in an already open test scene on one connected Pixel.

Prints the replay plan if --record is omitted. With --record PATH.mp4, records
a silent local screen video and saves execution times to PATH.json. Start with
the named test scene in front. Avoid notifications, accounts and personal
content. No game or video files are distributed with this script.
"""
import argparse
import json
from pathlib import Path
import re
import secrets
import subprocess as sp
import time

PACKAGE = 'moe.n4tsu.ash.pixel'
FOCUS = PACKAGE + '/moe.n4tsu.ash.Main'
SCENES = {
    'labyrinth': ('arklauncher', 'Mindustry 160.9, custom Labyrinth sandbox after landing'),
    'crystal': ('crystalwastes', 'Crystal Wastes 1.0, landscape title with Start visible'),
    'pili': ('pilinara', 'PiliNara 2.2.2, playing the first test video, first recommendation at y=544/855'),
    'bili': ('', 'Bilibili two-player fixture, initial playback running, toolbar visible'),
    'douyin': ('', 'Douyin featured web feed, playing, no login prompt'),
    'vertical': ('', 'Local vertical color fixture with autoplay running'),
}


def plan(mode):
    if mode == 'labyrinth':
        legs = [(300,1050,1100,2075), (337,2060,1080,825),
                (1080,2075,276,1050), (1080,825,337,2060)]
        return 48, [(round(1+i*2.3, 1), 'swipe', *legs[i%4], 1230) for i in range(20)]
    if mode == 'crystal':
        # Movement keys come back to their starting point. The second tap
        # is intentionally left manual as card order varies across runs.
        return 18, [(1, 'tap', 772, 1496), (6, 'key', 'D', 1120),
                    (8, 'key', 'A', 1120), (10, 'key', 'W', 715),
                    (12, 'key', 'S', 715)]
    if mode == 'pili':
        actions = [(1, 'tap', 301, 1904), (4.2, 'tap', 1194, 742), (12.5, 'back')]
        duration = 89
    elif mode == 'bili':
        actions = [(1, 'swipe', 695, 2156, 672, 1514, 332), (3.65, 'tap', 670, 936),
                   (8, 'swipe', 695, 2156, 672, 1514, 332), (10.65, 'tap', 670, 936),
                   (15, 'tap', 650, 1897), (17.7, 'back')]
        duration = 93
    elif mode == 'douyin':
        return 86, [(4+i*8, 'swipe', 601, 2174, 632, 857, 414) for i in range(10)]
    elif mode == 'vertical':
        return 49, [(round(3.3+3.6*i, 1), 'swipe', 660, 2200, 690, 868, 365) for i in range(12)]
    else:
        raise ValueError('Unknown scenario')
    return duration, [(round(i*22+t, 2), *event) for i in range(4) for t, *event in actions]


def adb(*args):
    return sp.check_output(['adb', *map(str, args)], stderr=sp.DEVNULL,
                           timeout=24).decode('utf-8', 'replace').strip()


def guard(mode):
    activity = adb('shell', 'dumpsys window | grep mCurrentFocus | head -1').split()
    if not any(x.rstrip('}') == FOCUS for x in activity):
        raise RuntimeError('Container is no longer in front')
    suffix = SCENES[mode][0]
    if suffix:
        # Android may shorten the front of this field to fit its display width.
        status = adb('shell', 'ps -A -o CMD | grep -F ' + suffix)
        if not any(x.strip().endswith(suffix) for x in status.splitlines()):
            raise RuntimeError('Missing game or player process')


def input_args(action, *args):
    if action == 'key':
        key, ms = args
        if key not in ('A', 'D', 'S', 'W') or not 0 < ms <= 1500:
            raise ValueError('Unsupported key')
        return ['keyevent', '--duration', ms, 'KEYCODE_' + key]
    if action == 'back':
        return ['keyevent', 4]
    if action not in ('swipe', 'tap'):
        raise ValueError('Unknown input')
    return [action, *args]

def run(mode, out):
    if out.suffix != '.mp4' or out.exists() or out.with_suffix('.json').exists():
        raise ValueError('Use a new .mp4 destination')
    guard(mode)
    size = adb('shell', 'wm', 'size').splitlines()[-1]
    if not re.search(r'\b1344x2992\s*$', size):
        raise RuntimeError('Expected portrait 1344x2992 and default test layout')
    seconds, events = plan(mode)
    out.parent.mkdir(parents=True, exist_ok=True)
    remote = '/data/local/tmp/dm-bench-' + secrets.token_hex(8) + '.mp4'
    marks = []
    status = 'complete'
    t0 = time.monotonic()
    try:
        proc = sp.Popen(['adb', 'shell', 'screenrecord', '--size', '1008x2244',
                         '--bit-rate', '14M', '--time-limit', str(seconds), remote],
                        stdout=sp.DEVNULL, stderr=sp.DEVNULL)
        try:
            for t, action, *args in events:
                time.sleep(max(0, t0 + t - time.monotonic()))
                guard(mode)
                elapsed = time.monotonic() - t0
                if proc.poll() is not None or elapsed > t + 1:
                    raise RuntimeError('Capture or control fell behind schedule')
                marks.append([round(elapsed, 3), action, args])
                adb('shell', 'input', *input_args(action, *args))
                print(marks[-1], flush=True)
            guard(mode)
        except (RuntimeError, sp.SubprocessError, KeyboardInterrupt):
            status = 'interrupted'
            raise
        finally:
            code = proc.wait(timeout=seconds+10)
        if code or status != 'complete':
            raise RuntimeError('Capture incomplete')
        guard(mode)
        adb('pull', remote, out)
        if out.stat().st_size != int(adb('shell', 'stat', '-c', '%s', remote)):
            raise RuntimeError('Incomplete transfer')
        out.with_suffix('.json').write_text(json.dumps(
            dict(scenario=mode, events=marks, duration=seconds, scene=SCENES[mode][1]),
            indent=2) + '\n', encoding='utf-8')
    finally:
        adb('shell', 'rm', '-f', remote)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scene', choices=SCENES)
    parser.add_argument('--record', type=Path)
    args = parser.parse_args()
    if args.record is None:
        print(SCENES[args.scene][1], json.dumps(plan(args.scene)))
    else:
        run(args.scene, args.record)


if __name__ == '__main__':
    main()
