"""Check test scenarios without issuing input."""
import json
import unittest
from unittest.mock import patch

import guest_bench as bench


class GuestBenchTest(unittest.TestCase):
    def test_timings(self):
        expected = dict(labyrinth=20, crystal=5, pili=12, bili=24, douyin=10, vertical=12)
        for mode, length in expected.items():
            duration, events = bench.plan(mode)
            self.assertEqual(len(events), length)
            self.assertEqual(len(json.loads(json.dumps(events))), length)
            last = 0
            for t, action, *args in events:
                self.assertGreater(t, last)
                self.assertTrue(bench.input_args(action, *args))
                if action in ('tap', 'swipe'):
                    for x, y in zip(args[::2], args[1::2]):
                        self.assertTrue(0 < x < 1344 and 0 < y < 2992)
                last = t + (args[-1]/1000 if action in ('swipe', 'key') else 0)
            self.assertLess(last, duration)

    def test_guards(self):
        with patch.object(bench, 'adb', return_value='mCurrentFocus=null'):
            with self.assertRaises(RuntimeError):
                bench.guard('pili')
        with patch.object(bench, 'adb', side_effect=['u0 ' + bench.FOCUS + '}', 'other']):
            with self.assertRaises(RuntimeError):
                bench.guard('labyrinth')
        with patch.object(bench, 'adb', side_effect=['u0 ' + bench.FOCUS + '}', 'o.crystalwastes']):
            bench.guard('crystal')
        with self.assertRaises(ValueError):
            bench.input_args('key', 'HOME', 230)
        with self.assertRaises(ValueError):
            bench.plan('other')


if __name__ == '__main__':
    unittest.main()
