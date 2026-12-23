#!/usr/bin/env python3
"""learn.py: the screening's policies are valid, and the comparison is paired by start. python3 tools/agent/tests/test_learn.py"""
import os, sys, unittest
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import learn
from ap import policy


class T(unittest.TestCase):
    def test_the_screening_is_valid_and_away_from_the_default(self):
        self.assertEqual(set(learn.SCREEN), set(policy.SETTINGS))
        for n, p in learn.screening().items():
            self.assertEqual(policy.check(p) == policy.DEFAULT, n == "default", n)

    def test_paired(self):
        r = lambda n, s, v, c="Tarsus": {"policy": n, "city": c, "start": s, "v": v}
        rs = [r("default", 1, 10), r("default", 2, 20), r("default", 3, 5), r("a", 1, 12), r("a", 2, 24), r("a", 4, 99), r("a", 1, 0, "Syracusae")]
        self.assertEqual(learn.paired(rs, "a", "Tarsus", lambda x: x["v"]), (3, 1.0, 2))      # starts 3 and 4 have no pair
        self.assertIsNone(learn.paired(rs, "a", "Syracusae", lambda x: x["v"]))


if __name__ == "__main__":
    unittest.main()
