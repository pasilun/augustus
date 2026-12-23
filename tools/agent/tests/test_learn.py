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

    def test_lost_is_a_fall_of_a_quarter_within_a_year(self):
        self.assertTrue(learn.lost([1000] * 3 + [740] + [1000] * 9))
        self.assertFalse(learn.lost([1000 - 20 * i for i in range(12)] + [780 - 5 * i for i in range(40)]))

    def test_years_are_counted_from_the_takeover(self):
        h = [{k: max(0, m - 45) for k in ("people", "level", "mood", "treasury", "unemployment")} for m in range(1, 166)]      # 45 months before it
        self.assertEqual([learn.year(h, y)["people"] for y in (1, 5, 10)], [6.5, 54.5, 114.5])

    def test_search(self):
        import random
        def game(n, s, st, c):       # quality falls with homes, a level of its own for each start
            q = 10 + st + (0 if c == "Tarsus" else 5) - 0.3 * s.get("homes_a_quarter", 0)
            return {"policy": n, "city": c, "start": st, "settings": s, "quality": q, "quality0": 10, "books": 0, "low": 0, "lost": False}
        cities, ps = ["Tarsus", "Syracusae"], {"default": {}, **learn.spread(20, random.Random(1)), **learn.GUESSES}
        for p in ps.values():
            policy.check(p)
        rs = [game(n, s, st, c) for n, s in ps.items() for st in range(4) for c in cities]
        model, _, r2 = learn.fit(rs, cities)
        self.assertLess(model({"homes_a_quarter": 10}), 0.9)
        self.assertGreater(r2, 0.8)
        c = learn.compare([game(n, s, st, c) for n, s in (("default", {"homes_a_quarter": 5}), ("a", {})) for st in range(9) for c in cities], "a", cities)
        self.assertEqual((c["n"], learn.verdict(c, 2)), (9, []))
        self.assertIn("no more lost or in debt", learn.verdict({**c, "lost": [1, 0]}, 2))


if __name__ == "__main__":
    unittest.main()
