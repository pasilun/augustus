#!/usr/bin/env python3
"""Ledger row on the five fixtures (text screens of the grown saves). python3 tools/agent/tests/test_ledger.py"""
import os, sys, unittest
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "agent"))
from ap import ledger
FX = os.path.join(ROOT, "test", "fork-saves", "fixtures")
CITIES = ["Lugdunum", "Mediolanum", "Tarsus", "Valentia", "Syracusae"]
def rd(c, s):
    with open(os.path.join(FX, "%s.%s.txt" % (c, s))) as f:
        return f.read()
def row(c):
    return ledger.row(0, rd(c, "ratings"), rd(c, "finance"), rd(c, "housing"), [], [], rd(c, "labour"), rd(c, "religion"), rd(c, "risk"), rd(c, "scenario"))
class T(unittest.TestCase):
    def test_all_keys_on_all_five(self):
        for c in CITIES:
            r = row(c)
            for k in ("workers", "coverage", "gods", "risk", "future"):
                self.assertIn(k, r, (c, k))
            self.assertGreaterEqual(len(r["workers"]["sectors"]), 8, c)
            self.assertIsNotNone(r["workers"]["unemployed"], c)
            self.assertEqual(sorted(r["gods"]), ["ceres", "mars", "mercury", "neptune", "venus"], c)
            for k, v in r["coverage"].items():
                self.assertTrue(v is not None and 0 <= v <= 100, (c, k, v))
            self.assertIsNotNone(r["risk"]["urgent"], c)
            self.assertIsNotNone(r["future"]["requests"], c)
    def test_tarsus_values(self):
        r = row("Tarsus")
        self.assertEqual(r["workers"]["sectors"]["Industry and Commerce"], {"need": 554, "have": 528, "priority": False})
        self.assertTrue(r["workers"]["sectors"]["Food Production"]["priority"])
        self.assertEqual(r["workers"]["unemployed"], 0)
        self.assertEqual(r["gods"]["ceres"], {"mood": 72, "coverage": 100, "wrath": 0, "since": 91})
        self.assertEqual(r["risk"], {"fire_max": 40, "damage_max": 100, "urgent": 0})
        self.assertEqual((r["coverage"]["fire"], r["coverage"]["damage"]), (60, 50))
        self.assertEqual(r["future"]["invasions"], 0)
    def test_water_coverage_counts_blocked_people(self):
        r = row("Tarsus")      # 10 of 4352 people sit in the "no water" group
        self.assertEqual(r["coverage"]["water"], 100)   # 99.77% rounds to 100
        self.assertLess(r["coverage"]["education"], r["coverage"]["water"])
    def test_empty_screens_give_none_not_a_crash(self):
        r = ledger.row(0, "", "", "", [], [])
        self.assertIsNone(r["workers"]["unemployed"]); self.assertIsNone(r["risk"]["fire_max"])
    def test_for_arbiter_reads_the_row(self):
        r = row("Tarsus")
        v = ledger.for_arbiter(r)
        self.assertEqual(v["unemployed"], r["workers"]["unemployed"]); self.assertEqual(v["treasury"], r["treasury"])
        self.assertIn(v["last_net"], (0, r["net"]))
    def test_for_arbiter_break_even_and_loss(self):
        self.assertEqual(ledger.for_arbiter({"net": -200, "treasury": 5, "workers": {"unemployed": 3}})["last_net"], 0)
        self.assertEqual(ledger.for_arbiter({"net": -900, "treasury": 5, "workers": {"unemployed": 3}})["last_net"], -900)
        self.assertIsNone(ledger.for_arbiter({"treasury": 5})["last_net"])
if __name__ == "__main__":
    unittest.main()
