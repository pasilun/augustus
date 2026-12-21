#!/usr/bin/env python3
import os, sys, unittest
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from ap import hands
class T(unittest.TestCase):
    def test_labour(self):
        t = "- Food Production: no priority, need 122, have 90\n- Industry and Commerce: no priority, need 80, have 10\n- Prefectures: priority, need 36, have 20\n- Water Services: no priority, need 20, have 20"
        c = hands.labour(t)
        self.assertEqual(len(c), 1); self.assertEqual(c[0].orders[0]["sector"], "food"); self.assertEqual(c[0].cls, "survival")
    def test_gods(self):
        t = "- Ceres: mood 76/100, coverage 100%, wrath bolts 0, 36 months since a festival.\n- Mars: mood 30/100, coverage 100%, wrath bolts 0, 2 months since a festival.\n- Venus: mood 50/100, coverage 100%, wrath bolts 0, 20 months since a festival."
        c = hands.gods(t)
        self.assertEqual(sorted(x.orders[0]["god"] for x in c), ["mars", "venus"])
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
        t = "Food: 0 months in store; granaries hold Wheat 500; 41 farms or wharves (30 fully staffed); 86 of 152"
        self.assertEqual(len(hands.food(t, "")), 1)
    def test_fixtures(self):
        fx = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "test", "fork-saves", "fixtures")
        for c in ("Lugdunum", "Tarsus"):
            hands.food(open(os.path.join(fx, c + ".housing.txt")).read(), "")
if __name__ == "__main__":
    unittest.main()
