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
FX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "test", "fork-saves", "fixtures")
def _rd(c, s):
    with open(os.path.join(FX, "%s.%s.txt" % (c, s))) as f:
        return f.read()
def fixture(city, treasury=None, services=True):
    """A real ledger row of a grown save, and the candidates the hands make from its real screens."""
    from ap import hands, ledger
    rw = ledger.row(0, _rd(city, "ratings"), _rd(city, "finance"), _rd(city, "housing"), [], [], _rd(city, "labour"), _rd(city, "religion"), _rd(city, "risk"), _rd(city, "scenario"))
    led = ledger.for_arbiter(rw, treasury)
    cs = hands.labour(_rd(city, "labour")) + hands.gods(_rd(city, "religion"), yearly=True, treasury=led["treasury"])
    if services:
        h = _rd(city, "housing")
        cs += hands.services(h, set(), {}, 0, 0, True) + hands.culture(_rd(city, "ratings"), h, set(), {}, 0, 0)
    return led, cs
def names(dec):
    return [c.name for c in dec["picks"]]
class TWorkers(unittest.TestCase):
    def test_spare_workers(self):
        from ap import hands
        d = D(max_picks={"survival": 2, "gating": 3})
        cs = [Cand("a", "gating", workers=10), Cand("b", "gating", workers=10), Cand("statue", "gating"), Cand("well", "survival", workers=1)]
        run = lambda spare: names(choose(cs, dict(treasury=9000, unemployed=50, spare=spare), d))
        self.assertEqual(sorted(run(-30)), ["statue", "well"])      # no spare: refused; survival and no-worker pass
        self.assertEqual(sorted(run(12)), ["a", "statue", "well"])  # b would use the same workers as a
        lab = "- Food Production: no priority, need 100, have 80\n- Military: priority, need 100, have 100\n"
        self.assertEqual((hands.spare_workers(lab, 0), hands.spare_workers(lab, 30)), (-16, 14))
class TFixtures(unittest.TestCase):
    """Expected picks written by hand from the rules: survival first and may use the reserve, a loss year blocks gating and
    growth, one gating and one growth pick per quarter, money above the reserve, workers from the unemployed."""
    def test_lugdunum_loss_year_only_the_festival(self):
        led, cs = fixture("Lugdunum"); self.assertLess(led["last_net"], -300)
        dec = choose(cs, led, DEFAULT)
        self.assertEqual(names(dec), ["festival Ceres (yearly, mood 56)"])
    def test_lugdunum_services_rejected_for_the_loss_year(self):
        led, cs = fixture("Lugdunum")
        dec = choose(cs, led, DEFAULT)
        self.assertTrue(all(r == "loss year" for n, r in dec["rejected"]) and len(dec["rejected"]) >= 4)
    def test_mediolanum_festival_may_spend_the_reserve_services_may_not(self):
        led, cs = fixture("Mediolanum"); self.assertLess(led["treasury"], DEFAULT["reserve_dn"])
        dec = choose(cs, led, DEFAULT)
        self.assertEqual(names(dec), ["festival Neptune (mood 43)"])
        self.assertIn(("service market@147,65", "money"), dec["rejected"])
    def test_tarsus_labour_festival_and_one_service(self):
        led, cs = fixture("Tarsus"); self.assertEqual(led["unemployed"], 0)
        led["spare"] = 100      # workers are not what this one is about
        dec = choose(cs, led, DEFAULT)
        self.assertEqual(len([n for n in names(dec) if n.startswith("service")]), 1)
        self.assertEqual([n.split()[0] for n in names(dec)].count("festival"), 1)
        self.assertTrue(any(n.startswith("labour priority") for n in names(dec)))
    def test_tarsus_three_gating_picks_when_the_directive_allows(self):
        led, cs = fixture("Tarsus")
        led["spare"] = 100      # workers are not what this one is about
        d = copy.deepcopy(DEFAULT); d["max_picks"]["gating"] = 3
        got = names(choose(cs, led, d))
        self.assertEqual(len([n for n in got if n.startswith(("service", "entertainment"))]), 3)
    def test_tarsus_no_unemployed_blocks_a_big_growth_build(self):
        led, cs = fixture("Tarsus", services=False)
        big = Cand("big library", "growth", cost=75, workers=20, orders=[{"do": "build"}])
        dec = choose(cs + [big], led, DEFAULT)
        self.assertNotIn("big library", names(dec)); self.assertIn(("big library", "workers"), dec["rejected"])
    def test_valentia_rich_city_three_festivals_one_service_one_culture(self):
        led, cs = fixture("Valentia"); self.assertGreater(led["treasury"], 20000)
        got = names(choose(cs, led, DEFAULT))
        self.assertEqual([n for n in got if n.startswith("festival")], ["festival Mars (mood 54)", "festival Neptune (mood 54)", "festival Venus (mood 54)"])
        self.assertEqual(len([n for n in got if n.startswith("service")]), 1); self.assertEqual(len([n for n in got if n.startswith("culture")]), 1)
    def test_valentia_growth_first_order_keeps_both_picks(self):
        led, cs = fixture("Valentia")
        d = copy.deepcopy(DEFAULT); d["class_order"] = ["survival", "safety", "growth", "gating"]
        got = names(choose(cs, led, d))
        self.assertTrue(any(n.startswith("culture") for n in got) and any(n.startswith("service") for n in got))
    def test_syracusae_broke_and_losing_nothing_is_picked(self):
        led, cs = fixture("Syracusae"); self.assertLess(led["last_net"], -300)
        self.assertEqual(names(choose(cs, led, DEFAULT)), [])
    def test_syracusae_festival_dearer_than_the_treasury_is_refused(self):
        led, cs = fixture("Syracusae")
        dec = choose(cs + [Cand("festival Ceres", "survival", cost=250, orders=[{"do": "x"}])], led, DEFAULT)
        self.assertEqual(names(dec), []); self.assertIn(("festival Ceres", "money"), dec["rejected"])
    def test_mediolanum_with_money_the_workers_come_from_its_260_unemployed(self):
        led, cs = fixture("Mediolanum", treasury=9000); self.assertEqual(led["unemployed"], 260)
        big = Cand("workshop", "growth", cost=100, workers=200, gain=9, orders=[{"do": "build"}])
        dec = choose([big], led, DEFAULT)
        self.assertEqual(names(dec), ["workshop"])
    def test_mediolanum_with_money_two_100_worker_builds_use_up_the_260_unemployed(self):
        led, cs = fixture("Mediolanum", treasury=9000)
        d = copy.deepcopy(DEFAULT); d["max_picks"]["growth"] = 3
        a = [Cand("w%d" % i, "growth", cost=100, workers=100, orders=[{"do": "build"}]) for i in range(3)]
        dec = choose(a, led, d)
        self.assertEqual(len(dec["picks"]), 2); self.assertEqual([r for n, r in dec["rejected"]], ["workers"])
    def test_every_fixture_candidate_gets_a_pick_or_a_reason(self):
        for city in ("Lugdunum", "Mediolanum", "Tarsus", "Valentia", "Syracusae"):
            led, cs = fixture(city)
            dec = choose(cs, led, DEFAULT)
            self.assertEqual(len(dec["picks"]) + len(dec["rejected"]), len(cs), city)
