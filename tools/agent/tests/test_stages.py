#!/usr/bin/env python3
import os, sys, tempfile, unittest
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import stages
from steward import city, facts, hands, places, town, town2


class T(unittest.TestCase):
    # ---- the bench
    def test_earned_over_new_year(self):
        rows = [{"year": 1, "exports": 100, "last_exports": 7}, {"year": 1, "exports": 150, "last_exports": 7}, {"year": 2, "exports": 0, "last_exports": 180},
                {"year": 2, "exports": 40, "last_exports": 180}]
        self.assertEqual(stages.earned(rows), 50 + 30 + 40)
        self.assertEqual(stages.earned(rows[:1]), 0)

    def test_verdict_needs_more_than_the_spread(self):
        self.assertEqual(stages.verdict([10, 12, 11], [12, 13, 12]), "same")
        self.assertEqual(stages.verdict([10, 12, 11], [14, 15, 14]), "better")
        self.assertEqual(stages.verdict([10, 12, 11], [14, 15, 14], -1), "worse")
        self.assertEqual(stages.verdict([10, 10, 10], [5, 20, 14]), "same")        # the new run's own spread counts too
        self.assertEqual(stages.verdict([10], [10]), "same")

    def test_together(self):
        self.assertEqual([stages.together(v) for v in (["same"], ["same", "worse"], ["better", "worse"])], ["same", "worse", "mixed"])

    def test_judge(self):
        self.assertIsNone(stages.judge("oil_workshop", True, 12, True, None))
        self.assertEqual(stages.judge("oil_workshop", False, 12, False, None), "no road to the city")
        self.assertEqual(stages.judge("oil_workshop", True, None, True, None), "no supplier on its roads")
        self.assertEqual(stages.judge("oil_workshop", True, 80, True, None), "supplier too far")
        self.assertIsNone(stages.judge("warehouse", True, 0, True, None))
        self.assertEqual(stages.judge("library", True, False, True, None), "no houses in reach")
        self.assertEqual(stages.judge("library", True, True, False, None), "no workers")
        self.assertEqual(stages.judge("housing", True, None, None, False), "nobody moved in")

    def test_truth(self):
        self.assertEqual(stages.truth("worker", 0, "no free workers for farms"), "refused")
        self.assertEqual(stages.truth("worker", 6, "no free workers for farms"), "built anyway")
        self.assertEqual([stages.truth("money", 0, w) for w in ("no plot", "")], ["wrong reason", "no reason"])

    def test_city_streets(self):
        grid = {(x, 0): "=" for x in range(9)}
        grid.update({(x, 5): "=" for x in range(3)})
        grid.update({(x, 6): "h" for x in range(3)})
        road = {k for k, c in grid.items() if c == "="}
        self.assertEqual(sorted(len(n) for n in stages.networks(road)), [3, 9])
        self.assertEqual(stages.city_streets(road, grid), {(0, 5), (1, 5), (2, 5)})          # not the longest, the one with houses

    def test_courses_can_be_read(self):
        for courses in list(stages.ASKS.values()) + list(stages.REPLAYS.values()):
            for c in courses:
                hands.parse(c)
        self.assertEqual({len(c) for c in stages.REPLAYS.values()}, {5})
        self.assertRaises(ValueError, hands.parse, "homes=many")

    def test_town_taken(self):
        self.assertEqual(stages.town_taken({}, town.TOWN), 1)
        self.assertEqual(stages.town_taken({(x, y): "." for x in range(160) for y in range(160)}, town2.TOWN), 0)

    def test_jobs(self):
        jobs = stages.jobs_for("replay", ["1-start"], [0, 2], None, "/x")
        self.assertEqual([(j["stage"], j["delay"], j["years"]) for j in jobs[:2]], [("6-grown", 15, 5), ("6-grown", 17, 5)])
        self.assertEqual(len({j["folder"] for j in jobs}), 8)

    # ---- the steward
    def test_sums(self):
        self.assertEqual([hands.sums("work", 1000, q) for q in range(4)], [250, 333, 500, 1000])
        self.assertEqual([hands.sums("houses", 1000, q) for q in range(4)], [0, 500, 0, 1000])
        self.assertEqual([hands.sums("food", 1000, q) for q in range(4)], [1000, 0, 0, 0])
        self.assertEqual(hands.sums("work", 200, 0), 130)              # too small a part buys nothing
        self.assertEqual(hands.sums("food", -40, 0), 0)

    def test_routes_and_chains(self):
        text = "- Tarraco: open. Buys: Oil 5/15; Pottery 0/25; Sells: Iron\n- Capua: closed. Buys: Wine 0/15;\nPrices (buy/sell): Oil 180/140; Pottery 180/140;"
        self.assertEqual(facts.routes(text)["Oil"], [5, 15, 140])
        self.assertNotIn("Wine", facts.routes(text))
        line = "- Weapons: raw Iron (0 producers, 0 in warehouses, the land has none); 2 workshops (1 idle for lack of raw material, 20 workers); 3 in warehouses; made 0"
        self.assertEqual(facts.chains(line)["Weapons"], dict(raw=0, rawstock=0, none=True, shops=2, idle=1, stock=3))

    def test_idle(self):
        self.assertEqual(facts.idle("Idle: 1 buildings, 0 workers.\n- wheat_farm at (62,119): no road to the city\n"),
                         {("wheat_farm", 62, 119): "no road to the city"})

    def test_farm_plots(self):
        grid = {(x, y): "." for x in range(12) for y in range(12)}
        grid.update({(x, 0): "=" for x in range(12)})
        grid[(5, 7)] = "m"
        x, y, clear, path, new = next(places.farm_plots(grid))
        self.assertTrue(x - 1 <= 5 <= x + 3 and y - 1 <= 7 <= y + 3)   # a meadow within a tile
        self.assertEqual(len(new), y - 1)                              # straight up to the road
        self.assertEqual((clear, path[0][1]), (set(), 0))
        self.assertIsNone(next(places.farm_plots({k: "." if c == "m" else c for k, c in grid.items()}), None))

    def test_drags(self):
        self.assertEqual(places.drags({(3, 1), (4, 1), (6, 1)}, [(0, 0), (0, 1), (0, 2), (1, 2)]),
                         [{"do": "drag", "what": "clear_land", "x1": 3, "y1": 1, "x2": 4, "y2": 1}, {"do": "drag", "what": "clear_land", "x1": 6, "y1": 1, "x2": 6, "y2": 1},
                          {"do": "drag", "what": "road", "x1": 0, "y1": 0, "x2": 0, "y2": 2}, {"do": "drag", "what": "road", "x1": 0, "y1": 2, "x2": 1, "y2": 2}])

    def test_what_was_built(self):
        c = city.City("/nowhere")
        c.order = lambda o: "- built library at (104,134) for 75 Dn.\n- library: 1 of 1 placed near (97,126).\n- road from (1,2) to (1,4): done for 12 Dn.\n" \
                            "- wheat_farm at (65,137), 3x3: not built: a building stands there for 9 Dn"
        self.assertEqual(c.do([{}]), [("library", 104, 134, 75), (None, 0, 0, 12)])
        self.assertEqual(places.built(c, [{}]), [("library", 104, 134, 87)])

    def test_game_folder_and_memory(self):
        with tempfile.TemporaryDirectory() as d:
            source, save = os.path.join(d, "c3"), os.path.join(d, "a.svx")
            os.makedirs(os.path.join(source, "saves"))
            for name in ("c3.eng", "augustus.ini", "old.svx"):
                open(os.path.join(source, name), "w").close()
            open(save, "w").close()
            city.fill_data(source, os.path.join(d, "data"), save)
            self.assertEqual(sorted(os.listdir(os.path.join(d, "data"))), ["augustus.ini", "c3.eng", "start.svx"])
            self.assertFalse(os.path.islink(os.path.join(d, "data", "augustus.ini")))         # the game writes it
            c = city.City(d)
            self.assertIsNone(c.recall("towns"))
            c.remember("towns", ["east"])
            c.remember("sold", {})
            self.assertEqual((c.recall("towns"), c.recall("sold")), (["east"], {}))


if __name__ == "__main__":
    unittest.main()
