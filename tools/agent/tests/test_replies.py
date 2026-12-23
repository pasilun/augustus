#!/usr/bin/env python3
"""ap/replies.py on the game's own wordings (src/fork/controls.c, plays.c, holding_vanilla.c) and the map scan's columns."""
import os, sys, unittest
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from ap import replies, loop
OK, NO, MONEY, NONE = replies.OK, replies.REFUSED, replies.MONEY, replies.NONE

TRY_FIRST = ('- refused, nothing was done: tried a month ahead on a copy, these orders leave 8031 people, doing nothing leaves 9057 (1026 fewer). '
             'Something they clear is needed. To do it anyway: "force":true beside "orders".\n')      # src/fork/agent.c, refused_by_try
CASES = [
    (NO, TRY_FIRST),
    (OK, "- built market at (37,83) for 40 Dn.\n"),
    (OK, "- road from (39,84) to the city's roads at (42,84): joined (24 Dn).\n- built market at (39,85) for 40 Dn.\n"),
    (NO, "- market at (39,85), 2x2: not built: a road runs there; it fits at (37,83), (37,84).\n"),
    (NO, "- road from (39,84) to the city's roads at (42,84): joined (24 Dn).\n- market at (39,85), 2x2: not built: houses stand there.\n"),
    (NO, "- prefecture at (1,2): not built: no road beside the plot within 8 tiles of the city's roads, so no one could work there.\n"),
    (NO, "- market at (1,2): the game refused it.\n"),
    (MONEY, "- market at (1,2): not enough money (40 Dn).\n"),
    (NO, "- road: the tiles are off the map.\n"),
    (NO, "- road from (16,86) to (21,86): nothing was placed (the game found no way or no clear land).\n"),
    (OK, "- road from (16,93) to (21,93): done for 24 Dn.\n"),
    (OK, "- road from (16,93) to (21,93): already there, 0 Dn.\n"),
    (OK, "- fountain: 10 of 10 placed near (23,98).\n"),
    (NO, "- fountain: 0 of 1 placed near (23,98).\n"),
    (OK, "- wheat_farm: 1 of 2 placed near (23,98).\n"),
    (NO, "- no plot for Fountain within 6 tiles of (23,98).\n- fountain: 0 of 1 placed near (23,98).\n"),
    (MONEY, "- wheat_farm: nothing built: this kind of build keeps a reserve of 500 Dn in the treasury (only 100 now); the plain "
            "{\"do\":\"build\"} has no reserve.\n- wheat_farm: 0 of 1 placed near (1,1).\n"),
    (OK, "- aqueduct to the reservoir at (94,37) from the one at (80,55): joined, it has water, 312 Dn.\n"),
    (OK, "- aqueduct to the reservoir at (80,55): it has water already, 0 Dn.\n"),
    (NO, "- aqueduct to the reservoir at (94,37) from the one at (80,55): laid, but it did not join, 312 Dn.\n"),
    (NO, "- aqueduct to the reservoir at (18,100): refused: the game finds no way from any of the 6 reservoirs with water.\n"),
    (MONEY, "- aqueduct to the reservoir at (94,37): refused: not enough money (312 Dn, 171 in the treasury).\n"),
    (OK, "- aqueduct from the reservoir at (80,55) to (82,58): joined, laid end to end, 8 Dn; the target tile has water.\n"),
    (NO, "- aqueduct from the reservoir at (1,2) to (3,4): laid from the reservoir but stops short of the target, 8 Dn; the "
         "target tile has no aqueduct.\n"),
    (NO, "- aqueduct from the reservoir at (1,2) to (3,4): laid, but does not touch the reservoir, 8 Dn; the target tile has no aqueduct.\n"),
    (NO, "- aqueduct from the reservoir at (1,2) to (3,4): refused: the game laid nothing (water, rock, buildings or houses in "
         "the way, or not enough money).\n"),
    (NO, "- clear_for Theater at (1,2): no road joins it to the city; nothing cleared, plot skipped from now on.\n- export wine "
         "refused: no open trade route buys it.\n"),
    (OK, "- clear: removed 2, refused 0 (limit 3).\n"),
    (NO, "- market: no building called 'x' is allowed here.\n"),
    (OK, "1. built market at (37,83) for 40 Dn.\n"),
    (NONE, ""),
    (NONE, "ERROR: no answer in 10 minutes (is the game running?)\n"),
]


class T(unittest.TestCase):
    def test_verdicts(self):
        for want, text in CASES:
            self.assertEqual(replies.verdict(text), want, text)

    def test_the_scan_places_clamped_columns_where_they_are(self):
        real = loop.c3
        def c3(env, *a):                     # a map 100 wide: columns asked for past it come back as column 99
            x0 = min(int(a[2]), 99); x1 = min(int(a[4]), 99)
            return ("Map, x %d-%d, y 0-0 (rows start with y).\n     %s\n     %s\ny  0 %s\n" %
                    (x0, x1, "0" * (x1 - x0 + 1), "0" * (x1 - x0 + 1), "." * (x1 - x0 + 1)))
        loop.c3 = c3
        try:
            grid = loop.scan_map({}, 0, 162, 40)
        finally:
            loop.c3 = real
        self.assertEqual(max(x for x, y in grid), 99)


class TAccessRoad(unittest.TestCase):
    def test_a_road_laid_for_a_building_that_failed_is_not_success(self):
        road = "- road from (1,2) to (4,2): done for 16 Dn.\n"
        self.assertEqual(replies.verdict(road + "- market at (4,3), 2x2: not built: rock in the way.\n"), replies.REFUSED)
        self.assertEqual(replies.verdict(road + "- market: 0 of 1 placed near (4,3).\n"), replies.REFUSED)
        self.assertEqual(replies.verdict(road + "- market: 1 of 1 placed near (4,3).\n"), replies.OK)
        self.assertEqual(replies.verdict(road), replies.OK)

class TWayIn(unittest.TestCase):
    def test_a_plan_that_cuts_houses_off_is_refused(self):
        line = "- not built (way in): 12 houses would lose their way to the road into the city.\n"
        self.assertEqual(replies.verdict(line), replies.REFUSED)
        report = "1. " + line[2:] + "The plan costs 0 Dn of 100 in the treasury and needs 0 workers; 0 are idle now.\n"
        self.assertEqual([replies.verdict(s) for s in replies.steps(report)], [replies.REFUSED])


if __name__ == "__main__":
    unittest.main()
