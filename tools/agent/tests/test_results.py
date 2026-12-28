#!/usr/bin/env python3
"""Asks as results: what is understood, how a year is counted, what is missing, and that nothing is begun that can't be staffed or paid."""
import os, sys, unittest, unittest.mock
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from steward import results
SUPPLY = "- Oil: raw Olives (2 producers, 0 in warehouses); 3 workshops (0 idle for lack of raw material, 30 workers); 0 in warehouses; made 15, used 5; 9 markets\n" \
         "- Weapons: raw Iron (0 producers, 0 in warehouses, the land has none); 0 workshops (0 idle for lack of raw material, 0 workers); 0 in warehouses; made 0"
ROUTES = "- Carthago Nova (land route): open. Sells: Wine 0/40. Buys: Wheat 0/15, Oil 3/25.\n- Tingis (sea route): closed. Opening it costs 600 Dn. Sells: Stone 3/25. Buys: Oil 0/15."


class Paper:
    """A city of screens: it takes orders and builds nothing."""
    def __init__(self, unemployed=0, treasury=9000, **screens):
        self.orders = []
        self.screens = dict(dict(supply=SUPPLY, routes=ROUTES, trade="- Oil: 3 in warehouses; made 15, used 5; no trade", labour="%d unemployed" % unemployed,
                                 finance="treasury %d Dn\n- Last year: income taxes 9000 = 9000; spending imports 900, wages 11000, construction 800, tribute 1000 = 13700; net -4700" % treasury, population="Housing for 900, room for 0 more"), **screens)

    def look(self, *a):
        return "x (2x2, 50 Dn, 10 workers, desirability -4 within 2 tiles)" if a[0] == "overlay" else self.screens.get(a[0], "")

    def grid(self, overlay=None):
        return {}

    def order(self, orders):
        self.orders += orders
        return ""
    do = order

    def history(self):
        return [{"month": 11, "people": 900}]

    def recall(self, key):
        return None


def one(line):
    return results.read(line)[0][0]


