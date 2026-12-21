#!/usr/bin/env python3
"""Decision tables: hand-written ledgers with the expected pick. python3 tools/agent/tests/test_arbiter.py"""
import os, sys, unittest
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from ap import arbiter
from ap.arbiter import Cand, choose
from ap.directive import DEFAULT, validate
import copy
D = lambda **k: {**copy.deepcopy(DEFAULT), **k}
def names(r): return [c.name for c in r["picks"]]
def why(r, n): return dict(r["rejected"]).get(n)
class T(unittest.TestCase):
    def test_safety_beats_bath_when_workers_short(self):
        r = choose([Cand("bath", "gating", 100, 8, 5), Cand("prefecture", "safety", 30, 6, 1)], dict(treasury=6000, unemployed=6, last_net=100), D())
        self.assertEqual(names(r), ["prefecture"]); self.assertEqual(why(r, "bath"), "workers")
    def test_festival_first_even_in_loss_year(self):
        r = choose([Cand("festival", "survival", 250), Cand("school", "growth", 50)], dict(treasury=3200, unemployed=50, last_net=-500), D())
        self.assertEqual(names(r), ["festival"]); self.assertEqual(why(r, "school"), "loss year")
    def test_survival_may_spend_the_reserve(self):
        r = choose([Cand("gift", "survival", 800)], dict(treasury=1000, unemployed=0, last_net=0), D())
        self.assertEqual(names(r), ["gift"])
    def test_growth_respects_reserve(self):
        r = choose([Cand("school", "growth", 50)], dict(treasury=3020, unemployed=50, last_net=10), D())
        self.assertEqual(why(r, "school"), "money")
    def test_class_order(self):
        r = choose([Cand("g", "growth", 10), Cand("s", "safety", 10), Cand("v", "survival", 10), Cand("x", "gating", 10)], dict(treasury=9000, unemployed=99, last_net=1), D(max_picks={"survival": 9, "safety": 9, "gating": 9, "growth": 9}))
        self.assertEqual(names(r), ["v", "s", "x", "g"])
    def test_gain_per_cost_inside_a_class(self):
        r = choose([Cand("a", "growth", 100, 0, 10), Cand("b", "growth", 20, 0, 10)], dict(treasury=9000, unemployed=9, last_net=1), D(max_picks={"survival": 9, "safety": 2, "gating": 1, "growth": 2}))
        self.assertEqual(names(r), ["b", "a"])
    def test_class_full(self):
        r = choose([Cand("a", "growth", 10), Cand("b", "growth", 10)], dict(treasury=9000, unemployed=9, last_net=1), D())
        self.assertEqual(len(r["picks"]), 1); self.assertEqual(r["rejected"][0][1], "class full")
    def test_land_blocks_growth_not_survival(self):
        r = choose([Cand("g", "growth", 10, 0, 1, land_hurts=True), Cand("v", "survival", 10, 0, 1, land_hurts=True)], dict(treasury=9000, unemployed=9, last_net=1), D())
        self.assertEqual(names(r), ["v"]); self.assertEqual(why(r, "g"), "land")
    def test_workers_shared_between_picks(self):
        r = choose([Cand("a", "gating", 10, 8, 5), Cand("b", "growth", 10, 8, 4)], dict(treasury=9000, unemployed=10, last_net=1), D(max_picks={"survival": 9, "safety": 2, "gating": 1, "growth": 1}))
        self.assertEqual(names(r), ["a"]); self.assertEqual(why(r, "b"), "workers")
    def test_money_shared_between_picks(self):
        r = choose([Cand("a", "gating", 400), Cand("b", "growth", 400)], dict(treasury=3500, unemployed=99, last_net=1), D())
        self.assertEqual(names(r), ["a"]); self.assertEqual(why(r, "b"), "money")
    def test_free_action_under_the_reserve(self):
        r = choose([Cand("free", "gating", 0), Cand("paid", "growth", 10)], dict(treasury=1500, unemployed=9, last_net=1), D())
        self.assertEqual(names(r), ["free"]); self.assertEqual(why(r, "paid"), "money")
    def test_unknown_class_rejected(self):
        r = choose([Cand("z", "fun", 1)], dict(treasury=9000, unemployed=9, last_net=1), D())
        self.assertEqual(why(r, "z"), "unknown class")
    def test_directive_class_order_changes_pick(self):
        d = D(class_order=["survival", "growth", "safety", "gating"], max_picks={"survival": 9, "safety": 1, "gating": 1, "growth": 1})
        r = choose([Cand("s", "safety", 10), Cand("g", "growth", 10)], dict(treasury=9000, unemployed=9, last_net=1), d)
        self.assertEqual(names(r), ["g", "s"])
    def test_directive_validation(self):
        d, bad = validate({"reserve_dn": 99999, "class_order": ["growth", "survival", "safety", "gating"], "tax_max": 12, "bogus": 1, "note": "x"})
        self.assertEqual(d["reserve_dn"], 3000); self.assertEqual(d["class_order"][0], "survival"); self.assertEqual(d["tax_max"], 12); self.assertEqual(len(bad), 3)
        self.assertEqual(validate("x")[1], ["not an object"])
class TAnnotate(unittest.TestCase):
    def test_annotate_fills_workers_and_cost_from_the_dry_run(self):
        c = Cand("library", "growth", orders=[{"do": "build", "type": "library", "x": 1, "y": 2}])
        arbiter.annotate([c], lambda o: "The plan costs 75 Dn of 4000 in the treasury and needs 20 workers; 3 are idle now.")
        self.assertEqual((c.workers, c.cost), (20, 75))
    def test_annotate_keeps_hand_cost_and_skips_non_build_orders(self):
        a = Cand("a", "growth", cost=99, orders=[{"do": "build", "type": "well", "x": 1, "y": 2}])
        b = Cand("b", "growth", workers=7, orders=[{"do": "want", "key": "k"}])
        calls = []
        arbiter.annotate([a, b], lambda o: calls.append(o) or "The plan costs 10 Dn of 5 in the treasury and needs 4 workers; 0 are idle now")
        self.assertEqual((a.cost, a.workers), (99, 4)); self.assertEqual(b.workers, 7); self.assertEqual(len(calls), 1)
    def test_annotate_unparsed_reply_changes_nothing(self):
        c = Cand("x", "growth", workers=2, orders=[{"do": "build", "type": "well", "x": 1, "y": 2}])
        arbiter.annotate([c], lambda o: "refused: no room")
        self.assertEqual(c.workers, 2)
    def test_workers_from_the_dry_run_gate_a_growth_pick(self):
        c = Cand("big", "growth", orders=[{"do": "build", "type": "library", "x": 1, "y": 2}])
        arbiter.annotate([c], lambda o: "costs 75 Dn of 4000 and needs 20 workers")
        dec = arbiter.choose([c], {"treasury": 9000, "unemployed": 5, "last_net": 0}, DEFAULT)
        self.assertEqual(dec["picks"], []); self.assertIn(("big", "workers"), dec["rejected"])
if __name__ == "__main__":
    unittest.main()
