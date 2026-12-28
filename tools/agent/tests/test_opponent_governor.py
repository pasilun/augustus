import json, os, sys, tempfile, threading, time, unittest
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(HERE), HERE]
import governor, opponent_governor as og, opponent_mind as om, opponent_report, opponent_steward as ost
import standin_game as game

FACTS = {"people": 5000}
YEAR = {"asks": ["homes 500", "tax 8"], "reason": "Jobs lack people.", "notes": "Build homes."}
NONE = {"move": "none", "reason": "All is well.", "notes": "Build homes."}


class Told:
    name = "told"

    def __init__(self, *answers):
        self.answers, self.asked, self.wait, self.stopped = list(answers), [], None, 0

    def ask(self, kind, system, text, moves, pictures=()):
        self.asked.append((kind, text))
        self.system = system
        if self.wait:
            self.wait.wait(5)
        a = self.answers.pop(0) if self.answers else YEAR if kind == "yearly" else NONE
        return a if "error" in a else {"text": json.dumps(a), "cost": 0.04}

    def stop(self):
        self.stopped += 1


class Test(unittest.TestCase):
    ahead = 9
    military = "Military advisor: 6 legions, 57 soldiers (42 in the city), 6 forts."

    def setUp(self):
        t = tempfile.TemporaryDirectory(); self.addCleanup(t.cleanup)
        self.folder, self.own = t.name, os.path.join(t.name, "state", "his-city.svx")
        open(os.path.join(t.name, "his-city.svx"), "w").close()
        old = governor.table
        governor.table = lambda columns, more: "\n".join([n for n, _, _ in columns] + more)      # (the facts here are few)
        self.addCleanup(setattr, governor, "table", old)

    def mind(self, model, **settings):
        m = og.Governor("told", self.folder, settings, model)
        m.use(self.own)
        return m

    def view(self, month, **more):
        at = 11 + month
        self.his = "%s %d BC" % (om.MONTHS[at % 12], 53 - at // 12)
        at += self.ahead                    # the player's calendar is another one
        game.write(self.folder, "view", {"month": month, "date": "%s %d BC" % (om.MONTHS[at % 12], 198 - at // 12), "neighbour": "It has forts.", "events": [],
                                         "moves": game.moves(0), "answer": None, "secret": "HIDDEN", **more})

    def month(self, m, n, home=(), **more):
        self.view(n, **more)
        while m.holds(self.own):
            time.sleep(0.001)
        his = ost.state(self.own)
        ost.change(self.own, news=his["news"] + list(home), januaries=his["januaries"] + ([("Jan", FACTS)] if n % 12 == 1 else []), now={
            "month": n, "date": self.his, "today": ("today", FACTS, {}), "said": [a.line + ": under way" for a in his["asks"]], "waits": ["WAITS"], "sales": ["SALES"]})
        m.played({"months": n, "treasury": 9000}, {"status": "People 5000", "military": self.military})
        while m.holds(self.own):
            time.sleep(0.001)

    def asks(self):
        return [a.line for a in ost.state(self.own)["asks"]]

    def orders(self):
        with open(os.path.join(self.folder, "orders")) as f:
            return json.load(f)

    def test_a_year(self):
        t = Told(YEAR, {"move": "4", "reason": "I know nothing.", "notes": "A spy is out."}, {"move": "ask food 6000", "reason": "Hunger."}, {"move": "drop homes 500", "reason": "Enough."})
        m = self.mind(t)
        report = {"n": 1, "kind": "spy_report", "text": "In his forts stands not one soldier.", "secret": "HIDDEN"}
        self.month(m, 0)
        self.month(m, 1, events=[report, {"n": 2, "kind": "trade_hurt", "what": "blockade", "city": "Capua", "from": "Dec 197 BC", "months": 6}])
        self.assertEqual([k for k, _ in t.asked], ["yearly"])                 # January's decision is the quarter's too
        self.assertEqual((self.asks(), ost.state(self.own)["settings"]), (["homes 500"], {"tax": 8}))
        self.assertIn("It is Jan 52 BC.", t.asked[0][1])
        self.assertIn("From Mar 52 BC", t.asked[0][1])
        for part in ("It has forts.", "stands not one soldier", "Soldiers at home in the rival's city, by your last spy's report: 0", "WAITS"):
            self.assertIn(part, t.asked[0][1])
        self.assertNotIn("Moves open against him", t.asked[0][1])
        for i in (2, 3, 4):
            self.month(m, i)
        self.assertEqual(len(t.asked), 2)
        self.assertIn("4. Send a spy to the rival's city: 300 Dn.", t.asked[1][1])
        self.assertIn("homes 500: under way", t.asked[1][1])
        self.assertEqual((self.orders()["kind"], self.orders()["move"]), ("spy", 4))
        self.month(m, 5, answer={"order": 1, "ok": True, "text": "300 Dn paid."})
        for i in (6, 7):
            self.month(m, i)
        self.assertIn("a spy. Done. 300 Dn paid.", t.asked[2][1])
        self.assertIn("A spy is out.", t.asked[2][1])
        self.assertEqual(self.asks(), ["homes 500", "food 6000"])
        for i in (8, 9, 10):
            self.month(m, i)
        self.assertEqual(self.asks(), ["food 6000"])
        self.assertNotIn("HIDDEN", "".join(x for _, x in t.asked))
        text = opponent_report.report(os.path.join(self.folder, "state"))
        for part in ("homes 500; tax 8", "Jobs lack people.", "a spy. Done. 300 Dn paid.", "I know nothing.", "one thing more: food 6000", "drops an ask: homes 500", "His notebook now: A spy is out.",
                     "4 questions"):
            self.assertIn(part, text)

    def test_the_rules_of_war_stand_in_the_system_text(self):
        t = Told(); m = self.mind(t)
        self.month(m, 0); self.month(m, 1)
        for part in (governor.PAGE, "wins: his men must hold the ground at its senate for 16 days", "load one load for every two men", "Both things count"):
            self.assertIn(part, t.system)
        self.assertNotIn("runs your city's daily business", t.system)
        self.assertNotIn("16 days", t.asked[0][1] + governor.Course.system)      # once, and only in the live game

    def test_how_the_armies_stand(self):
        t = Told(); m = self.mind(t)
        seen, over = {"n": 1, "kind": "army_seen", "men": 76}, {"n": 2, "kind": "battle_over", "where": "home", "won": True, "lost": 1, "left": 40, "rival_lost": 32}
        away = {"n": 3, "kind": "battle_over", "where": "away", "won": True, "lost": 1, "left": 40}
        self.month(m, 0); self.month(m, 1)
        self.assertIn("No army of the rival's has been seen", t.asked[-1][1])
        self.assertIn("57, 42 of them home and 15 away", t.asked[-1][1])
        self.month(m, 2, events=[seen])
        self.assertIn("about 76 men, was seen marching towards you this month.", t.asked[-1][1])
        self.month(m, 4, events=[seen])
        self.assertIn("marching towards you 2 months ago. No battle", t.asked[-1][1])
        self.month(m, 5, events=[seen, over])
        self.military = "Military advisor: 6 legions, 57 soldiers (57 in the city), 6 forts."
        self.month(m, 6, events=[seen, over, away]); self.month(m, 7, events=[over, away])
        self.assertIn("was over 2 months ago, and none of its men are in your city.", t.asked[-1][1])
        self.assertIn("57, all of them home.", t.asked[-1][1])

    def test_what_happens_is_asked_at_once(self):
        t = Told(); m = self.mind(t)
        for i in range(3):
            self.month(m, i)
        self.month(m, 3, home=["Fewer people live here."])
        self.assertEqual([k for k, _ in t.asked], ["yearly", "small"])
        self.assertIn("Fewer people live here.", t.asked[-1][1])
        self.assertEqual(ost.state(self.own)["news"], [])

    def test_going_back_while_an_answer_is_out(self):
        t = Told(); m = self.mind(t)
        m.turn_is(self.own, None, m.lock)
        self.month(m, 0)
        t.wait = threading.Event()
        with self.assertRaises(AssertionError):
            self.held(m)
        call = m.call
        m.turn_is(self.own, "t2", m.lock)
        self.assertEqual((m.call, call["seat"].over.is_set(), t.stopped), (None, True, 1))
        self.assertTrue(m.holds(self.own))                                    # until the old turn has let go of its game
        t.wait.set()
        while m.leaving and m.leaving.is_alive():
            time.sleep(0.001)
        self.assertEqual((call["gone"], call["out"], self.asks()), ("stopped", None, []))
        self.assertFalse(os.path.exists(os.path.join(self.own, "look.svx")))

    def held(self, m):
        """January, whose question stays out."""
        self.view(1)
        m.holds(self.own)
        ost.change(self.own, now={"month": 1, "date": self.his, "today": ("today", FACTS, {}), "said": [], "waits": [], "sales": []})
        m.played({"months": 1, "treasury": 9000}, {})
        self.assertFalse(m.holds(self.own))

    def test_failed_answers_keep_the_asks(self):
        for bad, closed in (({"error": "no answer in 120 seconds", "cost": 0}, False), ({"error": "usage limit reached", "cost": 0}, True), ({"asks": "x"}, False)):
            t = Told(bad, bad); m = self.mind(t)
            ost.set_asks(self.own, ["safety"])
            self.month(m, 0); self.month(m, 1)
            self.assertEqual((self.asks(), len(t.asked)), (["safety"], 1 if closed else 2))
            self.assertEqual((m.closed_until > time.time(), m.state["queue"][:1]), (closed, ["yearly"] if closed else []))
            import shutil
            shutil.rmtree(self.own); m.own = None

    def test_what_he_may_see_counts_and_comes_back(self):
        t = Told({"look": ["finance"]}, YEAR); m = self.mind(t)
        old = og.Seat.see
        og.Seat.see = lambda seat, want: (seat.left.update(look=seat.left["look"] - 1), ("The screen finance", []))[1]
        self.addCleanup(setattr, og.Seat, "see", old)
        self.month(m, 0); self.month(m, 1)
        self.assertIn("The screen finance", t.asked[1][1])
        with open(os.path.join(self.own, "mind.json")) as f:
            self.assertEqual(json.load(f)["left"]["look"], governor.LOOKS - 1)

    def test_old_is_untouched(self):
        self.assertNotIn("governor", om.SETTINGS)
        self.assertNotIn("left", om.NEW_STATE)
        self.assertEqual(om.SETTINGS["effort"], "medium")


if __name__ == "__main__":
    unittest.main()
