"""The check after a month, on canned screens."""
import os, sys, tempfile, types, unittest
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from ap import care, search
FULL = "- Food Production: priority, need 20, have 20\n- Military: no priority, need 40, have 0\n"


class Care(unittest.TestCase):
    def setUp(self):
        self.d, self.acts, self.state = tempfile.TemporaryDirectory(), [], {}
        self.addCleanup(self.d.cleanup)
        self.screens = {"idle": "", "ruins": "", "labour": FULL, "housing": "Food: 3 months in store", "building": "Market at (2,0), 2x2: workers 0/5", "trade": "", "stores": "", "supply": ""}
        grid = {(x, y): "=" if y == 5 else "." for x in range(12) for y in range(6)}
        self.city = types.SimpleNamespace(look=lambda k, *a: self.screens[k], grid=lambda o=None: {k: "+" if c == "." and o == "roads" else c for k, c in grid.items()}, folder=self.d.name)

    def month(self, *idle):
        self.screens["idle"] = "Idle: %d buildings.\n" % len(idle) + "".join("- %s\n" % r for r in idle)
        self.acts.clear()
        return [r[-1] for r in care.monthly(self.city, lambda o: self.acts.append(o) or "- clear_land: done for 4 Dn.", self.state)]

    def test_mended_once_then_pulled_down_and_remembered(self):
        self.month()                                                     # what is idle in the first month was there before
        lost = "market at (2,0): no road to the city"
        self.assertEqual((self.month(lost), self.acts[0][0]["what"]), (["mended"], "road"))
        self.assertEqual(self.month(lost), ["pulled down"])
        self.assertEqual((care.failed(self.d.name, "market"), care.failed(self.d.name, "school")), ([(2, 0)], []))

    def test_a_new_reason_gets_its_month(self):
        self.month()
        self.month("market at (2,0): no road to the city")
        self.assertEqual(self.month("market at (2,0): no workers"), [])          # the road is there, the workers not yet
        self.assertEqual(self.month(), [])

    def test_a_market_may_sell_out_for_months(self):
        self.month()
        out = "market at (2,0): no stock"
        self.assertEqual([self.month(out) for _ in range(5)], [[]] * 5)
        self.month()                                                     # food came in: it starts afresh
        self.assertEqual(sum([self.month(out) for _ in range(7)], []), ["idle", "pulled down"])

    def test_what_time_mends_is_left_alone(self):
        self.month()
        self.screens.update(labour=FULL.replace("have 20", "have 10"), housing="Food: 0 months in store")
        for _ in range(5):
            self.assertEqual(self.month("market at (2,0): no stock", "doctor at (4,0): no workers"), [])
        self.screens["labour"] = FULL                                    # soldiers do not count
        self.month("doctor at (4,0): no workers"); self.month("doctor at (4,0): no workers")
        self.assertEqual(self.month("doctor at (4,0): no workers"), ["pulled down"])

    def test_the_old_ones_a_few_a_month(self):
        old = ["market at (%d,0): no houses in reach" % x for x in range(8)]
        self.month(*old)
        self.assertEqual([self.month(*old).count("idle"), self.month(*old).count("pulled down")], [care.OLD, care.OLD])

    def test_what_was_shut_opens_when_there_are_hands(self):
        shut, before = "dock at (2,0): shut", "clay_pit at (6,0): shut"
        self.month(before)
        self.screens["labour"] = FULL + "- 90 employed, 4 unemployed (6%)"
        self.assertEqual([self.month(shut, before), self.month(shut, before)], [[], ["not set going: no workers are free"]])
        self.screens["labour"] = FULL + "- 90 employed, 80 unemployed (6%)"
        self.assertEqual(sum([self.month(shut) for _ in range(care.AGAIN)], []), ["set going"])
        self.assertEqual(self.acts, [[{"do": "switch", "x": 2, "y": 0, "on": True}]])

    def test_a_store_that_takes_nothing_the_city_has(self):
        self.screens["trade"] = "- Wheat: 0 in warehouses, 0 in granaries; made 0\n- Oil: 0 in warehouses; made 3\n"
        self.screens["stores"] = "Granary 1 at (4,0), workers 6/6. Holds: nothing\n- Orders: refuses Wheat; accepts everything else\n" \
                                 "Warehouse 2 at (8,0), workers 6/6. Holds: nothing\n- Orders: refuses Wheat; accepts everything else\n"
        self.month(), self.month()
        self.assertEqual([(o["x"], o["good"], o["set"]) for a in self.acts for o in a], [(4, "all", "accept")])

    def test_raw_material_that_too_few_make(self):
        line = "- Pottery: raw Clay (%d producers, %d in warehouses%s); 4 workshops (%d idle for lack of raw material, 40 workers); 0 in warehouses\n"
        for made, stock, note, idle, out in ((1, 0, "", 2, ["clay_pit"]), (2, 0, "", 2, []), (1, 3, "", 2, []), (0, 0, ", the land has none", 4, []), (1, 0, "", 0, [])):
            self.assertEqual(care.lacking(line % (made, stock, note, idle)), out)

    def test_useless_is_remembered_while_its_ruin_lies_there(self):
        self.month("market at (2,2): no houses in reach")
        self.screens["ruins"] = "- market at (2,2), 2x2: 40 Dn, 5 workers\n"
        self.month(); self.month()
        self.assertEqual(self.state["useless"], {("market", 2, 2)})
        self.screens["ruins"] = ""; self.month()
        self.assertEqual(self.state["useless"], set())


if __name__ == "__main__":
    unittest.main()
