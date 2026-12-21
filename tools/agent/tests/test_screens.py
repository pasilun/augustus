#!/usr/bin/env python3
"""Parser tests on saved screens of the five grown saves. Run: python3 tools/agent/tests/test_screens.py"""
import os, sys, unittest
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "agent"))
from ap import screens, incidents, ledger
FX = os.path.join(ROOT, "test", "fork-saves", "fixtures")
def rd(city, sc):
    return open(os.path.join(FX, "%s.%s.txt" % (city, sc))).read()
CITIES = ["Lugdunum", "Mediolanum", "Tarsus", "Valentia", "Syracusae"]
class T(unittest.TestCase):
    def test_ratings_all(self):
        for c in CITIES:
            r = screens.ratings(rd(c, "ratings"))
            for k in ("culture", "prosperity", "peace", "favour", "population"):
                self.assertIsNotNone(r[k], (c, k))
            self.assertGreater(r["population"][1], 0)
    def test_ratings_lugdunum(self):
        r = screens.ratings(rd("Lugdunum", "ratings"))
        self.assertEqual(r["culture"], (73, 65)); self.assertEqual(r["population"], (4426, 5000))
        self.assertEqual(r["favour"], (72, 45)); self.assertEqual(r["prosperity_cap"], 38)
    def test_finance_all(self):
        for c in CITIES:
            f = screens.finance(rd(c, "finance"))
            for k in ("treasury", "tax", "income", "spending", "net"):
                self.assertIsNotNone(f[k], (c, k))
    def test_finance_lugdunum(self):
        f = screens.finance(rd("Lugdunum", "finance"))
        self.assertEqual((f["treasury"], f["tax"], f["income"], f["net"]), (1215, 7, 7320, -895))
        self.assertEqual(f["biggest"], "wages")
    def test_housing_all(self):
        for c in CITIES:
            h = screens.housing(rd(c, "housing"))
            self.assertGreater(h["people"], 1000, c); self.assertIsNotNone(h["level"], c)
            self.assertIsNotNone(h["food_months"], c); self.assertGreater(len(h["groups"]), 0, c)
    def test_housing_lugdunum(self):
        h = screens.housing(rd("Lugdunum", "housing"))
        self.assertEqual((h["houses"], h["people"]), (152, 4426)); self.assertEqual(h["groups"][0]["houses"], 23)
    def test_messages_and_incidents(self):
        for c in CITIES:
            m = screens.messages(rd(c, "messages"))
            self.assertGreater(len(m), 0, c)
        m = [dict(type=41, year=-100, month=3, p1=0, p2=0)]
        self.assertEqual(incidents.named(m)[0]["name"], "wrath of Ceres")
        self.assertIn("wrath of Ceres", incidents.cause(m, 4251, 0))
        self.assertIsNone(incidents.cause(m, 4251, 4200))
        seen = set(); self.assertEqual(len(incidents.new_since(m, seen)), 1); self.assertEqual(len(incidents.new_since(m, seen)), 0)
    def test_ledger_row(self):
        for c in CITIES:
            r = ledger.row(0, rd(c, "ratings"), rd(c, "finance"), rd(c, "housing"), [], [])
            for k in ("people", "culture", "prosperity", "peace", "favour", "treasury", "tax", "net", "food_months", "level"):
                self.assertIsNotNone(r[k], (c, k))
    def test_scenario(self):
        self.assertEqual(screens.scenario(rd("Lugdunum", "scenario"))["earthquake"], 0)
if __name__ == "__main__":
    unittest.main()
