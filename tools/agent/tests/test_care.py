"""The check after a month, on canned screens."""
import os, sys, tempfile, types, unittest
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from ap import care, search
FULL = "- Food Production: priority, need 20, have 20\n- Military: no priority, need 40, have 0\n"


class Care(unittest.TestCase):
    def setUp(self):
        self.d, self.acts, self.state = tempfile.TemporaryDirectory(), [], {}
        self.addCleanup(self.d.cleanup)
        self.screens = {"idle": "", "ruins": "", "labour": FULL, "housing": "Food: 3 months in store", "building": "Market at (2,0), 2x2: workers 0/5"}
        grid = {(x, y): "=" if y == 5 else "." for x in range(12) for y in range(6)}
        self.city = types.SimpleNamespace(look=lambda k, *a: self.screens[k], grid=lambda o=None: grid, folder=self.d.name)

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

    def test_useless_is_remembered_while_its_ruin_lies_there(self):
        self.month("market at (2,2): no houses in reach")
        self.screens["ruins"] = "- market at (2,2), 2x2: 40 Dn, 5 workers\n"
        self.month(); self.month()
        self.assertEqual(self.state["useless"], {("market", 2, 2)})
        self.screens["ruins"] = ""; self.month()
        self.assertEqual(self.state["useless"], set())


if __name__ == "__main__":
    unittest.main()
