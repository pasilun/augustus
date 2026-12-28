#!/usr/bin/env python3
import os, sys, unittest
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from ap import planner, hands, arbiter, directive
from ap.directive import DEFAULT

class T(unittest.TestCase):
    def test_labour(self):
        t = ("- Industry and Commerce: priority, need 80, have 80\n- Food Production: priority, need 122, have 90\n- Prefectures: priority, need 36, have 36\n"
             "- Military: no priority, need 40, have 0\n- Governance/Religion: no priority, need 30, have 0\n")
        c, = hands.labour(t)
        self.assertEqual([o["sector"] for o in c.orders], ["industry", "religion", "food", "fire"])      # each goes before those set earlier
        self.assertEqual(c.cls, "survival")
        self.assertEqual(hands.labour(t.replace("need 80, have 80", "need 80, have 0")), [])             # the short ones come last already
        self.assertEqual(hands.labour(t.replace("have 90", "have 122").replace("need 30, have 0", "need 30, have 30")), [])
    def test_gods(self):
        t = "- Ceres: mood 76/100, coverage 100%, wrath bolts 0, 36 months since a festival.\n- Mars: mood 30/100, coverage 100%, wrath bolts 0, 2 months since a festival.\n- Venus: mood 50/100, coverage 100%, wrath bolts 0, 20 months since a festival."
        c = hands.gods(t)
        self.assertEqual(sorted(x.orders[0]["god"] for x in c), ["mars", "venus"])
    def test_gods_yearly(self):
        calm = "- Ceres: mood 80/100, coverage 100%, wrath bolts 0, 10 months since a festival.\n- Mars: mood 76/100, coverage 100%, wrath bolts 0, 30 months since a festival."
        self.assertEqual(hands.gods(calm), [])                                     # no yearly flag, nothing urgent
        c = hands.gods(calm, yearly=True, treasury=5000)
        self.assertEqual([x.orders[0]["god"] for x in c], ["mars"])                # lowest mood, festival over 24 months ago
        self.assertEqual(hands.gods(calm, yearly=True, treasury=900), [])          # under the 1,200 reserve
        content = "- Ceres: mood 80/100, coverage 100%, wrath bolts 0, 10 months since a festival."
        self.assertEqual(hands.gods(content, yearly=True, treasury=5000), [])      # content god: no festival
        wrath = "- Venus: mood 70/100, coverage 100%, wrath bolts 2, 3 months since a festival."
        self.assertEqual(len(hands.gods(wrath, yearly=True, treasury=5000)), 1)    # wrath bolts: festival
        urgent = "- Mars: mood 30/100, coverage 100%, wrath bolts 0, 2 months since a festival."
        self.assertEqual(len(hands.gods(urgent, yearly=True, treasury=5000)), 1)   # emergency and yearly name one god: one candidate
        self.assertEqual(len(hands.gods(urgent, treasury=100)), 1)                 # emergency ignores the yearly reserve
    def test_chains(self):
        sup = "- Pottery: raw clay (0 producers, 0 stock); 0 workshops; HOUSES USE IT\n- Oil: raw olives (2 producers, 5 stock); 0 workshops; HOUSES USE IT\n- Wine: raw vines (0 producers); 0 workshops; HOUSES USE IT\n- Weapons: raw iron (0 producers, the land has none); 0 workshops; HOUSES USE IT"
        sites = "- (10,12): fits now, road beside it\n- (30,30): needs a road"
        def look(*a):
            return sup if a[0] == "supply" else sites if a[0] == "sites" else ""
        c = hands.chains(look, set())
        names = sorted(x.key for x in c)
        self.assertEqual(names, [("Oil", "oil_workshop")])                                    # only half-built chains are repaired
        self.assertEqual(c[0].orders[0], {"do": "build", "type": c[0].key[1], "x": 10, "y": 12, "reach": True}); self.assertEqual(c[0].cls, "growth")
        self.assertEqual(hands.chains(look, {("Oil", "oil_workshop")}), [])
        self.assertEqual(hands.chains(lambda *a: sup if a[0] == "supply" else "- (3,3): needs a road", set()), [])   # no site with a road beside it
    def test_exports(self):
        sup = ("- Furniture: raw Timber (3 producers, 7 in warehouses); 4 workshops (0 idle); 1 in warehouses; made 14, used 14; 9 markets have it; export, a route buys it, HOUSES USE IT.\n"
               "- Pottery: raw Clay (0 producers); 18 workshops; 2 in warehouses; made 13, used 12; 9 markets have it; no trade, HOUSES USE IT.\n"
               "- Weapons: raw Iron (6 producers); 6 workshops; 40 in warehouses; made 22, used 0; export, a route buys it.\n"
               "- Oil: raw Olives (0); 0 workshops; 10 in warehouses; made 0, used 6; export, a route buys it, HOUSES USE IT.")
        hou = "- 12 houses, 328 people: It needs supplies of furniture provided to it by its local market."
        c = hands.exports(lambda *a: sup if a[0] == "supply" else hou)
        self.assertEqual([x.orders[0] for x in c], [{"do": "trade", "good": "furniture", "set": "export", "amount": 3}])   # 14 * 2 / 12 -> 3
        self.assertEqual(c[0].cls, "gating")
        self.assertEqual(hands.exports(lambda *a: sup if a[0] == "supply" else "- all fine"), [])                       # houses are not waiting for it
        self.assertEqual(hands.exports(lambda *a: sup if a[0] == "supply" else hou, floor_months=6)[0].orders[0]["amount"], 7)
    def test_restock(self):
        sup = ("- Pottery: raw Clay (0 producers, 3 in warehouses, the land has none, a route sells it); 8 workshops (6 idle for lack of raw material, 80 workers); 2 in warehouses; HOUSES USE IT.\n"
               "- Bricks: raw Sand (0 producers, 5 in warehouses); raw Clay (0 producers, 3 in warehouses); 2 workshops (1 idle for lack of raw material, 20 workers).")
        hou = "It needs supplies of pottery provided to it by its local market."
        trade = "- Clay: 3 in warehouses; made 0, used 10; import up to 5; a route sells it"
        look = lambda *a: {"supply": sup, "housing": hou, "trade": trade}[a[0]]
        self.assertEqual([x.orders[0] for x in hands.restock(look, 5000)], [{"do": "trade", "good": "clay", "set": "import", "amount": 16}])
        self.assertEqual(hands.restock(look, 1000), [])                                                   # no money
        for t, h in ((trade.replace("up to 5", "up to 16"), hou), (trade.replace("import up to 5", "no trade"), hou), (trade, "- all fine")):
            self.assertEqual(hands.restock(lambda *a: {"supply": sup, "housing": h, "trade": t}[a[0]], 5000), [])
    def test_imports(self):
        sup = ("- Pottery: raw Clay (0 producers, 6 in warehouses, the land has none, a route sells it); 18 workshops (11 idle for lack of raw material, 180 workers); made 13.\n"
               "- Bricks: raw Sand (0 producers, 6 in warehouses, the land has none, a route sells it); 2 workshops (3 idle for lack of raw material, 20 workers).\n"
               "- Oil: raw Olives (2 producers, 0 in warehouses, a route sells it); 4 workshops (2 idle for lack of raw material, 1 workers).")
        look = lambda *a: sup
        c = hands.imports(look, 500, 5000)
        self.assertEqual([x.orders[0]["good"] for x in c], ["clay"])               # the most idle workshops, one good only
        self.assertEqual(c[0].orders[0], {"do": "trade", "good": "clay", "set": "import", "amount": 15})
        self.assertEqual(hands.imports(look, -1, 5000), [])                        # loss year: no imports
        self.assertEqual(hands.imports(look, None, 5000), [])
        self.assertEqual(hands.imports(look, 500, 1500), [])                       # at the reserve
    def test_district(self):
        grid = {(x, y): "," for x in range(40) for y in range(20)}
        for x in range(40):
            grid[(x, 19)] = "="
        def looks(room, unemployed=0):
            return lambda s, *x: {"population": "1000 people in 50 houses: room for %d more." % room,
                                  "labour": "- 500 employed, %d unemployed (%d%%); wages 30 Dn" % (unemployed, unemployed // 5),
                                  "finance": "- Last year: income taxes 2000, exports 0; spending imports 500, wages 100"}.get(s, "")
        state = {"plan": None, "stage": 0, "taken": set()}
        self.assertEqual(hands.district(looks(500), lambda: dict(grid), state, 70), [])       # plenty of room
        self.assertEqual(hands.district(looks(20, 100), lambda: dict(grid), state, 70), [])   # 20% unemployed
        self.assertEqual(hands.district(looks(20), lambda: dict(grid), state, 40), [])        # mood under 50
        closed = {"plan": None, "stage": 0, "taken": set(), "closed": True}                     # --no-districts
        self.assertEqual(hands.district(looks(20), lambda: dict(grid), closed, 70), [])
        self.assertIsNone(closed["plan"])
        c = hands.district(looks(20), lambda: dict(grid), state, 70)
        self.assertEqual((len(c), c[0].cls, c[0].key[2]), (1, "growth", 0))
        self.assertEqual(hands.district(looks(20), lambda: dict(grid), dict(state, closed=True), 70)[0].key[2], 0)  # a started one goes on
        self.assertEqual(c[0].orders, state["plan"]["stages"][0]["orders"])
        # 1.5 Dn a resident a year, 10 residents a lot, spread over the stages
        self.assertAlmostEqual(c[0].earns, 1.5 * 10 * len(state["plan"]["lots"]) / len(state["plan"]["stages"]))
        # an unfinished district carries on even when room is plentiful
        hands.district_done(state, ["- road: done for 24 Dn."])
        self.assertEqual(hands.district(looks(500), lambda: dict(grid), state, 70)[0].key[2], 1)
        hands.district_done(state, ["not enough money in the treasury"])
        self.assertEqual(state["stage"], 1)
        state["stage"] = 3
        self.assertEqual(hands.district(looks(500), lambda: dict(grid), state, 70)[0].cls, "growth")
        state["stage"] = 1
        for _ in range(len(state["plan"]["stages"]) - 1):
            hands.district_done(state, ["- built"])
        self.assertIsNone(state["plan"]); self.assertTrue(state["taken"])
        # the next district keeps off the first one's land
        d2 = hands.district(looks(20), lambda: dict(grid), state, 70)
        v = {"plan": None, "stage": 0, "taken": set()}                                        # prosperity the larger gap
        need = {"prosperity": 0.6, "housing": 0.2}
        hands.district(looks(20), lambda: dict(grid), v, 70, {"allow_villas": False}, need)
        self.assertEqual((v["plan"]["kind"], v.get("villa_box")), ("insula", None))
        v["plan"] = None
        hands.district(looks(20), lambda: dict(grid), v, 70, {"allow_villas": True}, need)
        self.assertEqual((v["plan"]["kind"], v["villa_box"]), ("villa", v["plan"]["box"]))
        self.assertFalse(set(state["plan"]["lots"]) & state["taken"]); self.assertTrue(d2)
    def test_burnt_and_empty_lots_are_cleared_and_housed_again(self):
        lots = [(x, 1) for x in range(10)]
        plan = {"id": "d1", "lots": lots, "services": {"prefecture": [(0, 2)], "engineers_post": [(1, 2)]}}
        grid = {p: "h" for p in lots + [(0, 2), (1, 2)]}
        state = {"done": {"d1": plan}}
        self.assertEqual(hands.rebuild(lambda: grid, state, 0), [])
        grid.update({(x, 1): "x" for x in range(4)}); grid.update({(x, 1): "," for x in range(5, 9)}); grid[(0, 2)] = "x"
        posts, lots_ = hands.rebuild(lambda: grid, state, 0)
        area = lambda c, what: sum(o["x2"] - o["x1"] + 1 for o in c.orders if o.get("what") == what)
        self.assertEqual((area(lots_, "housing"), area(lots_, "clear"), area(posts, "clear")), (hands.REBUILD_A_QUARTER, 4, 1))
        self.assertEqual((posts.cls, lots_.cls), ("safety", "growth"))
        self.assertIn("prefecture", [o.get("type") for o in posts.orders])
        state["owed"] = {"d1": ([], 0)}                       # owed statues: the lots wait, a lost post does not
        c = hands.rebuild(lambda: grid, state, 0)
        self.assertEqual([x.key for x in c], [("posts", "d1")])
        self.assertEqual(c[0].orders[-1]["type"], "prefecture")
    def test_a_lost_post_is_replaced_in_a_loss_year(self):
        plan = {"id": "d1", "lots": [(0, 1)], "services": {"prefecture": [(0, 2)], "engineers_post": [(1, 2)]}}
        grid = {(0, 1): "h", (0, 2): ".", (1, 2): "h"}
        c = hands.rebuild(lambda: grid, {"done": {"d1": plan}}, 0)
        got = arbiter.choose(c, {"treasury": 0, "unemployed": 0, "last_net": -100, "surplus": -100}, directive.DEFAULT)
        self.assertEqual([x.key for x in got["picks"]], [("posts", "d1")])
    def test_houses_that_only_lack_their_posts_are_not_given_up(self):
        drag = {"do": "drag", "what": "housing", "x1": 0, "y1": 0, "x2": 3, "y2": 3}
        post = {"do": "build", "type": "prefecture", "x": 5, "y": 5}
        state = {"plan": {"id": "d1", "lots": [(1, 2)], "road": [], "stages": [{"name": "houses", "orders": [drag, post]}]},
                 "stage": 0, "taken": set(), "since": 0, "todo": [post], "paid": True}
        self.assertEqual(hands.district(lambda *x: "", dict, state, 70, q=hands.STUCK), [])
        self.assertEqual((list(state["done"]), state["plan"], state["taken"] >= {(1, 2)}), (["d1"], None, True))
        self.assertNotIn("wait_until", state)
        state = {"plan": {"id": "d2", "lots": [(1, 2)], "road": [], "stages": [{"name": "houses", "orders": [drag, post]}]},
                 "stage": 0, "taken": set(), "since": 0, "todo": [drag, post], "paid": True}          # no houses: given up
        hands.district(lambda *x: "", dict, state, 70, q=hands.STUCK)
        self.assertNotIn("done", state)
    def test_statues_that_could_not_be_paid_stay_owed(self):
        orders = [{"do": "build", "type": "medium_statue", "x": x, "y": 1} for x in (1, 3)]
        state = {"plan": {"id": "d1", "lots": [(1, 2)], "road": [], "stages": [{"name": "statues", "orders": orders}]},
                 "stage": 0, "taken": set(), "since": 0, "earns": 50}
        look = lambda *x: ""
        self.assertEqual(hands.district(look, dict, state, 70, q=hands.STUCK)[0].orders, orders)     # dropped, then owed
        self.assertIsNone(state["plan"])
        hands.statues_done(state, "d1", ["- built medium_statue at (1,1) for 60 Dn.", "- medium_statue: not built (not enough money)."])
        self.assertEqual(state["owed"]["d1"][0], orders[1:])
        hands.statues_done(state, "d1", ["- built medium_statue at (3,1) for 60 Dn."])
        self.assertEqual(state["owed"], {})
    def test_district_dry_runs_every_stage_before_paying(self):
        pipe = {"do": "aqueduct", "from": "reservoir", "to": "reservoir", "x": 3, "y": 4}
        rect = lambda x: {"do": "drag", "what": "housing", "x1": x, "y1": 1, "x2": x + 9, "y2": 1}
        plan = {"lots": [(i, 1) for i in range(30)], "road": [(1, 0)], "stages": [
            {"name": "road and water", "orders": [pipe]}, {"name": "houses", "orders": [rect(0), rect(10), rect(20)]},
            {"name": "market and temple", "orders": [{"do": "build", "type": "market"}, {"do": "build", "type": "temple_ceres"}]}]}
        ok = ["aqueduct to the reservoir at (3,4) from the one at (9,9): joined, it has water, 800 Dn."] + \
            ["housing from (0,1) to (9,1): done for 100 Dn."] * 3 + ["built market at (1,1) for 40 Dn.", "built temple at (1,1) for 50 Dn."]
        def verdict(**change):
            said = list(ok)
            for k, v in change.items():
                said[int(k[1:])] = v
            return hands.site_verdict(lambda orders: "".join("%d. %s\n" % (n + 1, t) for n, t in enumerate(said)) +
                                      "The plan costs 1 Dn of 2 in the treasury and needs 0 workers.", plan)
        self.assertEqual(verdict(), "ok")
        self.assertEqual(verdict(s0="aqueduct to the reservoir at (3,4) from the one at (9,9): joined, it has water, 1201 Dn."), "pass")   # 30 lots: 1200
        self.assertEqual(verdict(s0="aqueduct to the reservoir at (3,4): refused: not enough money (800 Dn, 100 in the treasury)."), "wait")
        self.assertEqual(verdict(s0="aqueduct to the reservoir at (3,4): refused: the game finds no way from any of the 2 reservoirs with water."), "cut")
        self.assertEqual(verdict(s4="market at (1,1), 2x2: not built: houses stand there."), "pass")     # a later stage's market
        self.assertEqual(verdict(s4="market at (1,1): not enough money (40 Dn)."), "ok")                  # paid in a later quarter
        self.assertEqual(verdict(s5="temple at (1,1), 2x2: not built: a road runs there."), "ok")          # a temple is not essential
        none = "housing from (0,1) to (9,1): nothing was placed (the game found no way or no clear land)."
        self.assertEqual((verdict(s1=none), verdict(s1=none, s2=none)), ("ok", "pass"))                    # half the lots
        self.assertEqual(hands.site_verdict(None, plan), "ok")

    def test_district_tries_five_sites_and_leaves_land_without_a_way(self):
        grid = {(x, y): "." for x in range(80) for y in range(60)}
        for x in range(80):
            grid[(x, 59)] = "="
            grid[(x, 29)] = "="                                   # two pieces of clear land
        for c in planner._square(70, 50, 3):
            grid[c] = "R"
        asked = []
        def check(orders):
            asked.append(orders)
            return "".join("%d. %s\n" % (n + 1, "aqueduct to the reservoir at (%d,%d): refused: the game finds no way from any of the 1 "
                           "reservoirs with water." % (o["x"], o["y"]) if o["do"] == "aqueduct" else "built x.")
                           for n, o in enumerate(orders))
        state = {"plan": None, "stage": 0, "taken": set()}
        look = lambda s, *x: {"population": "1000 people in 50 houses: room for 0 more.", "labour": "- 500 employed, 0 unemployed (0%)"}.get(s, "")
        self.assertEqual(hands.district(look, lambda: dict(grid), state, 70, check=check), [])
        pipes = [next((o for o in a if o["do"] == "aqueduct"), None) for a in asked]
        self.assertLessEqual(len(asked), 5)
        lands = [frozenset(planner.clear_land(grid, (p["x"], p["y"]))) for p in pipes if p]
        self.assertTrue(lands); self.assertEqual(len(lands), len(set(lands)))        # never the same piece twice

    def stages(self):
        road = {"do": "drag", "what": "road", "x1": 1, "y1": 0, "x2": 2, "y2": 0}
        well = {"do": "build", "type": "fountain", "x": 1, "y": 1}
        lots = [{"do": "drag", "what": "housing", "x1": x, "y1": 2, "x2": x + 3, "y2": 2} for x in (0, 4, 8)]
        return {"id": "d1", "lots": [(1, 1)], "road": [(1, 0)], "stages": [
            {"name": "road and water", "orders": [road, well]}, {"name": "houses", "orders": lots},
            {"name": "market and temple", "orders": [{"do": "build", "type": "market"}, {"do": "build", "type": "temple_ceres"}]},
            {"name": "safety", "orders": [{"do": "build", "type": "prefecture"}]}]}

    ROAD_OK = "- road from (1,0) to (2,0): done for 8 Dn."
    BUILT = "- built x at (1,1) for 40 Dn."
    NO = "- x at (1,1), 1x1: not built: houses stand there."
    POOR = "- x at (1,1): not enough money (40 Dn)."
    LOTS = "- housing from (0,2) to (3,2): done for 40 Dn."
    NO_LOTS = "- housing from (0,2) to (3,2): nothing was placed (the game found no way or no clear land)."

    def test_district_advances_only_on_its_essentials(self):
        state = {"plan": self.stages(), "stage": 0, "taken": set(), "q": 3}
        hands.district_done(state, [self.ROAD_OK, self.NO])                  # no water: only that is tried again
        self.assertEqual((state["stage"], [o["type"] for o in state["todo"]]), (0, ["fountain"]))
        hands.district_done(state, [self.BUILT])
        self.assertEqual(state["stage"], 1); self.assertNotIn("todo", state)
        hands.district_done(state, [self.LOTS, self.NO_LOTS, self.NO_LOTS])   # a third of the lots
        self.assertEqual((state["stage"], len(state["todo"])), (1, 2))
        hands.district_done(state, [self.LOTS, self.NO_LOTS])                 # now two thirds
        self.assertEqual(state["stage"], 2)
        hands.district_done(state, [self.BUILT, self.NO])                     # a temple holds nothing back
        self.assertEqual(state["stage"], 3)
        hands.district_done(state, [self.BUILT])
        self.assertEqual((state["plan"], state["log"][-1]["event"]), (None, "finished"))

    def test_district_is_given_up_after_two_retries_and_waits(self):
        state = {"plan": self.stages(), "stage": 0, "taken": set(), "q": 3}
        hands.district_done(state, [self.ROAD_OK, self.NO])
        hands.district_done(state, [self.NO])
        self.assertIsNotNone(state["plan"])
        hands.district_done(state, [self.NO])
        self.assertEqual((state["plan"], state["wait_until"]), (None, 7))
        self.assertIn("road and water", state["log"][-1]["reason"])
        self.assertEqual(hands.district(None, None, state, 70, q=6), [])

    def test_district_short_of_money_does_not_count_as_a_try_but_not_for_ever(self):
        state = {"plan": self.stages(), "stage": 0, "taken": set(), "q": 3, "since": 3}
        hands.district_done(state, [self.ROAD_OK, self.POOR])
        for _ in range(3):
            hands.district_done(state, [self.POOR])
        self.assertEqual((state["stage"], state.get("tries")), (0, None))
        self.assertEqual(hands.district(None, None, state, 70, q=7), [])
        self.assertEqual((state["plan"], state["log"][-1]["event"]), (None, "abandoned"))
        self.assertIn("4 quarters", state["log"][-1]["reason"])

    def test_farms(self):
        def looks(months, staffed="26 (26 fully staffed)", idle=0):
            n, m = staffed.split(" (")
            return lambda s, *x: {"housing": "Food: %d months in store; granaries hold Fish 1; %s farms or wharves (%s;" % (months, n, m),
                                  "labour": "- 80 employed, %d unemployed (%d%%); wages 30 Dn" % (idle, idle)}.get(s,
                "- (5,6): fits now; the nearest road is 1 tiles away (build a road to it); warehouse 9 tiles, houses 8 tiles.\n- (9,9): fits now, road beside it; warehouse 9 tiles, houses 2 tiles.\n- (20,6): fits now, road beside it; warehouse 9 tiles, houses 9 tiles." if s == "sites" else "")
        st = {}
        c = hands.farms(looks(0), st, 8)
        self.assertEqual((c[0].cls, c[0].key), ("survival", ("farms", 8)))
        self.assertEqual([(o["type"], o["x"], o["y"], o["reach"]) for o in c[0].orders], [("wheat_farm", 5, 6, True), ("wheat_farm", 20, 6, True)])   # not beside houses
        self.assertEqual(hands.farms(looks(5), st, 8), [])                                   # enough food
        self.assertEqual(hands.farms(looks(0, "26 (20 fully staffed)"), st, 8), [])          # farms short of hands
        self.assertEqual(hands.farms(looks(2), st, 8), [])                                   # low but nobody idle
        self.assertEqual(hands.farms(looks(2, idle=40), st, 8)[0].cls, "growth")
        self.assertEqual(hands.farms(looks(0), {"farms_q": 6}, 8), [])                       # once a year
        plan = {"granary": None, "box": (0, 0, 6, 10)}
        self.assertEqual(hands.farms(looks(0), {}, 8, plan)[0].orders[-1], {"do": "build", "type": "granary", "x": 3, "y": 5, "reach": True})
        st = {}
        self.assertEqual(hands.farms(looks(9, idle=40), st, 4), [])                          # plenty, nothing to compare with
        self.assertEqual(hands.farms(looks(9, idle=40), st, 6), [])
        self.assertEqual(hands.farms(looks(6, idle=40), st, 8)[0].cls, "growth")             # fewer than a year ago
    def test_industry(self):
        sup = ("- Pottery: raw Clay (0 producers, 0 in warehouses); 0 workshops (0 idle for lack of raw material, 0 workers); made 0; no trade, HOUSES USE IT.\n"
               "- Furniture: raw Timber (0 producers, 0 in warehouses, the land has none); 0 workshops (0 idle for lack of raw material, 0 workers); HOUSES USE IT.\n"
               "- Weapons: raw Iron (1 producers, 4 in warehouses); 2 workshops (0 idle for lack of raw material, 20 workers); made 8; export, a route buys it.")
        def looks(idle=165, pct=27, mig=-10):
            return lambda s, *x: {"labour": "- 446 employed, %d unemployed (%d%%); wages 30 Dn" % (idle, pct), "population": "1421 people. Migration %d%%." % mig,
                                  "supply": sup}.get(s, "- (51,20): fits now, road beside it; warehouse 25 tiles, houses 28 tiles.\n- (54,23): fits now, road beside it; warehouse 19 tiles, houses 22 tiles." if s == "sites" else "")
        c = hands.industry(looks(), {}, 4)
        self.assertEqual(c[0].name, "industry Weapons: 2 workshops, 27% unemployed")        # the good a route buys comes first
        self.assertEqual([o.get("type") or o["do"] for o in c[0].orders], ["weapons_workshop", "weapons_workshop", "warehouse", "trade"])
        self.assertAlmostEqual(c[0].earns, 2 * 4.8 * 180)
        self.assertEqual(hands.industry(looks(5, 3, 100), {}, 4), [])                          # no jobs problem
        self.assertEqual(hands.industry(looks(), {"industry_q": 3}, 4), [])                    # once a year
        sup = sup.split("\n")[0] + "\n" + sup.split("\n")[1]
        c = hands.industry(looks(20, 12), {}, 4)                                              # pottery: houses use it, none yet; timber land has none
        self.assertEqual([o["type"] for o in c[0].orders], ["clay_pit", "pottery_workshop", "warehouse"])
        self.assertEqual(c[0].earns, 0)
        self.assertEqual(hands.industry(looks(), {}, 4, lots=[(52, 21)]), [])                  # no plot far from planned houses
    def test_services(self):
        fx = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "test", "fork-saves", "fixtures")
        txt = ("- 20 houses, 600 people: needs more religious coverage.\n  Houses at (10,10), (11,11), (12,12), (13,13)\n"
               "- 9 houses, 200 people: wants more entertainment\n  Houses at (50,50)\n"
               "- 5 houses, 100 people: needs a market nearby\n  Houses at (70,70)\n"
               "- 3 houses, 50 people: This house cannot evolve for no known reason.\n  Houses at (90,90)")
        c = hands.services(txt, set(), {}, 4, 10)
        self.assertEqual([x.orders[0]["key"] for x in c], ["needs more religious coverage.", "entertainment", "needs a market nearby"])
        self.assertEqual(c[0].orders[0]["opts"][0], "temple_ceres"); self.assertEqual(len(c[0].orders[0]["opts"]), 5)         # temples try every god
        self.assertEqual(c[1].orders[0]["opts"], ["amphitheater", "actor_colony", "gladiator_school", "theater"]); self.assertEqual(c[1].orders[0]["kind"], "entertainment")
        self.assertEqual(c[2].orders[0]["opts"], ["market"]); self.assertEqual(c[2].orders[0]["xys"], [(70, 70)])
        self.assertEqual(len(c[0].orders[0]["xys"]), 3)                                                                       # at most 3 anchors
        self.assertTrue(all(x.cls == "gating" and x.cost == 60 for x in c)); self.assertEqual([x.gain for x in c], [600.0, 200.0, 100.0])
        # tried anchors and banned ones are dropped; a want with nothing left is not a candidate
        c2 = hands.services(txt, {("entertainment", 50, 50, 0)}, {("needs a market nearby", 70, 70): 99}, 4, 10)
        self.assertEqual([x.orders[0]["kind"] for x in c2], ["service"])
        self.assertEqual([x.orders[0]["kind"] for x in hands.services(txt, set(), {}, 4, 10, ent=False)], ["service", "service"])  # no entertainment bundle: its group has no NEEDS match
        for city in ("Lugdunum", "Tarsus", "Valentia"):                                                                      # real screens: every candidate is well formed
            for x in hands.services(open(os.path.join(fx, city + ".housing.txt")).read(), set(), {}, 0, 0):
                self.assertTrue(x.orders[0]["xys"] and x.orders[0]["opts"])
    def test_culture(self):
        hou = "- 20 houses, 600 people: needs more religious coverage.\n  Houses at (10,10), (11,11)"
        rat = "- Culture 40/65: You have too few theaters working in your city. A library would also help.\n- Prosperity 38/50: x"
        c = hands.culture(rat, hou, set(), {}, 4, 10)
        self.assertEqual(sorted(x.orders[0]["opts"][0] for x in c), ["library", "theater"])
        self.assertTrue(all(x.cls == "growth" and x.orders[0]["kind"] == "culture" and x.orders[0]["xys"] == [(10, 10), (11, 11)] for x in c))
        self.assertEqual(hands.culture(rat.replace("40/65", "70/65"), hou, set(), {}, 4, 10), [])      # target met
        self.assertEqual(hands.culture(rat, "- nothing stuck", set(), {}, 4, 10), [])                   # no group to anchor at
        self.assertEqual(len(hands.culture(rat, hou, {("cult-theater", 10, 10, 0), ("cult-theater", 11, 11, 0)}, {}, 4, 10)), 1)   # theater anchors all tried
        self.assertEqual(hands.culture("- Culture 40/65: nothing named", hou, set(), {}, 4, 10), [])
    def test_tax(self):
        loss = "Finance advisor: treasury 1215 Dn, tax 7% (36% of people registered for tax), estimated.\nMoney: last year income 7320, spending 8215 (biggest line: wages 8215), net -895. One year's"
        gain = loss.replace("net -895", "net +895")
        c = hands.tax(loss, 80)
        self.assertEqual(c[0].orders, [{"do": "tax", "value": 8}]); self.assertEqual(c[0].cls, "gating")
        self.assertEqual(hands.tax(gain, 80), [])                                          # profit: no rise
        self.assertEqual(hands.tax(loss, 64), [])                                          # mood under tax_mood_min
        self.assertEqual(hands.tax(loss, 70, prev_mood=75), [])                            # mood falling
        self.assertEqual(hands.tax(loss.replace("tax 7%", "tax 12%"), 80)[0].orders[0]["value"], 13)
        self.assertEqual(hands.tax(gain.replace("tax 7%", "tax 9%"), 44)[0].orders[0]["value"], 8)   # one step back
        self.assertEqual(hands.tax(loss.replace("tax 7%", "tax 10%"), 79), [])             # at tax_max
        self.assertEqual(hands.tax(loss, 80, old_tax=False), [])                           # tax-gate arm: only with 90% registered
        self.assertEqual(len(hands.tax(loss.replace("36%", "95%"), 80, old_tax=False)), 1)
        self.assertEqual(hands.tax(loss, 69, tax_mood_min=60)[0].orders[0]["value"], 8)
        for city in ("Lugdunum", "Mediolanum"):                                            # real screens parse without error
            fx = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "test", "fork-saves", "fixtures", city + ".finance.txt")
            hands.tax(open(fx).read(), 80)
    def test_tax_passes_arbiter_in_loss_year(self):
        fin = "tax 7% (95% of people registered for tax). net -895. Last year: income taxes 1400, exports 0"
        c = hands.tax(fin, 80) + [arbiter.Cand("bath", "gating", 100, 0, 1.0)]
        self.assertEqual(c[0].earns, 200)
        led = dict(treasury=6000, unemployed=0, last_net=-895, surplus=-895)
        d = {**DEFAULT, "max_picks": {**DEFAULT["max_picks"], "gating": 2}}
        r = arbiter.choose(c, led, d)
        self.assertEqual([x.name for x in r["picks"]], [c[0].name])
        self.assertEqual(dict(r["rejected"])["bath"], "loss year")
    def test_forum(self):
        loss = "Finance advisor: treasury 1215 Dn, tax 7% (36% of people registered for tax), x.\nMoney: last year income 7320, spending 8215, net -895. One"
        grid = {(x, y): "0" for x in range(20, 24) for y in range(20, 23)}       # 12 uncovered house tiles
        sites = "- (25,21): fits now, road beside it\n- (40,40): fits now, road beside it\n- (22,30): needs a road\n- (21,26): fits now, road beside it"
        look = lambda *a: sites
        c = hands.forum(loss, look, lambda: grid)
        self.assertEqual(len(c), 1)
        o = c[0].orders[0]; self.assertEqual(o["do"], "first_of")
        self.assertEqual([(p["x"], p["y"]) for p in o["orders"]], [(25, 21), (21, 26), (40, 40)])    # nearest first (anchor is the crowded tile (20,20)... ties go to the first)
        self.assertEqual(hands.forum(loss.replace("36%", "95%"), look, lambda: grid), [])           # well covered
        self.assertEqual(hands.forum(loss.replace("-895", "+895"), look, lambda: grid), [])         # no loss year
        self.assertEqual(hands.forum(loss, look, lambda: {(1, 1): "0"}), [])                        # fewer than 8 uncovered
        self.assertEqual(hands.forum(loss, lambda *a: "- (3,3): needs a road", lambda: grid), [])   # no plot with a road beside it
    def test_fire_collapse(self):
        risk = ("Risks (x):\nFire risk: 7 buildings building up, 1 URGENT (fire at 100, urgent at 70). Fix: a prefecture.\n- URGENT Library at (114,69): 95\n- house at (96,120): 65\n- house at (95,119): 30\n"
                "Damage: 8 buildings building up, 0 URGENT (collapse at 200). Fix: engineers.\n- house at (57,48): 130\n- house at (57,46): 101\n- Theater at (54,46): 40")
        look = lambda *a: risk
        c = hands.fire_collapse(look, {}, 5, 3000)
        self.assertEqual([(x.orders[0]["type"], x.orders[0]["x"], x.orders[0]["y"]) for x in c], [("prefecture", 114, 69), ("engineers_post", 57, 48)])
        self.assertTrue(all(x.cls == "safety" for x in c)); self.assertEqual(c[0].key, ("safety", "prefecture", 11, 6))
        moved = hands.fire_collapse(look, {("prefecture", 11, 6): 3}, 5, 3000)
        self.assertEqual([(x.orders[0]["type"], x.orders[0]["x"]) for x in moved], [("prefecture", 96), ("engineers_post", 57)])            # block locked for 4 quarters: the next building
        self.assertEqual(len(hands.fire_collapse(look, {("prefecture", 11, 6): 1}, 5, 3000)), 2)                                           # lock expired
        self.assertEqual(hands.fire_collapse(look, {}, 5, 399), [])                                                                          # treasury under 400
        calm = "Fire risk: 1 buildings\n- house at (60,45): 50\nDamage: 1\n- house at (57,48): 100"
        self.assertEqual(hands.fire_collapse(lambda *a: calm, {}, 5, 3000), [])                                                              # under 60% and not URGENT
    def test_ruins(self):
        t = ("Ruins (what stood there; clear the rubble, then build it again):\n- temple_mars at (40,50), 2x2: 50 Dn, 5 workers\n- housing at (10,20), 2x2: 40 Dn, 0 workers\n"
             "- weapons_workshop at (30,30), 2x2: 50 Dn, 10 workers\n- engineers_post at (5,6), 1x1: 30 Dn, 5 workers\n- fountain at (7,8), 1x1: 15 Dn, 4 workers\n")
        self.assertEqual(hands.ruins("Ruins (what stood there; clear the rubble, then build it again):\n", 5000), [])     # nothing fell
        c, = hands.ruins(t, 5000)
        self.assertEqual((c.cls, c.cost, c.workers), ("survival", 185 + 3 * 14, 24))
        self.assertEqual([o["what"] for o in c.orders if o["what"] != "clear_land"], ["fountain", "engineers_post", "weapons_workshop", "housing", "temple_mars"])
        self.assertEqual(c.orders[-2:], [{"do": "drag", "what": "clear_land", "x1": 40, "y1": 50, "x2": 41, "y2": 51}, {"do": "build", "what": "temple_mars", "x": 40, "y": 50}])
        self.assertEqual([o["what"] for o in c.orders if o["do"] == "drag" and o["what"] == "housing"], ["housing"])
        few, = hands.ruins(t, hands.RUINS_FLOOR + 60)                                                                       # only what the money allows
        self.assertEqual([o["what"] for o in few.orders if o["what"] != "clear_land"], ["fountain", "engineers_post"])
        self.assertEqual(hands.ruins(t, hands.RUINS_FLOOR), []); self.assertEqual(hands.ruins(t, -200), [])                 # never into debt
        self.assertEqual(arbiter.choose([c], {"treasury": 1000, "spare": 0}, DEFAULT)["picks"], [c])                        # may spend the reserve
        kept, = hands.ruins(t, 5000, {("temple_mars", 40, 50), ("housing", 9, 9)})                                          # nobody reached it: stays down
        self.assertEqual([o["what"] for o in kept.orders if o["what"] != "clear_land"], ["fountain", "engineers_post", "weapons_workshop", "housing"])
    def test_a_ruin_that_could_not_be_put_back_is_owed(self):
        line = "- granary at (5,6), 3x3: 100 Dn, 6 workers"
        once, = hands.ruins("", 5000, owed={line: 1})
        self.assertEqual((once.key, once.orders[1]), (("ruins", line), {"do": "build", "what": "granary", "x": 5, "y": 6}))
        twice, = hands.ruins(line + "\n", 5000, owed={line: 2})                                                             # named once, though its rubble lies there still
        self.assertEqual(twice.orders[1:], [{"do": "build", "type": "granary", "x": 5, "y": 6, "reach": True}])            # then wherever it does best
        self.assertEqual(hands.ruins("", 5000, owed={line: hands.RETURNS + 1}), [])
    def test_a_house_that_lacks_only_food_makes_food_short(self):
        def look(*a):
            return {"housing": "Food: 9 months in store. 2 farms or wharves (2 fully staffed)", "labour": "50 unemployed (9%)",
                    "sites": "- (5,5): fits now, road beside it; houses 9 tiles\n"}.get(a[0], "")
        self.assertEqual(hands.farms(look, {}, 8), [])
        self.assertEqual(len(hands.farms(look, {"grow_q": 7}, 8)), 1)
        self.assertEqual(hands.farms(look, {"grow_q": 6}, 8), [])
    def test_hands_off(self):
        from ap import directive
        d, bad = directive.validate({})
        self.assertEqual(d["hands_off"], ["fire_collapse"]); self.assertEqual(bad, [])
        self.assertEqual(directive.validate({"hands_off": []})[0]["hands_off"], [])
        self.assertEqual(directive.validate({"hands_off": "x"})[1], ["hands_off must be a list of hand names"])
    def test_water(self):
        txt = ("- 5 houses, 30 people: This house cannot evolve, as it does not have access to even the most primitive of water supplies\n  Houses at (10,10), (11,11)\n"
               "- 20 houses, 600 people: This house needs a fountain to evolve.\n  Houses at (50,50)\n"
               "- 9 houses, 90 people: This house cannot evolve, as it does not have access to even the most primitive of water supplies\n  Houses at (70,70)")
        c = hands.water(txt, set(), {}, 4, 10)
        self.assertEqual([x.orders[0]["xys"] for x in c], [[(70, 70)], [(10, 10), (11, 11)]])      # largest group first
        self.assertTrue(all(x.cls == "survival" and x.orders[0]["opts"] == ["well"] and x.cost == 5 for x in c))
        keys = [x.orders[0]["key"] for x in hands.services(txt, set(), {}, 4, 10)]
        self.assertEqual(len(keys), 1)                                                              # services leave the no-water groups to water()
        self.assertEqual(len(hands.water(txt, {(c[0].orders[0]["key"], 70, 70, 0)}, {}, 4, 10)), 1)  # tried anchor dropped
        self.assertEqual(hands.water("- 5 houses, 30 people: wants a market\n  Houses at (1,1)", set(), {}, 4, 10), [])
    def test_curse(self):
        w = lambda t: [{"type": t, "name": "wrath", "year": -100, "month": 3, "p1": 0, "p2": 0}]
        c = hands.curse(w(41), 900)
        self.assertEqual(c[0].orders, [{"do": "festival", "god": "ceres", "size": "small"}]); self.assertEqual(c[0].cls, "survival")
        self.assertEqual(hands.curse(w(41), 2500)[0].orders[0]["size"], "large")
        self.assertEqual(hands.curse(w(81) + w(42), 900)[0].orders[0]["god"], "neptune")          # two messages for one god: one festival
        self.assertEqual(len(hands.curse(w(81) + w(42), 900)), 2)                                    # festival + the alert
        a = hands.curse(w(43), 900)[1]
        self.assertEqual(a.orders, []); self.assertTrue(a.name.startswith("ALERT"))                  # no repair order exists
        self.assertEqual(hands.curse(w(45), 900)[0].orders[0]["god"], "venus"); self.assertEqual(len(hands.curse(w(45), 900)), 1)   # venus: festival only
        self.assertEqual(hands.curse(w(12), 900), [])                                                # a fire is not a wrath
        sup = "FOOD IS SHORT (under 2 months): the open route to Capua sells Meat at 44 Dn a load."
        look = lambda *a: sup if a[0] == "supply" else "Food: 0 months in store; 41 farms or wharves (41 fully staffed)"
        ceres = hands.curse(w(41), 900, look)
        self.assertEqual([x.orders[0]["do"] for x in ceres], ["festival", "trade"])                  # ceres: festival and a food import
        self.assertEqual(hands.curse(w(41), 400, look)[1:] , [])                                     # treasury under 500: no import
    def test_decline(self):
        dry = "This house cannot evolve, as it does not have access to even the most primitive of water supplies"
        txt = ("- 5 houses, 30 people: %s\n  Houses at (10,10), (11,11)\n- 20 houses, 600 people: This house needs a fountain to evolve.\n  Houses at (50,50)\n"
               "- 9 houses, 90 people: %s\n  Houses at (70,70)\n"
               "- WILL DECLINE: 4 houses, 60 people: This house will devolve soon, as it has not received any supplies of food recently from a local market\n  Houses at (30,30)\n"
               "- WILL DECLINE: 2 houses, 40 people: This house will devolve soon. It has run out of pottery, and its local market has at best an erratic supply.\n  Houses at (31,31)" % (dry, dry))
        c = hands.decline(txt, 100, set(), {}, 4, 10)
        self.assertEqual([(x.orders[0]["opts"], x.orders[0]["xys"][0]) for x in c], [(["well"], (70, 70)), (["market"], (30, 30)), (["well"], (10, 10))])     # largest first; no shop for empty shelves
        self.assertTrue(all(x.cls == "survival" for x in c))
        self.assertEqual([x.orders[0]["opts"] for x in hands.decline(txt, 0, set(), {}, 4, 10)], [["well"], ["well"]])         # no hands to spare: only what needs none
        self.assertEqual(hands.decline("- 5 houses, 30 people: wants a market\n  Houses at (1,1)", 100, set(), {}, 4, 10), [])
    def test_defence(self):
        sc = "Scenario earthquake: severity 0.\nScenario scripted: 1 invasions, 9 requests.\nScenario invasion: year -141 month 4, 30-40 soldiers, type 2, from 8, repeats 0 times.\n"
        lab = "- Military: no priority, need 26, have 26\n- Food Production: priority, need 5, have 5"
        hou = "- 20 houses, 600 people: needs more religious coverage.\n  Houses at (10,10), (11,11)"
        mil = "Military advisor: 1 legions, 16 soldiers, 1 forts, 0 towers. Peace rating 81."
        c = hands.defence(sc, [], -141, 0, lab, hou, mil)               # 4 months before
        self.assertEqual([x.orders[0]["do"] for x in c], ["labour", "build"])
        self.assertEqual(c[0].orders[0], {"do": "labour", "sector": "military", "priority": 2}); self.assertTrue(all(x.cls == "survival" for x in c))
        self.assertEqual((c[1].orders[0]["type"], c[1].orders[0]["x"], c[1].orders[0]["y"]), ("tower", 10, 10))
        self.assertEqual(hands.defence(sc, [], -143, 0, lab, hou, mil), [])          # 28 months away: nothing yet
        self.assertEqual(hands.defence(sc, [], -140, 0, lab, hou, mil), [])          # already past
        msg = [{"type": 26, "name": "enemies closing", "year": -141, "month": 1, "p1": 0, "p2": 0}]
        self.assertEqual(len(hands.defence("", msg, -141, 1, lab, hou, mil)), 2)     # an enemy message alone
        self.assertEqual([x.orders[0]["do"] for x in hands.defence("", msg, -141, 1, lab.replace("no priority", "priority"), hou, mil)], ["build"])  # priority already set
        self.assertEqual(len(hands.defence("", msg, -141, 1, lab, hou, mil.replace("0 towers", "2 towers"))), 1)    # towers enough
        self.assertEqual(hands.defence("", [{"type": 12, "name": "fire", "year": 0, "month": 0, "p1": 0, "p2": 0}], -141, 1, lab, hou, mil), [])  # a fire is not an invasion
    def test_crime(self):
        t = "y 40 ..45..\ny 41 .2.7.."
        c = hands.crime(t, 10, 0)
        self.assertEqual(c[0].orders[0]["x"], 10 + 3); self.assertEqual(c[0].orders[0]["y"], 41); self.assertEqual(hands.crime("y 1 .1.2"), [])
    def test_health(self):
        t = "Health advisor: city health 50/100.\n- Advice: Some regions of the city want more bath-houses."
        self.assertEqual(hands.health(t, 0, (5, 6))[0].orders[0]["type"], "baths")
        self.assertEqual(hands.health("Health advisor: city health 90/100.\n- Advice: bath-houses", 1, (5, 6)), [])
        self.assertEqual(hands.health(t, 3, None), [])
    def test_food(self):
        sup = "- Pottery: x\nFOOD IS SHORT (under 2 months): the open route to Capua sells Meat at 44 Dn a load by land (up to 15 a year, 0 so far). Set its trade to import (a trade order)."
        staffed = "Food: 0 months in store; granaries hold Wheat 12; 41 farms or wharves (41 fully staffed); 86 of 152 houses get 2"
        short = staffed.replace("(41 fully", "(30 fully")
        look = lambda s_, h_: (lambda *a: sup if a[0] == "supply" else h_)
        c = hands.food(look(sup, staffed), 5000)
        self.assertEqual(c[0].orders, [{"do": "trade", "good": "meat", "set": "import", "amount": 15}]); self.assertEqual(c[0].cls, "survival")
        self.assertEqual(hands.food(look(sup, short), 5000), [])                          # farms short of workers: the labour hand's job
        self.assertEqual(hands.food(look(sup, staffed), 1000), [])                        # treasury under the reserve
        self.assertEqual(hands.food(lambda *a: "- Pottery: x" if a[0] == "supply" else staffed, 5000), [])   # food is not short
        lab = "- Food Production: no priority, need 122, have 90\n- Industry and Commerce: no priority, need 9, have 9"
        self.assertEqual(hands.labour(lab)[0].orders[-1]["sector"], "food")               # the farms-short answer
    def test_fixtures(self):
        fx = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "test", "fork-saves", "fixtures")
        for c in ("Lugdunum", "Tarsus"):
            hands.food(lambda *a: open(os.path.join(fx, c + ".housing.txt")).read() if a[0] == "housing" else "", 9000)
