import json, os, sys, unittest, re
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from ap import balance, ledger, directive, arbiter
FX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "test", "fork-saves", "fixtures")
def row(city):
    def r(s):
        with open(os.path.join(FX, "%s.%s.txt" % (city, s))) as f:
            return f.read()
    return ledger.row(0, r("ratings"), r("finance"), r("housing"), [], [], r("labour"), r("religion"), r("risk"), r("scenario"), pop_t=r("population"))
def top(city, n=1):
    return balance.ranked(balance.needs(row(city)))[:n]
class TNeeds(unittest.TestCase):
    """Expected order written by hand from each city's screens."""
    def test_syracusae_jobs(self):              # 27% unemployed, people leaving, room for 517
        self.assertEqual(top("Syracusae"), ["jobs"])
    def test_tarsus_housing(self):              # 4,352 of 6,000, no one idle
        self.assertEqual(top("Tarsus"), ["housing"])
    def test_valentia_housing(self):            # 5,451 of 10,000, room for 48
        self.assertEqual(top("Valentia"), ["housing"])
    def test_lugdunum_housing_and_prosperity(self):   # prosperity 38/50, room for 242
        self.assertEqual(set(top("Lugdunum", 2)), {"housing", "prosperity"})
    def test_mediolanum_target_met(self):       # 7,001 of 7,000, ratings met, no food stored
        self.assertIn(top("Mediolanum")[0], ("food", "housing"))
    def test_mediolanum0912_jobs(self):         # 12% unemployed, a loss year
        self.assertEqual(top("Mediolanum0912"), ["jobs"])
    def test_coverage_floor_and_weights(self):
        rw = row("Tarsus")
        d = json.loads(json.dumps(directive.DEFAULT))
        d["coverage_floor"] = {}; d["criterion_weights"] = {"Population": 0}
        self.assertEqual(balance.needs(rw, d)["services"], 0)
        self.assertLess(balance.needs(rw, d)["housing"], balance.needs(rw)["housing"])
    def test_the_needed_zone_goes_first(self):
        C = arbiter.Cand
        cs = [C("cheap jobs", "growth", 60, 0, 5.0, supplies="jobs"), C("district", "growth", 900, 0, 10.0, supplies="housing")]
        led = {"treasury": 9000, "unemployed": 0, "last_net": 0, "needs": {"housing": 0.9, "jobs": 0.1}}
        self.assertEqual([c.name for c in arbiter.choose(cs, led, directive.DEFAULT)["picks"]], ["district"])
    def test_every_candidate_says_what_it_supplies(self):
        src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ap", "hands.py")).read()
        self.assertEqual(len(re.findall(r"\bCand\(", src)), len(re.findall(r'supplies="\w+"', src)))
if __name__ == "__main__":
    unittest.main()