class T(unittest.TestCase):
    def test_read(self):
        said = [("homes 500", "homes", None, 500), ("make 40 loads of oil a year", "make", "Oil", 40), ("sell wine 25", "sell", "Wine", 25), ("a doctor for every house.", "service", "doctor", 95),
                ("theatre 70", "service", "theater", 70), ("Better houses", "better", None, None), ("- safety", "safety", None, 0), ("food for 6,400 people", "food", None, 6400),
                ("temple of ceres", "service", "temple_ceres", 95), ("libraries", "service", "library", 95)]
        for line, kind, what, n in said:
            a = one(line)
            self.assertEqual((a.kind, a.what, a.n), (kind, what, n), line)
        asks, settings = results.read("make oil 40 max 800\n\ntax 8")
        self.assertEqual((asks[0].n, asks[0].most, settings), (40, 800, {"tax": 8}))

    def test_what_is_not_understood_is_said(self):
        for line in ("fish 3", "homes", "homes 5 6", "make oil", "make fish 5", "sell doctor 5", "doctor 400", "salary 5", "gift lavish", "homes -1.5"):
            with self.assertRaises(ValueError, msg=line) as e:
                results.read("tax 8\n" + line)
            self.assertIn("SERVICE", str(e.exception))

    def test_every_form_in_the_menu_can_be_read(self):
        for good in results.GOODS:
            self.assertEqual(one("make %s 5" % good.lower()).what, good)
        for name, what in results.SERVED.items():
            self.assertEqual(one(name).what, what)

    def test_a_year_is_counted_over_january(self):
        a = one("make oil 40")
        for this, last in ((20, 9), (22, 9), (24, 9), (2, 26), (4, 26)):
            rate = results.count(a, this, last)
        self.assertEqual(rate, (2 + 2 + 4 + 2) * 12 / 4)

    def test_what_a_good_lacks(self):
        a = one("make oil 40")
        a.first = a.now = 15
        names = [s.what for s in results.goods_steps(Paper(), a, "Oil", 40)]
        self.assertEqual((names.count("olives_farm"), names.count("oil_workshop")), (5, 6))       # 40 / 5.8 less 2, 40 / 4.8 less 3
        with self.assertRaisesRegex(results.Stop, "no iron"):
            results.goods_steps(Paper(), a, "Weapons", 10)

    def test_he_builds_at_the_link_that_is_short(self):
        a = one("make oil 40")
        a.first = a.now = 15
        names = [s.what for s in results.goods_steps(Paper(supply=SUPPLY.replace("2 producers, 0 in", "2 producers, 60 in")), a, "Oil", 40)]
        self.assertEqual(names, ["oil_workshop"] * 6)                 # the olives in store feed them all
        self.assertIn("60 loads of olives in store, 3 workshops", a.link)
        a = one("sell oil 20")
        lies = Paper(trade="- Oil: 30 in warehouses; made 15, used 5; export above 0")
        self.assertEqual(results.sell_steps(lies, a), [])
        a.month = 3
        with self.assertRaisesRegex(results.Stop, "nothing to build"):
            results.sell_steps(lies, a)
        self.assertIn("30 loads of oil lie in the warehouses", a.link)

    def test_a_farm_without_a_place_does_not_stop_the_workshops_that_have_material(self):
        a, tried = one("make oil 40"), []

        def carry(city, ask, step):
            tried.append(step.what)
            if "farm" in step.what:
                raise results.Stop("no plot")
            return [(step.what, 1, 1)]
        with unittest.mock.patch.object(results, "carry", carry):
            results.month(Paper(500, supply=SUPPLY.replace("2 producers, 0 in", "2 producers, 15 in")), [a])
        self.assertEqual((tried, a.stop), (["oil_workshop"] * 2 + ["olives_farm"], "no plot"))

    def test_a_route_is_opened_only_if_it_is_needed(self):
        few, many = one("sell oil 20"), one("sell oil 40")
        steps = lambda a: [s.what for s in results.sell_steps(Paper(), a)]
        self.assertNotIn("route Tingis", steps(few))
        self.assertEqual([w for w in steps(many) if "farm" not in w and "shop" not in w], ["export", "dock", "route Tingis"])
        with self.assertRaisesRegex(results.Stop, "at most 40"):
            steps(one("sell oil 60"))

    def test_nothing_is_begun_without_hands_or_money(self):
        for city, line, why in ((Paper(5), "make oil 40", "needs 110 workers, 5 are free"), (Paper(500, 2100), "make oil 40", "100 can be spent and 2000 is kept back"),
                                (Paper(500), "make oil 40 max 300", "the limit leaves 300")):
            a = one(line)
            results.month(city, [a])
            self.assertIn(why, a.stop)
            self.assertEqual(city.orders, [])
            self.assertIn("stopped: ", results.answer(a))

    def test_the_same_ask_is_one_ask(self):
        asks, _ = results.read("homes 300\nlibrary\nlibraries\nhomes 500 max 900")
        self.assertEqual([(a.kind, a.n, a.most) for a in asks], [("homes", 500, 900), ("service", 95, None)])
        asks[0].spent, built = 100, asks[0].built
        results.add(asks, results.read("homes 800 max 200\nmake oil 20")[0])
        self.assertEqual([(a.kind, a.n, a.most) for a in asks], [("homes", 800, 300), ("service", 95, None), ("make", 20, None)])
        self.assertIs(asks[0].built, built)

    def test_food_says_what_it_counts(self):
        a = one("food 500")
        a.first = a.now = 6945
        a.people = 5451
        self.assertRegex(results.answer(a), "500 is fewer than live here: food N counts people, not loads: food for 6945 people a year.*5451 live here")

    def food(self, sells, treasury=9000, no_farm=None, room=1400, trade="no trade"):
        city = Paper(500, treasury, routes="- Gades (land route): open. Sells: %s. Buys: Oil 0/15.\nPrices: Fruit 50/45;" % sells, trade="- Fruit: 0 in warehouses, 0 in granaries; %s" % trade,
                     housing="10 farms or wharves (10 fully staffed)", population="Housing for %d, room for 0 more" % room)
        a = one("food 3000")
        a.now = a.first = 1400
        a.no_farm = no_farm
        return city, a

    def test_food_is_bought_when_no_farm_can_stand(self):
        self.assertEqual({s.what for s in results.food_steps(*self.food("Fruit 0/40"))}, {"farm"})
        self.assertEqual(results.food_steps(*self.food("Fruit 0/40", no_farm="no plot")), [results.Step("buy Fruit", 2000)])
        for sells, money, why in (("Wine 0/40", 9000, "no plot, and no trade city sells more food"), ("Fruit 0/40", 2500, "no plot; fruit from Gades would cost 2000 Dn")):
            with self.assertRaisesRegex(results.Stop, why):
                results.food_steps(*self.food(sells, money, "no plot"))

    def test_the_real_reason_no_farm_can_stand(self):
        city = Paper()
        city.look = lambda *a: "x (3x3, 40 Dn, 10 workers" if a[1:2] in (("fit_wheat_farm",), ("fit_fruit_farm",)) else ""
        with unittest.mock.patch.object(results.places, "place", lambda c, what, **k: ([], "no meadow left for " + what)):
            self.assertEqual(results.put(city, "farm", None, 0), ([], "no meadow left for wheat_farm"))

    def test_a_stop_says_what_would_work(self):
        for city, line, why in ((Paper(5), "make oil 40", "homes 300 would bring them"), (Paper(500), "make oil 40 max 300", r"max \d+ would do")):
            a = one(line)
            results.month(city, [a])
            self.assertRegex(a.stop, why)

    def test_no_new_quarter_without_food_for_it(self):
        with self.assertRaisesRegex(results.Stop, "no trade city sells more food"):
            results.feeds_more(*self.food("Wine 0/40", no_farm="no plot"))
        results.feeds_more(*self.food("Fruit 0/40", no_farm="no plot"))
        for trade, room, why in (("no trade", 2000, "food for 333 more is all that can be bought"),        # the route brings 20 of the 40 loads
                                 ("import up to 15", 1700, "food for 1666 people and room for 1700; no plot, and all food .* ordered already")):
            with self.assertRaisesRegex(results.Stop, why):
                results.feeds_more(*self.food("Fruit 0/40", no_farm="no plot", room=room, trade=trade))

    def test_food_where_the_game_offers_no_farm(self):
        """Tarsus: the farm was tried each month and the wheat abroad never came up."""
        with unittest.mock.patch.object(results, "offered", lambda city, what: None):
            city, a = self.food("Fruit 0/40")
            results.month(city, [a])
            self.assertIn({"do": "trade", "good": "fruit", "set": "import", "amount": results.STOCK}, city.orders)
            for sold, limit, why in ((12, 0, "Gades has brought 12 loads of fruit so far this year, about 20 of its 40"), (40, 15, "Gades has sold all its fruit for this year")):
                with self.assertRaisesRegex(results.Stop, "offers no farm here, and all food sold abroad is ordered already.*" + why):
                    results.food_steps(*self.food("Fruit %d/40" % sold, trade="import up to %d; a route sells it" % limit))


if __name__ == "__main__":
    unittest.main()
