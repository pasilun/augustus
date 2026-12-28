#!/usr/bin/env python3
"""Pins the autopilot's default flags. Changing a default means editing PINNED here with a reason in REASONS, in the
same commit, and only when PLAN.md allows it (step 7 bench or later). python3 tools/agent/tests/test_defaults.py"""
import os, sys, unittest
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import autopilot
PINNED = {"culture": True, "diag": False, "directive": None, "drill": None, "ent": True, "festivals": True, "finance": True,
          "imports": False, "delay": 0, "no_build": False, "duty": False, "no_districts": False, "no_forum": True, "off": "decline,unhappy", "old_tax": True,
          "per_quarter": 1, "population": True, "policy": None, "reserve": None, "upkeep": True, "years": 20}
REASONS = {"gifts": "removed 28 Dec: no salary, savings or gifts in any game (Patrik)",
           "reserve": "23 Dec, 11.6a: None means the policy's own reserve, 3000 as before (ap/policy.py)",
           "hands_off (directive)": "21 Dec, 7.2: fire_collapse on scored TOTAL 15 over 5 runs (s10) vs 18 (s9); stays off",
           "hands": "removed 21 Dec (item 5.1): the hands are the autopilot; bench 17 vs 16 (s7 vs s8) was the last measure of hands off",
           "safety": "removed 21 Dec (item 4.11): the fire/collapse hand is a candidate; the default directive lists it under hands_off because the bench was 14 with one collapse (s1)"}
class T(unittest.TestCase):
    def test_defaults_pinned(self):
        got = vars(autopilot.build_parser().parse_args(["--save", "x", "--dir", "y"]))
        got.pop("save"); got.pop("dir")
        self.assertEqual(got, PINNED, "a default changed: edit PINNED and REASONS in the same commit, only if PLAN.md allows")
if __name__ == "__main__":
    unittest.main()