class TRoles(unittest.TestCase):
    H = "- 4 houses, 300 people: This house cannot evolve, as it has access to the temples of a single god only. They wish to worship other gods.\n  Fix: a temple. Houses at (5,5) (6,6)."
    def test_insulae_get_nothing_only_villas_ask_for(self):
        self.assertEqual(hands.services(self.H, set(), {}, 0, 0), [])
        self.assertEqual(len(hands.services(self.H, set(), {}, 0, 0, True, (0, 0, 10, 10))), 1)     # inside the villa district
        self.assertEqual(hands.services(self.H, set(), {}, 0, 0, True, (20, 20, 30, 30)), [])
    def test_villa_text(self):
        for need in ("needs supplies of wine provided to it", "needs a second type of wine", "wish to spend more time worshipping other gods"):
            self.assertTrue(hands.VILLA_ONLY.search(need), need)
        self.assertFalse(hands.VILLA_ONLY.search("cannot evolve, as it has no access to any local religious facilities"))
    def test_festival_months(self):
        text = "- Ceres: mood 50/100, coverage 100%, wrath bolts 0, 8 months since a festival"
        self.assertEqual(hands.gods(text), [])
        self.assertEqual(len(hands.gods(text, months_since_limit=6)), 1)
if __name__ == "__main__":
    unittest.main()
