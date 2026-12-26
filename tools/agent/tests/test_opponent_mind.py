import json, os, sys, tempfile, time, unittest, unittest.mock
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(HERE), HERE]
import opponent_mind as om, opponent_report
import standin_game as game

SCREENS = {"status": "Date: Dec 53 BC (month 1 of your governorship). Treasury 21123 Dn.\nPeople 5451",
           "labour": "x\n- 2118 employed, 228 unemployed (9%)", "military": "6 legions", "menu": 'ORDERS: a\n- {"do":"build"}\n'
           '- {"do":"tax","value":0-25}, {"do":"salary","rank":0-10}, {"do":"donate","amount":..} (from your savings), {"do":"gift","size":"x"} (to Caesar).'}


class Told:
    """A model that gives the answers it was told to, and keeps the questions."""
    name = "told"

    def __init__(self, *answers):
        self.answers, self.asked = list(answers), []

    def ask(self, kind, system, text, moves):
        self.asked.append((kind, text))
        a = self.answers.pop(0) if self.answers else {"move": 0, "reason": "r", "notes": "n"} if kind == "small" else {"reason": "r", "notes": "n"}
        return a if "error" in a else {"text": a if isinstance(a, str) else json.dumps(a), "cost": 0.04}

    def stop(self):
        pass


