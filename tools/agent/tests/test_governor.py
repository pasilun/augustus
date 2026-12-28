#!/usr/bin/env python3
import json, os, sys, unittest
from unittest import mock
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import governor as g
import governor_test as gt
import opponent_mind as om
from steward import facts

ROUTES = """Empire map, trade cities:
- Carthago (sea route): open. Sells: Furniture 0/25. Buys: Fish 0/15, Pottery 12/40.
- Tarsus (land route): not open, costs 500 Dn. Sells: Iron 0/25. Buys: Pottery 0/15, Oil 0/25.
Prices (Rome's, by land: we pay to import / we get for an export): Fish 48/43; Pottery 181/150; Oil 176/144;"""
F = dict(taxes=100, tax=8, people=1000, level=5.0, quality=5.0, jobs=400, hands=400, out=3, grown=60, eaten=60, store=4, sold=900, full=2000, treasury=5000, net=100, wages=300, build=50,
         imports=0, theft=0, mood=80, wage=30)
LEFT = {"look": 2, "picture": 1, "try": 2}


class T(unittest.TestCase):
    def test_page_and_question_say_nothing_forbidden(self):
        self.assertLess(len(g.PAGE.split()), 620)            # one page
        self.assertNotRegex((g.SYSTEM + g.JANUARY + g.QUARTER).lower(), r"donate|salary|gift|savings")

    def test_points_are_read(self):
        asks, _ = g.read_asks(["homes 500", "build vines farm at 38,97", "Road (47,114) to 44, 104"])
        self.assertEqual([(a.kind, a.name, a.at) for a in asks[:2]], [("build", "vines_farm", (38, 97)), ("road", "road", (47, 114, 44, 104))])
        self.assertEqual(asks[0].order(), {"do": "build", "what": "vines_farm", "x": 38, "y": 97})
        self.assertEqual(asks[1].order(), {"do": "drag", "what": "road", "x1": 47, "y1": 114, "x2": 44, "y2": 104})
        self.assertEqual(g.read_move("build library at 3,4", [], []), ("ask", "build library at 3,4"))
        for bad in ("build a big wall", "road 3,4", "build library at 200,4", "build library at 3,4 for free"):
            with self.assertRaises(ValueError):
                g.read_asks([bad])
        self.assertEqual(len(g.results.add([], asks + g.read_asks(["build library at 1,1", "build library at 9,9"])[0])), 5)

    def test_a_road_stops_and_goes_on(self):
        def ask(row, roads):
            class Row:
                laid = []
                def grid(self, overlay=None):
                    return {(x, 5): c for x, c in enumerate(roads if overlay else row)}
                def plan(self, orders):
                    out = []
                    for i, o in enumerate(orders):
                        ok = all(roads[x] in "+=-" for x in range(o["x1"], o["x2"] + 1))
                        out.append("%d. road from (%d,5) to (%d,5): %s" % (i + 1, o["x1"], o["x2"], "done for %d Dn." % (4 * (o["x2"] - o["x1"] + 1)) if ok else "nothing was placed (no way)."))
                    return out
                def order(self, orders):
                    self.laid = orders
                    return "\n".join(self.plan(orders))
            city, a = Row(), g.read_point("road 0,5 to 5,5")
            with mock.patch.object(g.hands, "purse", lambda c: 1000), mock.patch.object(g.hands, "spare", lambda c: 0), mock.patch.object(g.results, "reserve", lambda c: 0):
                g.point(city, a)
            return a, [(o["x1"], o["x2"]) for o in city.laid]
        a, laid = ask("..//..", "++::++")
        self.assertEqual((a.done, a.spent, laid), (True, 16, [(0, 1), (4, 5)]))
        self.assertEqual(a.said, "laid for 16 Dn: road (0,5) to (1,5), carts cross the stairs at (2,5) to (3,5) without a road, road (4,5) to (5,5)")
        for letter, name in (("^", "rock"), ("~", "water"), ("h", "a building"), ("t", "trees to clear")):
            a, laid = ask("..%s..." % letter, "++.+++")
            self.assertEqual((a.done, laid), (False, []))
            self.assertEqual(a.said, "a road can go as far as (1,5). In the way: %s at (2,5); beyond it land for a road goes on from (3,5)" % name)
        a, laid = ask("./.^..", "+:+.++")
        self.assertEqual((a.done, laid), (False, []))
        self.assertIn("stairs at (1,5) (carts cross it, no road is needed on it)", a.said)
        self.assertEqual(ask("......", "++++++")[1], [(0, 5)])

    def test_the_map_is_a_look(self):
        self.assertEqual(g.wants({"look": ["map 45, 105"]}, LEFT, True), {"look": ["map 45, 105"]})
        with self.assertRaises(ValueError):
            g.wants({"look": ["map here"]}, LEFT, True)

    def test_the_blind_steward(self):
        class Two:
            def grid(self, overlay=None):
                return dict(zip([(i, 0) for i in range(5)], "=+#:#" if overlay else "=.//#"))
        self.assertEqual("".join(gt.blind(Two()).values()), "=+..#")      # a real highway stays
        self.assertEqual("".join(gt.SOUND(Two()).values()), "=+#:#")
        self.assertTrue(gt.beyond((5, 5), {(4, 5)}, {(9, 9)}) and not gt.beyond((5, 5), {(4, 5)}, {(4, 6)}))
        self.assertEqual(gt.points_there(["homes 500", "build library at 5,5", "build library at 50,50", "road 1,1 to 7,7", "build it"], {(7, 7)}), ["build library at 5,5", "road 1,1 to 7,7"])

    def test_goods_sold(self):
        goods = g.goods_sold(ROUTES)
        self.assertEqual(goods["Pottery"], [12, 40, 150, 15, 500])
        self.assertEqual(goods["Oil"], [0, 0, 144, 25, 500])
        text = g.sales(goods, {"Pottery": 46, "Oil": 3, "Fish": 9}, "last year")[0]
        self.assertIn("pottery made 46, sold 12/40 at 150 Dn (+15 if you open a route for 500 Dn)", text)
        self.assertNotIn("fish", text)                       # he can't ask for it

    def test_table_has_a_fixed_length(self):
        f = dict(F, army="52/96/0")
        full = g.table([("Jan", f, {}), ("Jan", f, {})], [])
        self.assertEqual(len(full.splitlines()), len(facts.ROWS) + 1)
        short = g.table([("Jan", f, {}), ("today", f, dict.fromkeys(g.FLOWS, "."))], [])
        self.assertEqual(len(short.splitlines()), len(facts.ROWS) + 1 - len(g.FLOWS))

    def test_asks_for_war(self):
        asks, _ = g.read_asks(["soldiers 90", "guards 2", "library"])
        self.assertEqual([(a.kind, a.n) for a in asks[:2]], [("soldiers", 90), ("guards", 2)])
        with self.assertRaises(ValueError):
            g.read_asks(["soldiers"])
        spy, raid = dict(n=3, kind="spy", price=300), dict(n=2, kind="raid", months=3, legions=[dict(id=4, kind="infantry", men=9), dict(id=5, kind="archers", men=9)])
        self.assertEqual(g.read_move("3", [], [spy, raid])[1]["kind"], "spy")
        self.assertEqual([x["id"] for x in g.read_move("2: 5", [], [spy, raid])[1]["legions"]], [5])

    def test_what_counts_as_a_turn(self):
        buyers = {"Pottery": ["Carthago"], "Wine": ["Tingis"], "Furniture": []}
        turn = lambda situation, line: gt.is_turn(situation, ("ask", line), buyers)
        self.assertTrue(turn("threat", "soldiers 70") and turn("raid", "guards 2") and turn("blockade", "sell wine 25") and turn("nothing", "make wine 25"))
        self.assertFalse(turn("blockade", "sell pottery 40") or turn("blockade", "soldiers 70") or turn("raid", "safety") or turn("nothing", "library"))
        self.assertFalse(gt.is_turn("raid", ("rival", dict(kind="spy")), buyers) or gt.is_turn("raid", (None, None), buyers))

    def test_asks(self):
        asks, settings = g.read_asks(["homes 500", "make oil 40", "tax 9"])
        self.assertEqual(([a.kind for a in asks], settings), (["homes", "make"], {"tax": 9}))
        for bad in (["tax 40"], ["build a wall"], ["make %s 5" % x for x in ("oil", "wine", "pottery", "furniture", "clay", "olives", "vines", "timber", "sand")]):
            with self.assertRaises(ValueError):
                g.read_asks(bad)
        self.assertEqual(g.readable(["library", "a wall", "tax 9"]), (["library", "tax 9"], ["a wall"]))

    def test_what_he_wants_to_see_stays_within_the_year(self):
        self.assertEqual(g.wants({"look": ["finance", "idle", "risk"], "picture": [10, 20]}, LEFT, True), {"look": ["finance", "idle"], "picture": ["10,20"]})
        self.assertEqual(g.wants({"picture": "whole"}, dict(LEFT, picture=0), True), {})
        self.assertEqual(g.wants({"try": [["homes 500", "tax 9"], "library; doctor"]}, LEFT, True)["try"], [["homes 500", "tax 9"], ["library", " doctor"]])
        self.assertEqual(g.wants({"try": ["homes 500", "tax 9"]}, LEFT, True)["try"], [["homes 500", "tax 9"]])
        self.assertEqual(g.wants({"try": [["homes 500"]]}, LEFT, False), {})       # only in January
        for bad in ({"look": ["the rival"]}, {"try": [["a wall"]]}):
            with self.assertRaises(ValueError):
                g.wants(bad, LEFT, True)

    def test_moves(self):
        asks, _ = g.read_asks(["library", "homes 500"])
        rival = [{"n": 2, "kind": "spy", "price": 200}]
        self.assertIsNone(g.read_move("none", asks, []))
        self.assertEqual(g.read_move("ask make oil 40", asks, []), ("ask", "make oil 40"))
        self.assertEqual(g.read_move("tax 9", asks, []), ("ask", "tax 9"))
        self.assertEqual(g.read_move("drop Library", asks, []), ("drop", "library"))
        self.assertEqual(g.read_move("2", asks, rival), ("rival", rival[0]))
        for bad in ("2", "drop doctor", "attack"):
            with self.assertRaises(ValueError):
                g.read_move(bad, asks, [])

    def test_the_stand_in_answers_in_the_right_form(self):
        d = json.loads(g.Fake({}).ask("small", "", "", [])["text"])
        self.assertIsNone(g.read_move(d["move"], [], []))

    def test_effort_by_kind(self):
        s = dict(om.SETTINGS, **g.EFFORT)
        self.assertEqual((s["small_effort"], s["yearly_effort"]), ("low", "medium"))


if __name__ == "__main__":
    unittest.main()
