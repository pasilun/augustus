"""Who looks after the unhappy houses, on canned screens."""
import os, sys, types, unittest
from unittest import mock
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from ap import search, unhappy
TENT = "Small tent at (%d,2), 1x1: %d people (room for 0 more). This house cannot evolve, as it %s\n- Happiness %d."
DRY, PLAIN = "does not have access to even the most primitive of water supplies", "needs nicer land."


class Unhappy(unittest.TestCase):
    def setUp(self):
        self.state, self.acts, self.homes, self.total, self.average, self.treasury, self.room = {}, [], {}, 1000, 6.0, 5000, True
        def look(kind, *a):
            return {"building": lambda: TENT % (a[0], *self.homes[a[0]]), "why": lambda: "WHY %s (1,2): BUILD - none." % a[0],
                    "housing": lambda: "Housing: 9 houses, %d people; a citizen's average house level %s (0 small tent" % (self.total, self.average),
                    "labour": lambda: "50 unemployed", "finance": lambda: "treasury %d" % self.treasury}[kind]()
        self.city = types.SimpleNamespace(look=look, grid=lambda o=None: {(x, 2): "9" if o else "h" for x in self.homes})
        find = lambda city, what, near, reserve: ([{"do": "build", "what": what}], near) if self.room else (None, "no place")
        patch = mock.patch.object(search, "find", find); patch.start(); self.addCleanup(patch.stop)

    def month(self, **homes):
        self.homes = {int(k[1:]): v for k, v in homes.items()}
        return [r[-1] for r in unhappy.monthly(self.city, lambda o: self.acts.append(o) or ("- built %s at" % o[0]["what"] if o[0]["do"] == "build" else "done for 2 Dn."), self.state)]

    def test_served_first_then_pulled_down(self):
        self.assertEqual([self.month(h1=(5, DRY, 10)) for _ in range(4)], [["served: well"], [], [], ["pulled down"]])

    def test_what_cannot_be_brought_falls_at_once(self):
        self.room = False
        self.assertEqual(self.month(h1=(5, DRY, 10), h2=(5, PLAIN, 10), h3=(5, PLAIN, 46)), ["pulled down"] * 2)

    def test_a_few_people_a_month(self):
        self.assertEqual(self.month(h1=(15, PLAIN, 10), h2=(15, PLAIN, 10)), ["pulled down"])      # 2% of 1000

    def test_a_new_house_gets_its_months(self):
        self.month(h1=(5, PLAIN, 60))
        self.assertEqual([self.month(h2=(5, PLAIN, 10)) for _ in range(4)], [[], [], [], ["pulled down"]])

    def test_not_in_a_village_of_tents_nor_a_poor_or_sad_city(self):
        for change in (dict(average=0.0, total=40), dict(treasury=399), dict(total=45)):
            self.setUp(); self.__dict__.update(change)
            self.assertEqual(self.month(h1=(5, PLAIN, 10)), [], change)


if __name__ == "__main__":
    unittest.main()