class TPayback(unittest.TestCase):
    """Spending must keep the reserve and earn back."""
    def led(self, treasury=3600, surplus=1000, cushion=9000, wage=30):
        return {"treasury": treasury, "unemployed": 100, "last_net": 0, "surplus": surplus, "cushion": cushion, "wage": wage}
    def g(self, name="g", cost=500, earns=0, hires=0, cls="growth"):
        return Cand(name, cls, cost=cost, earns=earns, hires=hires, orders=[{"do": "x"}])
    def why(self, c, led):
        dec = choose([c], led, DEFAULT)
        return "picked" if dec["picks"] else dec["rejected"][0][1]
    def test_the_reserve_is_kept_for_problems(self):
        self.assertEqual(self.why(self.g(cost=700), self.led()), "money")          # 600 over the reserve
        self.assertEqual(self.why(self.g(cost=700, cls="survival"), self.led()), "picked")
    def test_a_spend_the_surplus_earns_back_is_allowed_below_half_a_years_spending(self):
        self.assertEqual(self.why(self.g(cost=500), self.led()), "picked")
        self.assertEqual(self.why(self.g(cost=500), self.led(surplus=200)), "no payback")
    def test_what_the_spend_brings_in_counts(self):
        self.assertEqual(self.why(self.g(cost=500, earns=400), self.led(surplus=200)), "picked")
    def test_a_cheap_building_that_costs_too_much_to_run_is_refused(self):
        self.assertEqual(self.why(self.g(cost=50, hires=100), self.led(surplus=200)), "running costs")     # 300 Dn a year of wages
        self.assertEqual(self.why(self.g(cost=50, hires=10), self.led(surplus=200)), "picked")
    def test_idle_money_may_be_spent_without_payback(self):
        self.assertEqual(self.why(self.g(cost=500), self.led(treasury=21000, surplus=0)), "picked")
    def test_the_surplus_is_shared_between_picks(self):
        d = copy.deepcopy(DEFAULT); d["max_picks"]["growth"] = 3
        dec = choose([self.g("a", cost=300), self.g("b", cost=300), self.g("c", cost=300)], self.led(treasury=9000, surplus=600, cushion=20000), d)
        self.assertEqual(len(dec["picks"]), 2); self.assertEqual([r for _, r in dec["rejected"]], ["no payback"])
    def test_safety_needs_only_the_money(self):
        self.assertEqual(self.why(self.g(cost=500, cls="safety"), self.led(surplus=0)), "picked")
    def test_a_loss_year_still_blocks_growth(self):
        led = dict(self.led(surplus=-900), last_net=-900)
        self.assertEqual(self.why(self.g(cost=50), led), "loss year")
    def test_a_spend_that_pays_for_itself_is_not_blocked_by_a_loss_year(self):
        led = dict(self.led(surplus=-900), last_net=-900)
        self.assertEqual(self.why(self.g(cost=300, earns=1200, hires=30), led), "picked")
        self.assertEqual(self.why(self.g(cost=300, earns=80, hires=30), led), "loss year")
    def test_tarsus_district_stage_fits_the_surplus(self):
        from ap import hands
        led, _ = fixture("Tarsus", services=False); led.update(cushion=9180, wage=32)
        earns = hands.resident_earns(_rd("Tarsus", "finance"), _rd("Tarsus", "labour"), 4352)
        self.assertAlmostEqual(earns, (8786 - 7101) / 4352)
        self.assertEqual(self.why(self.g("district", cost=240, earns=earns * 440 / 4), led), "picked")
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
