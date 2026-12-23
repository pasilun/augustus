#!/usr/bin/env python3
"""The parts of predict.py that are plain arithmetic, against the numbers in RULES.md."""
import os, sys, unittest
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import predict as p


class Rules(unittest.TestCase):
    def test_newcomers(self):
        self.assertAlmostEqual(sum(p.NEWCOMER), 1)
        self.assertAlmostEqual(sum(p.NEWCOMER[20:50]), 0.75, delta=0.02)

    def test_leave_takes_the_number_asked(self):
        ages = [10.0] * 100
        p.leave(ages, 100)
        self.assertAlmostEqual(sum(ages), 900)
        self.assertEqual(ages[80], 10)          # nobody over 63 is drawn

    def test_birthday(self):
        ages = [0.0] * 100
        ages[20] = 100.0
        p.birthday(ages, 100, 0)                # a full city: older, no births
        self.assertEqual((ages[21], ages[0]), (100, 0))
        p.birthday(ages, 100, 1000)
        self.assertEqual(ages[0], 16)

    def test_tribute(self):
        self.assertEqual([p.tribute(4000, 100, 5), p.tribute(4000, 4000, 5), p.tribute(4000, -1, 5), p.tribute(4000, 100, 0)], [400, 1000, 200, 0])


if __name__ == "__main__":
    unittest.main()
