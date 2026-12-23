#!/usr/bin/env python3
"""The policy file: reading, ranges, and what the settings change in the hands. python3 tools/agent/tests/test_policy.py"""
import json, os, sys, tempfile, unittest
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from ap import arbiter, directive, hands, policy


class T(unittest.TestCase):
    def test_every_default_is_in_its_range_and_explained(self):
        for k, (d, low, high, words) in policy.SETTINGS.items():
            self.assertTrue(low < high and words, k)
            self.assertTrue(d is None or low <= d <= high, k)
        self.assertEqual(policy.check(dict(policy.DEFAULT)), policy.DEFAULT)

    def test_reading(self):
        with tempfile.TemporaryDirectory() as t:
            f = os.path.join(t, "p.json")
            with open(f, "w") as g:
                json.dump({"reserve": 8000, "payback_years": 2, "wages_over_rome": -2}, g)
            p = policy.load(f)
            self.assertEqual(p, dict(policy.DEFAULT, reserve=8000, payback_years=2, wages_over_rome=-2))
            os.environ["C3_POLICY"] = f
            try:
                self.assertEqual(policy.load(), p)
            finally:
                del os.environ["C3_POLICY"]
        self.assertEqual(policy.load(), policy.DEFAULT)
        self.assertRaises(OSError, policy.load, "/no/such/file")

    def test_a_bad_policy_is_an_error(self):
        for bad in ({"reserv": 1}, {"reserve": -1}, {"reserve": 20001}, {"reserve": "3000"}, {"reserve": 1.5}, {"reserve": True},
                    {"reserve": None}, {"payback_years": float("nan")}, []):
            self.assertRaises(ValueError, policy.check, bad)

    def test_the_default_leaves_the_directive_as_it_is(self):
        self.assertEqual(policy.into_directive(policy.DEFAULT, directive.DEFAULT), directive.DEFAULT)
        d = policy.into_directive(policy.check({"growth_first": 1, "reserve": 500}), directive.DEFAULT)
        self.assertEqual((d["class_order"], d["reserve_dn"]), (["survival", "safety", "growth", "gating"], 500))
        self.assertEqual(directive.validate(d), (d, []))

    def test_festival_months(self):
        self.assertEqual([policy.festival_months(n) for n in (0, 1, 2, 4)], [set(), {3}, {3, 9}, {0, 3, 6, 9}])

    def test_payback_years(self):
        c = arbiter.Cand("x", "growth", cost=1500)
        led = {"treasury": 9000, "surplus": 1000, "cushion": 9000}
        self.assertEqual(arbiter.choose([c], led, directive.DEFAULT)["rejected"], [("x", "no payback")])
        self.assertEqual(arbiter.choose([c], dict(led, payback_years=2), directive.DEFAULT)["picks"], [c])

    def test_homes_beside_the_old_ones_when_workers_are_short(self):
        rows = ["......", "hh....", "======", "......", "......", "......"]
        grid = {(x, y): ch for y, r in enumerate(rows) for x, ch in enumerate(r)}
        pop, lab = "4000 people in 100 houses; room for 100 more", "2000 employed, 20 unemployed (1%)"
        look = lambda what, *a: {"population": pop, "labour": lab, "finance": ""}[what]
        c = hands.homes(look, lambda: grid, set(), 4)[0]
        cells = hands.home_tiles(c)
        self.assertEqual(len(cells), 4)
        self.assertTrue(all(grid[p] == "." and p[0] <= 3 and p[1] <= 3 for p in cells))
        self.assertFalse(set(cells) & set(hands.home_tiles(hands.homes(look, lambda: grid, set(cells), 4)[0])))
        self.assertEqual(hands.homes(look, None, set(), 0), [])                                         # today's way: none
        lab = "2000 employed, 300 unemployed (13%)"
        self.assertEqual(hands.homes(look, None, set(), 4), [])
        lab, pop = "2000 employed, 20 unemployed (1%)", "4000 people in 100 houses; room for 900 more"
        self.assertEqual(hands.homes(look, None, set(), 4), [])

    def test_wages_and_tax_cut(self):
        lab = "- 100 employed, 5 unemployed (5%); wages 30 Dn, Rome pays 32."
        self.assertEqual(hands.wages(lab, None), [])
        self.assertEqual(hands.wages(lab, 2)[0].orders, [{"do": "wages", "value": 34}])
        self.assertEqual(hands.wages(lab, -2), [])
        fin = "tax 8%% (95%% of people registered). Last year: income taxes 800; net %s."
        self.assertEqual(hands.tax_cut(fin % "+100", 9000, None), [])
        self.assertEqual(hands.tax_cut(fin % "+100", 9000, 5000)[0].orders, [{"do": "tax", "value": 7}])
        self.assertEqual(hands.tax_cut(fin % "-100", 9000, 5000) + hands.tax_cut(fin % "+100", 4000, 5000), [])


if __name__ == "__main__":
    unittest.main()
