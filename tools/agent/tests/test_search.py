"""The one search for a building's place, on small drawn cities."""
import os, sys, types, unittest
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from ap import search


def city(rows, size=1, need="", points=0, stores="", chain="", treasury=1000, refuse=(), failed=()):
    """A city from a drawing: = is the city's road, - a road that does not join it, / stairs, h a house, t a tree, . clear land, anything else is in the way."""
    grid = {(x, y): c for y, row in enumerate(rows) for x, c in enumerate(row)}
    fits = {(x, y): "0" if all(grid.get(z, "#") in ".t" for z in search.square(x, y, size)) else "." for x, y in grid}
    maps = {None: {k: "=" if c == "-" else c for k, c in grid.items()}, "roads": {k: c if c in "=-t" else {"/": ":", ".": "+"}.get(c, ".") for k, c in grid.items()}}
    tried = []

    def look(kind, *a):
        if kind == "overlay":
            return "Plots for it (%dx%d, 50 Dn, 5 workers, desirability %d within 2 tiles)" % (size, size, points)
        return {"finance": "treasury %d" % treasury, "stores": stores, "chain": chain}[kind]

    def plan(orders):
        tried.append(orders[-1])
        at = (orders[-1]["x"], orders[-1]["y"])
        return ["%d. done for 4 Dn." % i for i in range(1, len(orders))] + \
            ["9. it at (%d,%d): not built: rock." % at if at in refuse else "9. built it at (%d,%d) for 50 Dn." % at]
    return types.SimpleNamespace(look=look, plan=plan, tried=tried, failed=lambda what: failed, grid=lambda o=None: fits if o and o.startswith("fit_") else maps.get(o, {}))


class Search(unittest.TestCase):
    def test_a_service_goes_where_the_houses_are(self):
        c = city(["............", "============", "..........hh"])
        orders, at = search.find(c, "library")
        self.assertEqual(at[1] in (0, 2) and at[0] >= 8, True)
        self.assertEqual(len(orders), 1)                                 # a road is there already

    def test_no_houses_in_reach_is_said_and_nothing_is_tried(self):
        c = city(["............", "============", "............"])
        self.assertEqual(search.find(c, "library"), (None, "no houses within 20 tiles by road"))
        self.assertEqual(c.tried, [])

    def test_a_workplace_is_close_to_its_supplier_by_road_and_gets_its_road(self):
        rows = ["#" * 14, "==========.###", "##########....", "##########...."]
        c = city(rows, size=2, stores="Granary 1 at (0,2), workers 6/6.")
        orders, at = search.find(c, "wheat_farm")
        self.assertEqual(at, (10, 2))
        self.assertEqual([o["do"] for o in orders], ["drag", "build"])   # one tile of road, then the farm

    def test_the_road_that_joins_nothing_does_not_count(self):
        c = city(["-----#=====", "......#....", "......#...."], stores="Granary 1 at (0,1), workers 6/6.")
        self.assertIsNone(search.find(c, "wheat_farm")[0])

    def test_the_way_goes_over_stairs_and_leaves_them_alone(self):
        c = city(["====....####", "#######/####", "#######...##", "########..##"], size=2, stores="Granary 1 at (0,1), workers 6/6.")
        orders, at = search.find(c, "wheat_farm")
        self.assertEqual(at, (8, 2))
        self.assertEqual([(o["x1"], o["y1"], o["x2"], o["y2"]) for o in orders[:-1]], [(3, 0, 7, 0), (7, 2, 7, 2)])

    def test_what_is_missing_is_said_in_figures(self):
        stores = "Granary 1 at (0,1), workers 6/6."
        apart = city(["====#...", "#####..."], size=2, stores=stores)
        self.assertEqual(search.find(apart, "wheat_farm")[1], "2 places suit a wheat farm, the nearest at (5,0); none can be joined to the city by road")
        long = city(["=" * 4 + "." * 51 + "#", "#" * 54 + "..", "#" * 54 + ".."], size=2, stores=stores)
        self.assertIn("can be joined to the city by road; the nearest, at (54,1), needs 51 tiles of new road, he builds at most 40", search.find(long, "wheat_farm")[1])
        far = city(["=" * 30 + "." * 20 + "##", "#" * 49 + "...", "#" * 50 + ".."], size=2, stores=stores)
        self.assertRegex(search.find(far, "wheat_farm")[1], r"is 4\d tiles by road from its granary, at most 40 will do")

    def test_not_where_one_was_pulled_down(self):
        rows = ["....", "====", "hh.."]
        first = search.find(city(rows), "library")[1]
        self.assertNotEqual(search.find(city(rows, failed=[first]), "library")[1], first)

    def test_true_reasons(self):
        rows = ["......", "======"]
        self.assertEqual(search.find(city(rows), "wheat_farm")[1], "no granary for it to work with")
        self.assertEqual(search.find(city(rows, treasury=20), "wheat_farm")[1], "not enough money")
        self.assertEqual(search.find(city(["######", "======"]), "library")[1], "no land here suits it")

    def test_the_next_best_when_the_game_refuses(self):
        rows = ["....", "====", "hh.."]
        first = search.find(city(rows), "library")[1]
        self.assertNotEqual(search.find(city(rows, refuse=[first]), "library")[1], first)

    def test_a_store_goes_where_it_shortens_most_ways(self):
        road = {(x, 0) for x in range(60)}
        worth = search.for_workplaces([(10, 1, 3), (14, 1, 3), (50, 1, 3)], [(47, 1, 3)], road)
        self.assertEqual(max(worth, key=worth.get)[0] in range(10, 18), True)
        self.assertLess(worth[(50, 0)], worth[(12, 0)])

    def test_an_ugly_building_keeps_away_from_houses(self):
        looks = search.looks([(5, 5)], -4, 2, 1)
        self.assertEqual((looks[(6, 5)], looks[(7, 5)], looks[(8, 5)], looks[(5, 5)]), (-4, -2, 0, 0))


if __name__ == "__main__":
    unittest.main()
