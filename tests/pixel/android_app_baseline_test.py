"""Offline checks for the optional Android app control run. No adb required."""
import unittest
from unittest.mock import patch

import android_app_baseline as bench


class BaselineTest(unittest.TestCase):
    def test_launch(self):
        report = bench.launch_summary('LaunchState: COLD\r\nTotalTime: 512\r\nWaitTime: 520')
        self.assertEqual(report, dict(launch='COLD', TotalTime_ms=512, WaitTime_ms=520))
        self.assertIsNone(bench.launch_summary('Warning: already running')['TotalTime_ms'])

    def test_no_content(self):
        blank = bytes(bench.W * bench.H)
        top = bytes([128]) * (bench.W * 16) + blank[bench.W * 16:]
        nav = blank[:bench.W * 115] + bytes([255]) * (bench.W * 9)
        report = bench.changes(top + nav + blank * 58 + bytes([28]) * len(blank) * 3)
        self.assertEqual(report['samples'], 63)
        for band in ('scene', 'lower'):
            self.assertEqual(report[band], {'changed_pairs': 1, 'changed_per_60_samples': [0, 1]})
        for invalid in (b'', blank, blank + blank + b'x'):
            with self.assertRaises(RuntimeError):
                bench.changes(invalid)

    def test_preserve_foreground(self):
        with patch.object(bench, 'focus', return_value=bench.MANAGER + 'Dialog'):
            with self.assertRaises(RuntimeError):
                bench.ensure(bench.MANAGER)
            with self.assertRaises(RuntimeError):
                bench.ensure('com.tencent.mm/')
        with patch.object(bench, 'shell', return_value='com.tencent.mm.other/.Launch'):
            self.assertFalse(bench.resolve('LAUNCHER', 'com.tencent.mm'))


if __name__ == '__main__':
    unittest.main()
