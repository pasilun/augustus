#!/usr/bin/env python3
"""New parts of the city: whole, joined to the streets, with water, clear of what stands, and where homes cost least."""
import os, sys, types, unittest
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from ap import search
from steward import blocks, places


def ground(water=","):
    """Open land with one street along y = 20."""
    grid = {(x, y): water for x in range(5, 60) for y in range(5, 60)}
    grid.update({(x, 20): "=" for x in range(5, 60)})
    return grid


def city(grid, said=None):
    roads = lambda name=None: {k: "=" if c == "=" else "+" if c in ".,m" else "t" if c == "t" else "." for k, c in grid.items()} if name == "roads" else grid
    fine = lambda o: "x: done for 5 Dn." if o["do"] != "build" else "built it at (%d,%d) for 5 Dn." % (o["x"], o["y"])
    answer = lambda orders: "\n".join("%d. %s" % (i + 1, (said or fine)(o)) for i, o in enumerate(orders[0]["plan"]))
    return types.SimpleNamespace(grid=roads, order=answer, look=lambda *a: "Granary 1 at (30,17), workers")


class T(unittest.TestCase):
    def test_template(self):
        for n in blocks.LENGTHS:
            t = blocks.template(n)
            parts = [t["road"], t["lots"], t["fountains"]] + list(t["services"].values())
            tiles = [z for p in parts for z in p]
            self.assertEqual((len(tiles), len(set(tiles))), (6 * (n + 2),) * 2)
            for x, y in t["lots"]:                  # each within a fountain's reach and two tiles from the street
                self.assertTrue(any(max(abs(x - a), abs(y - b)) <= search.WATERS["fountain"] for a, b in t["fountains"]), n)
            w = blocks.wells(t)
            self.assertTrue(all(any(max(abs(x - a), abs(y - b)) <= search.WATERS["well"] for a, b in w["wells"]) for x, y in w["lots"]))

    def test_a_plan(self):
        grid = ground()
        orders, lots, dn = blocks.plan(city(grid))
        self.assertEqual(dn, 5 * len(orders))
        self.assertGreater(len(lots), 40)
        road = {k for k, c in grid.items() if c == "="} | {z for o in orders if o["what" if "what" in o else "type"] == "road" for z in blocks.tiles(o)}
        self.assertEqual(len(places.spread([(5, 20)], road)), len(road))        # all in one piece
        self.assertFalse(set(lots) & road)

    def test_what_stands_and_what_was_refused_is_left_alone(self):
        grid = ground()
        grid.update({(x, y): "h" for x in range(5, 60) for y in range(5, 20)})
        self.assertTrue(all(y > 20 for _, y in blocks.plan(city(grid))[1]))
        self.assertIn("refused", blocks.plan(city(ground(), lambda o: "road: nothing was placed"))[1])
        self.assertIn("not enough money", blocks.plan(city(ground(), lambda o: "x: not enough money"))[1])
        self.assertIn("no open ground", blocks.plan(city({(x, 20): "=" for x in range(50)}))[1])

    def test_dry_ground_gets_a_reservoir_or_wells(self):
        names = lambda grid: {o.get("what") or o.get("type") or o["do"] for o in blocks.plan(city(grid))[0]}
        self.assertIn("well", names(ground(".")))
        sea = ground(".")
        sea.update({(x, y): "~" for x in range(5, 60) for y in range(28, 60)})
        self.assertLessEqual({"reservoir", "fountain"}, names(sea))
        piped = ground(".")
        piped.update({(x, y): "R" for x in range(30, 33) for y in range(30, 33)})
        self.assertIn("aqueduct", names(piped))


if __name__ == "__main__":
    unittest.main()
