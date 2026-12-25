import json, os, sys, tempfile, unittest
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import opponent


def row(who, cause, before, after, start, to):
    return {"who": who, "month": 1, "cause": cause, "before": before, "after": after, "from": start, "to": to}


GOOD = [row("game", "he comes", 1000, 1000, 0, 1), row("game", "copy 1 kept", 1000, 1000, 1, 1), row("program", "2 played", 1000, 1500, 1, 2),
        row("game", "spy", 1500, 1200, 2, 3), row("game", "copy 1 back", 1200, 1000, 3, 1)]


class Test(unittest.TestCase):
    def add_up(self, rows):
        with tempfile.TemporaryDirectory() as t:
            path = os.path.join(t, "ledger")
            with open(path, "w") as f:
                f.writelines(json.dumps(r) + "\n" for r in rows)
            return opponent.add_up(path)

    def test_adds_up(self):
        s = self.add_up(GOOD)
        self.assertEqual((s["wrong"], s["start"], s["end"], s["causes"]["spy"]), ([], 1000, 1000, {"times": 1, "dn": -300}))

    def test_lost_payment_is_seen(self):
        lost = GOOD[:3] + [row("game", "spy", 1500, 1200, 2, 3), row("program", "1 played", 1500, 1600, 2, 4)]
        self.assertEqual(len(self.add_up(lost)["wrong"]), 2)       # the line, and the sum

    def test_same_money_in_another_file_is_seen(self):
        self.assertEqual(len(self.add_up(GOOD[:3] + [row("program", "1 played", 1500, 1500, 9, 4)])["wrong"]), 1)

    def test_another_copy_is_seen(self):
        self.assertEqual(len(self.add_up(GOOD[:4] + [row("game", "copy 1 back", 1200, 1100, 3, 7)])["wrong"]), 1)


if __name__ == "__main__":
    unittest.main()
