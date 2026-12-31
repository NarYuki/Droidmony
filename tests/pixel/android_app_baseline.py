#!/usr/bin/env python3
"""Optional Android launcher baseline. Does not measure the HarmonyOS guest.

Run with a single connected Pixel, the container stopped, and its manager in
front. Uses adb and FFmpeg, never force-stops apps or operates on their content.
Captures and reduces frames in memory. Only anonymous counts reach the report.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import subprocess as sp
import time

MANAGER = 'moe.n4tsu.ash.pixel/moe.n4tsu.ash.Home'
APPS = ('com.tencent.mobileqq', 'com.tencent.mm', 'tv.danmaku.bili')
SECONDS = 5
W, H = 56, 124


def shell(*args):
    return sp.check_output(['adb', 'shell', *args], stderr=sp.DEVNULL,
                           timeout=14).decode('utf-8', 'replace').strip()


def resolve(category, package=''):
    tail = [package] if package else []
    result = shell('cmd', 'package', 'resolve-activity', '--brief', '-a',
                   'android.intent.action.MAIN', '-c', 'android.intent.category.' + category, *tail)
    activity = result.splitlines()[-1] if result else ''
    if not re.fullmatch(r'[\w.]+/[\w.]+', activity) or (package and not activity.startswith(package + '/')):
        return ''
    return activity


def focus():
    result = shell('dumpsys window | grep mCurrentFocus | head -1')
    m = re.search(r'\s([\w.]+/[\w.$]+)', result)
    return m[1] if m else ''


def ensure(expected):
    current = focus()
    if not (current.startswith(expected) if expected.endswith('/') else current == expected):
        raise RuntimeError('Unexpected foreground, ending test before input')


def launch_summary(raw):
    state = re.search(r'(?m)^LaunchState:\s*(COLD|WARM|HOT|UNKNOWN)', raw)
    out = {'launch': state[1] if state else 'UNREPORTED'}
    for key in ('TotalTime', 'WaitTime'):
        m = re.search(r'(?m)^' + key + r':\s*(\d+)', raw)
        out[key + '_ms'] = int(m[1]) if m else None
    return out


def changes(raw, threshold=1.5):
    # screenrecord --fixed-fps inserts repeats. Never interpret the 60 Hz
    # sampling clock as display FPS. Skip status, notifications and navigation.
    size = W * H
    if len(raw) < size * 2 or len(raw) % size:
        raise RuntimeError('Missing or incomplete video samples')
    bands = {'scene': (17, 115), 'lower': (104, 115)}
    ret = {'samples': len(raw) // size, 'requested_hz': 60}
    for label, (y0, y1) in bands.items():
        prev = None
        indices = []
        for k in range(ret['samples']):
            region = raw[size*k + W*y0:size*k + W*y1]
            if prev is not None and sum(abs(a - b) for a, b in zip(region, prev)) > threshold * len(region):
                indices.append(k)
            prev = region
        ret[label] = {'changed_pairs': len(indices), 'changed_per_60_samples':
                      [sum(i <= k < i+60 for k in indices) for i in range(0, ret['samples'], 60)]}
    return ret


def run(package, component, launcher):
    ensure(launcher + '/')
    command = ['adb', 'exec-out', 'screenrecord', '--size', '336x748', '--bit-rate', '2000000',
               '--time-limit', str(SECONDS), '--fixed-fps', '--output-format=h264', '-']
    with ThreadPoolExecutor(max_workers=1) as pump, sp.Popen(
            command, stdout=sp.PIPE, stderr=sp.DEVNULL) as record:
        with sp.Popen(['ffmpeg', '-nostdin', '-v', 'error', '-f', 'h264', '-i', 'pipe:0',
                       '-vf', f'scale={W}:{H}:flags=area,format=gray', '-fps_mode',
                       'passthrough', '-f', 'rawvideo', 'pipe:1'], stdin=record.stdout,
                      stdout=sp.PIPE, stderr=sp.DEVNULL) as decoder:
            record.stdout.close()
            try:
                future = pump.submit(decoder.communicate, timeout=SECONDS+12)
                time.sleep(.65)
                ensure(launcher + '/')
                result = launch_summary(shell('am', 'start', '-W', '-a', 'android.intent.action.MAIN',
                                              '-c', 'android.intent.category.LAUNCHER', '-n', component))
                raw = future.result(timeout=SECONDS+12)[0]
                if record.wait(timeout=5) or decoder.returncode:
                    raise RuntimeError('Video pipe failed')
            finally:
                for p in (decoder, record):
                    if p.poll() is None:
                        p.kill()
                        p.wait()
    ensure(package + '/')
    result.update(changes(raw))
    del raw
    result['sample_count_within_5pct'] = abs(result['samples'] - 60 * SECONDS) <= 3 * SECONDS
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--rounds', type=int, choices=range(1, 6), default=3)
    args = parser.parse_args()
    if args.output.exists():
        raise ValueError('Choose a new report path')
    launcher = resolve('HOME').partition('/')[0]
    if not launcher:
        raise RuntimeError('No Android launcher')
    ensure(MANAGER)
    activities = {p: resolve('LAUNCHER', p) for p in APPS}
    report = {'host_only': True, 'seconds': SECONDS, 'apps': {p: [] for p in APPS}}
    shell('input', 'keyevent', 'KEYCODE_HOME')
    time.sleep(1)
    for r in range(args.rounds):
        for p in APPS[r % len(APPS):] + APPS[:r % len(APPS)]:
            if not activities[p]:
                continue
            stats = run(p, activities[p], launcher)
            report['apps'][p].append(stats)
            args.output.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
            print(r + 1, p, stats['launch'], stats['TotalTime_ms'], stats['samples'],
                  stats['scene']['changed_pairs'], flush=True)
            ensure(p + '/')
            shell('input', 'keyevent', 'KEYCODE_HOME')
            time.sleep(1)
    ensure(launcher + '/')
    shell('am', 'start', '-n', MANAGER)


if __name__ == '__main__':
    main()