class Test(unittest.TestCase):
    def setUp(self):
        self.t = tempfile.TemporaryDirectory(); self.addCleanup(self.t.cleanup)
        self.own = os.path.join(self.t.name, "state", "his-city.svx")

    def mind(self, model, **settings):
        m = om.Mind("told", self.t.name, settings, model)
        m.use(self.own)
        return m

    def view(self, month, **more):
        at = 11 + month
        v = {"month": month, "date": "%s %d BC" % (om.MONTHS[at % 12], 53 - at // 12), "neighbour": "It has forts.",
             "events": [], "moves": game.moves(0), "answer": None, **more}
        game.write(self.t.name, "view", v)

    def run_month(self, mind, month, treasury=20000, **more):
        self.view(month, **more)
        while mind.holds(self.own):
            time.sleep(0.001)
        mind.how(0)
        mind.played({"months": month, "treasury": treasury}, SCREENS)
        while mind.holds(self.own):
            time.sleep(0.001)

    def orders(self):
        with open(os.path.join(self.t.name, "orders")) as f:
            return json.load(f)

    def test_number_of_questions(self):
        t = Told(); m = self.mind(t)
        for i in range(25):                 # Dec to Dec two years later
            self.run_month(m, i)
        self.assertEqual([k for k, _ in t.asked], ["yearly", "small", "small", "small", "small"] * 2)

    def test_only_what_he_may_see(self):
        t = Told(); m = self.mind(t)
        hidden = "SECRET77"
        self.run_month(m, 0)
        ev = [{"n": 1, "kind": "army_seen", "men": 60, "true_men": hidden}, {"n": 2, "kind": "player_treasury", "text": hidden},
              {"n": 3, "kind": "battle_over", "where": hidden, "won": False, "lost": 5, "left": hidden and 3, "text": hidden}]
        mv = [dict(x, secret=hidden) for x in game.moves(0)] + [{"n": 9, "kind": "burn", "text": hidden}]
        mv[0]["legions"][0]["secret"] = hidden
        self.run_month(m, 1, events=ev, moves=mv, player={"treasury": hidden}, treasury_of_rival=hidden,
                       answer={"order": 1, "ok": True, "text": "x", "secret": hidden})
        self.assertEqual(len(t.asked), 2)
        for _, text in t.asked:
            self.assertNotIn(hidden, text)
            self.assertIn("about 60 men", text)
            self.assertNotIn("donate", text); self.assertNotIn("Dec 53", text)
        self.run_month(m, 2, events=ev + [{"n": 4, "kind": "spy_report", "text": "Its soldiers are away."}])
        self.assertIn("Its soldiers are away.", t.asked[-1][1])

    def test_raid(self):
        raid = {"n": 1, "kind": "raid", "months": 3, "legions": [{"id": 7, "kind": "archers", "men": 16}]}
        t = Told({"reason": "r", "notes": "n"}, '{"move": 1, "legions": [7], "reason": "r", "notes": "n"}'); m = self.mind(t)
        self.run_month(m, 1, moves=[raid], events=[{"n": 1, "kind": "raided", "goods": [{"good": "Wine", "loads": 5}, {"good": "Oil", "loads": 1}]}])
        self.run_month(m, 2, moves=[raid])
        self.assertEqual({k: self.orders()[k] for k in ("kind", "legions")}, {"kind": "raid", "legions": [7]})
        self.assertIn("carried off: 5 loads of wine, 1 load of oil.", om.event_text({"kind": "raided", "goods": [{"good": "Wine", "loads": 5}, {"good": "Oil", "loads": 1}]}))
        self.assertIn("carry: nothing.", om.event_text({"kind": "raid_took", "goods": []}))
        self.assertIn("Raid the rival's warehouses", om.move_text(om.known_move(raid)))

    def test_events(self):
        t = Told(); m = self.mind(t)
        self.run_month(m, 0)
        e = lambda n, k: {"n": n, "kind": k, "men": 5}
        self.run_month(m, 2, events=[e(1, "trade_begun")])
        n = len(t.asked)                    # January's questions, late; the next ones are for events only
        self.run_month(m, 3, events=[e(1, "trade_begun"), e(2, "army_seen"), e(3, "spy_caught")])
        self.run_month(m, 3, events=[e(2, "army_seen"), e(3, "spy_caught"), e(4, "battle_over")])     # the same month again
        self.assertEqual(len(t.asked), n + 1)
        self.run_month(m, 4, events=[e(4, "battle_over")])
        self.assertEqual(len(t.asked), n + 2)       # April: the quarter's question has the event in it
        self.assertIn("The battle", t.asked[-1][1])
        self.run_month(m, 5, treasury=20000); self.run_month(m, 6, treasury=9000)
        self.assertIn("from 20000 to 9000", t.asked[-1][1])

    def test_broken_then_good_then_order_and_answer(self):
        t = Told({"reason": "r", "notes": "n"}, '{"move": 1, "legions": [7], "reason": "r", "notes": "n"}',
                 '{"move": 2, "reason": "r", "notes": "%s"}' % ("w " * 300))
        m = self.mind(t)
        self.run_month(m, 0); self.run_month(m, 1)
        self.assertIn("could not be used", t.asked[2][1])
        self.assertEqual(self.orders(), {"order": 1, "turn": None, "save": "his-city.svx", "month": 1, "move": 2, "kind": "squeeze", "city": "Capua", "good": "weapons",
                                         "route": 3, "resource": 13, "price": 700})
        self.assertEqual(len(m.state["notes"].split()), 150)
        self.run_month(m, 2, answer={"order": 1, "ok": True, "text": "Paid."})
        self.assertEqual(m.state["past"][-1]["result"], "Done. Paid."); self.assertIsNone(m.state["waiting"])

    def test_twice_broken_and_not_reachable(self):
        t = Told({"error": "off", "cost": 0}, {"error": "off", "cost": 0}, "no", '{"move": 77, "reason": "", "notes": ""}')
        m = self.mind(t)
        self.run_month(m, 0); self.run_month(m, 1); self.run_month(m, 2)
        self.assertEqual(len(t.asked), 4)
        self.assertFalse(os.path.exists(os.path.join(self.t.name, "orders")))
        with open(os.path.join(self.own, "mind.log")) as f:
            self.assertEqual(len(f.readlines()), 2)

    def test_account_is_out(self):
        for text in ("You've hit your 5-hour limit \u00b7 resets 10:50am", "Not logged in \u00b7 Please run /login", "usage limit reached (fake)"):
            self.own = os.path.join(self.t.name, "state", "%d.svx" % len(text))
            t = Told({"error": text, "cost": 0}); m = self.mind(t)
            self.run_month(m, 0)
            for i in range(1, 6):           # one call, no second try, the months go on
                self.run_month(m, i)
            self.assertEqual([k for k, _ in t.asked], ["yearly"]); self.assertEqual(m.state["played"], 5)
            with open(os.path.join(self.own, "mind.log")) as f:
                self.assertIn("goes on alone", f.read())
            m.closed_until = 0              # the wait is over: what was due is asked, each once
            self.run_month(m, 6)
            self.assertEqual([k for k, _ in t.asked], ["yearly", "yearly", "small"])
        t = Told({"error": "usage limit", "cost": 0}); self.own += "2"; m = self.mind(t, limit_minutes=0)       # duel.py
        self.run_month(m, 0); self.run_month(m, 1)
        self.assertEqual(len(t.asked), 3)

    def test_models_and_sign_in(self):
        bin = os.path.join(self.t.name, "bin"); os.makedirs(bin)
        with open(os.path.join(bin, "claude"), "w") as f:
            f.write("""#!%s
import json, os, sys
m = sys.argv[sys.argv.index("--model") + 1]
keys = [k for k in ("ANTHROPIC_API_KEY", "ANTHROPIC_AUTH_TOKEN") if k in os.environ]
print(json.dumps({"total_cost_usd": 0, "result": json.dumps(keys), "modelUsage": {"helper": {"outputTokens": 1}, m + "-real": {"outputTokens": 9}}}))
""" % sys.executable)
        os.chmod(f.name, 0o755)
        with unittest.mock.patch.dict(os.environ, {"PATH": bin, "ANTHROPIC_API_KEY": "x", "ANTHROPIC_AUTH_TOKEN": "x"}):
            ask = lambda kind, **s: om.Claude({**om.SETTINGS, **s}).ask(kind, "", "", [])
            self.assertEqual((ask("small")["text"], ask("small")["answered_by"]), ("[]", "claude-haiku-5-5-real"))
            self.assertEqual(ask("yearly", yearly_model="b")["answered_by"], "b-real")
            self.assertEqual(ask("small", yearly_model="b", model="a")["answered_by"], "a-real")

    def test_report(self):
        t = Told({"reason": "Hunger.", "notes": "n", "aim": "Food.", "orders": [{"do": "tax", "value": 9}, {"do": "build"}]},
                 '{"move": 4, "reason": "I know nothing of him.", "notes": "n"}')
        m = self.mind(t)
        self.run_month(m, 0); self.run_month(m, 1)
        os.makedirs(os.path.join(self.own, "run"))
        with open(os.path.join(self.own, "run", "actions.jsonl"), "w") as f:
            f.write(json.dumps({"orders": [{"do": "tax", "value": 9}, {"do": "build"}], "reply": "- tax set to 9%.\n- no plot for Wheat within 9 tiles of (1,1).\n"
                                "  why: mostly water\n- wheat_farm: 0 of 1 placed near (1,1)."}) + "\n")
        self.run_month(m, 2, answer={"order": 1, "ok": True, "text": "300 Dn paid."})
        text = opponent_report.report(os.path.join(self.t.name, "state"))
        for part in ("Food.", "Hunger.", "1 of 2 orders", "I know nothing of him.", "300 Dn paid.", "2 questions"):
            self.assertIn(part, text)

    def test_limits(self):
        t = Told(); m = self.mind(t)
        def spend(x, ago=0):
            with open(os.path.join(self.t.name, "state", "costs.jsonl"), "w") as f:
                f.write(json.dumps({"time": time.time() - ago, "kind": "small", "cost": x}) + "\n")
        self.run_month(m, 0)
        spend(4.2); self.run_month(m, 1)
        self.assertEqual([k for k, _ in t.asked], ["yearly"])
        spend(4.6); self.run_month(m, 13)
        self.assertEqual(len(t.asked), 1)
        spend(4.6, 3700); self.run_month(m, 16)
        self.assertEqual(len(t.asked), 2)

    def test_plan(self):
        t = Told({"reason": "r", "notes": "n", "settings": {"reserve_dn": 5000}, "orders": [{"do": "tax", "value": 9}]})
        m = self.mind(t)
        self.run_month(m, 0); self.run_month(m, 1)
        path, most = m.how(1)
        with open(path) as f:
            self.assertEqual(json.load(f), {"reserve_dn": 5000, "standing_orders": [{"do": "tax", "value": 9}]})
        self.assertEqual(most, 1)
        killed = self.mind(Told())          # killed after that month was played: the orders are not given twice
        self.assertEqual(killed.how(2)[1], 3)
        m.played({"months": 2, "treasury": 1}, SCREENS)
        path, most = m.how(2)
        with open(path) as f:
            self.assertEqual(json.load(f), {"reserve_dn": 5000})
        self.assertEqual(most, 3)
        for bad in ('{"do": "donate", "amount": 5}', '{"do": "drill"}', '5'):
            self.assertRaises(ValueError, om.check_yearly, '{"reason": "", "notes": "", "orders": [%s]}' % bad)
        self.assertRaises(ValueError, om.check_yearly, '{"reason": "", "notes": "", "settings": {"tax_max": 25}}')

    def test_stop_and_restart(self):
        t = Told({"reason": "r", "notes": "n"}, {"move": 4, "reason": "r", "notes": "remember"})
        m = self.mind(t)
        self.run_month(m, 0); self.run_month(m, 1)
        t2 = Told(); m = self.mind(t2)
        self.assertEqual(m.state["notes"], "remember")
        self.run_month(m, 2, answer={"order": 1, "ok": True, "text": ""})
        self.assertEqual(t2.asked, [])
        self.run_month(m, 4)
        self.assertEqual(len(t2.asked), 1); self.assertIn("a spy. Done.", t2.asked[0][1])


if __name__ == "__main__":
    unittest.main()
