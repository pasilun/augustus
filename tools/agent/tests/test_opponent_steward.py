import json, os, pickle, sys, tempfile, unittest
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import governor, opponent, opponent_steward as ost

LINES = ["homes 900", "food 7000", "guards 2", "build library at 40,50", "tax 9"]


class Test(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.folder, self.own = t.name, os.path.join(t.name, "a.svx")
        self.run_ = os.path.join(self.own, "run")
        os.makedirs(self.run_)

    def lines(self):
        return sorted(a.line for a in ost.state(self.own)["asks"])

    def write(self, name, text):
        with open(os.path.join(self.run_, name), "w") as f:
            f.write(text)

    def read(self, name):
        with open(os.path.join(self.run_, name)) as f:
            return f.read()

    def test_asks_are_remembered(self):
        ost.set_asks(self.own, LINES, {"wages": 33})
        self.assertEqual(self.lines(), sorted(LINES[:4]))
        self.assertEqual(ost.state(self.own)["settings"], {"tax": 9, "wages": 33})
        ost.set_asks(self.own, ["homes 1200", "safety"], add=True)
        self.assertEqual(self.lines(), sorted(["homes 1200", "safety"] + LINES[1:4]))
        ost.drop_ask(self.own, "safety")
        self.assertEqual(self.lines(), sorted(["homes 1200"] + LINES[1:4]))
        ost.set_asks(self.own, ["safety"])
        self.assertEqual((self.lines(), ost.state(self.own)["settings"]["tax"]), (["safety"], 9))

    def test_a_bad_line_changes_nothing(self):
        ost.set_asks(self.own, ["safety"])
        self.assertRaises(ValueError, ost.set_asks, self.own, ["homes 100", "a big wall"])
        self.assertEqual(self.lines(), ["safety"])

    def test_going_back(self):
        """The asks, the settings and the files that are written anew are those kept with the player's save, whichever is longer."""
        self.write("history.jsonl", "one\n")
        self.write("steward.json", '{"lots": [1, 2, 3]}')
        ost.set_asks(self.own, ["homes 900"], {"tax": 7})
        memory = opponent.load_memory(self.own, None)
        memory.update(months=6, turn="t1", files={"history.jsonl": 4, "steward.json": 19}, whole={"steward.json": self.read("steward.json")})
        kept = os.path.join(self.folder, "kept", "a.svx")
        os.makedirs(kept)
        with open(os.path.join(kept, "3.memory"), "wb") as f:
            pickle.dump(memory, f)
        with open(os.path.join(self.own, "turn"), "w") as f:
            f.write("t1")
        self.write("history.jsonl", "one\ntwo\n")
        self.write("steward.json", '{"lots": [1, 2, 3, 4, 5, 6], "towns": 1}')
        self.write("failed.json", "[]")
        ost.set_asks(self.own, ["safety"], {"tax": 12})
        opponent.go_back(self.folder, self.own, {"back": 3, "save": "a.svx", "turn": "t2"})
        self.assertEqual((self.lines(), ost.state(self.own)["settings"]), (["homes 900"], {"tax": 7}))
        opponent.files_as_remembered(self.run_, opponent.load_memory(self.own, None))
        self.assertEqual((self.read("history.jsonl"), json.loads(self.read("steward.json"))), ("one\n", {"lots": [1, 2, 3]}))
        self.assertFalse(os.path.exists(os.path.join(self.run_, "failed.json")))

    def test_a_fault_of_the_steward_does_not_stop_the_month(self):
        calls = []

        class Game:
            def call(self, env, *a):
                calls.append(a)
                return "ok"
        live = ost.Live(self.run_, {"months": 4})
        live.go = lambda: {}["nothing"]
        self.assertEqual(live.advance(Game()), "ok")
        self.assertEqual((live.month, calls), (5, [("advance", "1", "quiet")]))
        self.assertIn("KeyError", self.read("steward-faults.jsonl"))

    def test_a_fake_city_has_all_that_a_steward_uses(self):
        self.assertTrue(issubclass(ost.LiveCity, governor.City))


if __name__ == "__main__":
    unittest.main()
