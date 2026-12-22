#!/usr/bin/env python3
"""ap/planner.py on hand-made maps and the six scanned bench maps. python3 tools/agent/tests/test_planner.py"""
import concurrent.futures, json, os, random, sys, traceback, unittest
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "agent"))
from ap import land, planner
FX = os.path.join(ROOT, "test", "fork-saves", "fixtures")
CITIES = ["Lugdunum", "Mediolanum", "Tarsus", "Valentia", "Syracusae", "Mediolanum0912"]
def fx(city):
    with open(os.path.join(FX, city + ".grid.json")) as f:
        return land.from_rows(json.load(f))
def field(w=40, h=20, ch=",", road=True):
    g = {(x, y): ch for x in range(w) for y in range(h)}
    if road:
        for x in range(w):
            g[(x, h - 1)] = "="
    return g
def cheb(a, b):
    return max(abs(a[0] - b[0]), abs(a[1] - b[1]))
def overlap(seed):
    """One random map: (what overlaps or broke, naming the seed, or None; reservoirs ordered)."""
    size = {"reservoir": 3, "granary": 3, "market": 2, "temple_ceres": 2, "medium_statue": 2}
    piped = 0
    try:
        rnd = random.Random(seed)
        w, h = rnd.randint(30, 50), rnd.randint(20, 36)
        g = field(w, h, ".")
        for x in range(rnd.randint(1, 3)):                        # water along the left edge
            g.update({(x, y): "~" for y in range(h - 1)})
        g.update({p: "T" for p in rnd.sample(sorted(g), rnd.randint(0, w * h // 12)) if g[p] == "."})
        d = planner.district(g)
        if d is None:
            return None, 0
        taken = {}
        for o in (o for s in d["stages"] for o in s["orders"]):
            if o.get("what") == "road":
                continue
            if o["do"] == "drag":
                what = o["what"]
                cells = [(x, y) for x in range(o["x1"], o["x2"] + 1) for y in range(o["y1"], o["y2"] + 1)]
            else:
                what = "reservoir" if o["do"] == "aqueduct" else o["type"]
                piped += what == "reservoir"
                cells = planner._square(o["x"], o["y"], size.get(what, 1))
            for p in cells:
                if p in taken:
                    return "seed %d: %s on %s at %s" % (seed, what, taken[p], p), piped
                taken[p] = what
    except Exception:
        return "seed %d: %s" % (seed, traceback.format_exc()), piped
    return None, piped
class Base(unittest.TestCase):
    def check(self, g, d, label=""):
        built = d["road"] + d["connect"]
        old = [p for p, c in g.items() if c in ("=", "#")]
        for p in d["lots"] + [c for cells in d["services"].values() for c in cells]:
            self.assertIn(g.get(p), (".", ","), (label, "not free", p))
        for p in built:
            self.assertIn(g.get(p), (".", ",", "=", "m"), (label, "road not free", p))
        for p in d["lots"]:
            self.assertTrue(any(cheb(p, r) <= 2 for r in built + old), (label, "lot without road", p))
            self.assertFalse(any(g.get((p[0] + i, p[1] + j)) in ("I", "f") for i in range(-2, 3) for j in range(-2, 3)), (label, "lot by industry", p))
        if d["water"] == "fountain":
            for p in d["lots"]:
                self.assertTrue(any(cheb(p, f) <= planner.FOUNTAIN_RANGE for f in d["fountains"]), (label, "lot without water", p))
        joined = set(d["road"]) | set(d["connect"])
        self.assertTrue(any((p[0] + i, p[1] + j) in set(old) or p in old for p in joined for i, j in ((0, 1), (0, -1), (1, 0), (-1, 0))), (label, "road not joined"))
class T(Base):
    def test_open_field_gets_the_full_district(self):
        g = field()
        d = planner.district(g)
        self.assertEqual((len(d["lots"]), d["water"], len(d["fountains"])), (45, "fountain", 2))
        self.check(g, d)
    def test_stages_are_road_water_houses_with_posts_market_statues(self):
        d = planner.district(field())
        self.assertEqual([s["name"] for s in d["stages"]], ["road and water", "houses", "market and temple", "statues"])
        kinds = [[o.get("type") or o.get("what") for o in s["orders"]] for s in d["stages"]]
        self.assertEqual(kinds[0].count("fountain"), 2)
        self.assertEqual((kinds[1][:2], set(kinds[1][2:])), (["prefecture", "engineers_post"], {"housing"}))
        self.assertEqual(kinds[2], ["market", "granary", "temple_ceres"])
    def test_statues_stand_on_free_land_and_reach_every_lot(self):
        g = field()
        d = planner.district(g)
        spots = [(o["x"], o["y"]) for o in d["stages"][3]["orders"]]
        cells = [c for p in spots for c in planner._square(p[0], p[1], 2)]
        busy = set(d["lots"] + d["road"] + d["connect"] + d["granary"]) | {p for c in d["services"].values() for p in c}
        self.assertTrue(0 < len(spots) <= len(d["lots"]) // planner.LOTS_A_STATUE)
        self.assertEqual(len(cells), len(set(cells)))
        self.assertFalse(set(cells) & busy)
        reached = [lot for lot in d["lots"] if any(cheb(lot, c) <= 4 for c in cells)]
        self.assertGreater(len(reached), 0.7 * len(d["lots"]))          # the road below leaves no room on that side
    def test_posts_stay_inside_when_the_outside_is_taken(self):
        g = field()
        a = planner.district(g)
        x, y = a["services"]["prefecture"][0]
        self.assertNotIn((x, y), a["lots"])
        self.assertNotIn((x, y), a["road"])
        self.assertEqual(planner.district(field(16, 7))["services"]["prefecture"][0][1], 4)
    def test_no_order_lands_on_another_building(self):          # buildings only: road drags are left out
        piped = 0
        with concurrent.futures.ProcessPoolExecutor() as pool:     # the 300 maps spread over the processors
            for failure, n in pool.map(overlap, range(300), chunksize=4):
                self.assertIsNone(failure)
                piped += n
        self.assertGreater(piped, 80)
    def test_housing_drags_cover_exactly_the_lots(self):
        d = planner.district(field())
        cells = []
        for o in [o for o in d["stages"][1]["orders"] if o["do"] == "drag"]:
            cells += [(x, y) for x in range(o["x1"], o["x2"] + 1) for y in range(o["y1"], o["y2"] + 1)]
        self.assertEqual(sorted(cells), sorted(d["lots"]))
    def test_rectangles_merge_matching_rows(self):
        cells = [(x, y) for x in range(3) for y in range(2)] + [(5, 0)]
        self.assertEqual(sorted(planner.rectangles(cells)), [(0, 0, 2, 1), (5, 0, 5, 0)])
    def test_no_room_gives_none(self):
        self.assertIsNone(planner.district(field(6, 5)))
    def test_dry_land_far_from_water_uses_wells(self):
        d = planner.district(field(ch="."))
        self.assertEqual(d["water"], "well")
    def test_dry_land_beside_water_builds_a_reservoir_first(self):
        g = field(ch=".")
        for x in range(40):
            g[(x, 0)] = "~"
        d = planner.district(g)
        self.assertEqual(d["water"], "fountain")
        self.assertEqual([o["type"] for o in d["stages"][0]["orders"] if o.get("type") == "reservoir"], ["reservoir"])
    def test_dry_land_far_from_water_is_piped_with_one_order(self):
        g = field(ch=".")
        for c in planner._square(36, 0, 3):
            g[c] = "R"
        d = planner.district(g)
        water = [o for o in d["stages"][0]["orders"] if o["do"] == "aqueduct" or o.get("type") == "reservoir"]
        self.assertEqual([(o["do"], o["to"]) for o in water], [("aqueduct", "reservoir")])
        self.assertEqual(d["stages"][0]["orders"][-1], water[0])              # fountains first, the aqueduct routes around them
        self.assertEqual(planner.district(g, pipes_ok=False)["water"], "well")
    def test_a_connector_reaches_the_road(self):
        g = field(30, 30, road=False)
        for x in range(30):
            g[(x, 29)] = "="
        d = planner.district(g, {"box": (0, 0, 29, 10)})
        self.assertTrue(d["connect"]); self.check(g, d)
    def test_taken_tiles_are_not_reused(self):
        g = field(60, 20)
        a = planner.district(g)
        b = planner.district(g, taken=set(a["lots"] + a["road"]))
        self.assertFalse(set(a["lots"]) & set(b["lots"]))
    def test_six_cities(self):
        for c in CITIES:
            g = fx(c)
            d = planner.district(g)
            self.assertIsNotNone(d, c)
            self.assertGreaterEqual(len(d["lots"]), 13, c)        # Lugdunum: rock leaves room for the small size only
            self.check(g, d, c)
if __name__ == "__main__":
    unittest.main()
