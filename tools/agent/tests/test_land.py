#!/usr/bin/env python3
"""ap/land.py on small hand-drawn maps and on the six scanned bench maps. python3 tools/agent/tests/test_land.py"""
import json, os, sys, unittest
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "agent"))
from ap import land, ledger
FX = os.path.join(ROOT, "test", "fork-saves", "fixtures")
CITIES = ["Lugdunum", "Mediolanum", "Tarsus", "Valentia", "Syracusae", "Mediolanum0912"]
def grid(*rows):
    return {(x, y): ch for y, r in enumerate(rows) for x, ch in enumerate(r) if ch != " "}
def fx(city):
    with open(os.path.join(FX, city + ".grid.json")) as f:
        return land.from_rows(json.load(f))
class T(unittest.TestCase):
    def test_rows_round_trip(self):
        g = grid("..=", " h~")
        self.assertEqual(land.from_rows(land.to_rows(g)), g)
    def test_water_splits_areas_and_trees_are_not_free(self):
        g = grid("..~mm", ".,~mt")
        a = land.areas(g)
        self.assertEqual(sorted(len(t) for t in a), [3, 4])
        s = land.survey(g, min_tiles=1)
        self.assertEqual((s["free"], s["reservoir"], s["meadow"], s["trees"]), (7, 1, 3, 1))
        self.assertEqual(sum(x["trees"] for x in s["areas"]), 1)      # the tree is beside the east area only
        self.assertEqual(sum(x["water"] for x in s["areas"]), 4)      # both areas touch the same two water tiles
    def test_near_road_and_house_distance(self):
        s = land.survey(grid("=.....h"))
        a = s["areas"][0]
        self.assertEqual((s["near_road"], a["house_distance"], a["box"]), (2, 1, (1, 0, 5, 0)))
    def test_no_houses_and_no_road(self):
        s = land.survey(grid("....."))
        self.assertIsNone(s["areas"][0]["house_distance"]); self.assertIsNone(s["housing"])
    def test_housing_area_prefers_road_room_over_meadow(self):
        s = land.survey(grid("=mmmm", "~~~~~", "=...."))
        self.assertEqual(s["housing"]["meadow"], 0)
    def test_six_cities_have_land_and_a_housing_area(self):
        for c in CITIES:
            s = land.survey(fx(c))
            self.assertGreater(s["free"], 3000, c)
            self.assertIsNotNone(s["housing"], c)
            self.assertIsNotNone(s["housing"]["house_distance"], c)
            self.assertGreaterEqual(s["near_road"], 500, c)
    def test_tarsus_values(self):
        s = land.survey(fx("Tarsus"))
        self.assertEqual((s["free"], s["reservoir"], s["near_road"], s["meadow"], s["trees"]), (6726, 579, 604, 0, 2677))
        self.assertEqual(s["housing"]["box"], (0, 79, 66, 119))
    def test_ledger_row_gains_land(self):
        r = ledger.row(0, "", "", "", [], [], grid=fx("Tarsus"))
        self.assertEqual((r["land"]["free"], r["land"]["reservoir"]), (6726, 579))
        self.assertIsNone(ledger.row(0, "", "", "", [], [])["land"])
if __name__ == "__main__":
    unittest.main()
