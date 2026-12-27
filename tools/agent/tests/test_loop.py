#!/usr/bin/env python3
"""ap/loop.py helpers and the entry point. python3 tools/agent/tests/test_loop.py"""
import io, json, os, re, sys, tempfile, unittest
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import autopilot
from ap import loop, directive
class T(unittest.TestCase):
    def test_no_hands_flag(self):
        with self.assertRaises(SystemExit):
            autopilot.build_parser().parse_args(["--save", "x", "--dir", "y", "--no-hands"])
    def test_entry_point_is_thin(self):
        self.assertLess(open(os.path.join(loop.HERE, "autopilot.py")).read().count("\n"), 150)
    def test_load_directive_default_and_bad_file(self):
        d, bad = loop.load_directive(None)
        self.assertEqual(d["class_order"], directive.DEFAULT["class_order"])
        d2, _ = loop.load_directive("/nonexistent/file.json")      # a missing file never stops the run
        self.assertEqual(d2["reserve_dn"], directive.DEFAULT["reserve_dn"])
    def test_load_directive_file_changes_order(self):
        with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as f:
            json.dump({"class_order": ["survival", "safety", "growth", "gating"]}, f)
        d, _ = loop.load_directive(f.name); os.unlink(f.name)
        self.assertEqual(d["class_order"][2], "growth")
    def test_hist_last(self):
        with tempfile.TemporaryDirectory() as t:
            self.assertEqual(loop.hist_last(t), {})
            open(os.path.join(t, "history.jsonl"), "w").write('{"treasury": 1}\n{"treasury": 7}\n')
            self.assertEqual(loop.hist_last(t)["treasury"], 7)
FX = os.path.join(loop.HERE, "..", "..", "test", "fork-saves", "fixtures")
def fake_game(city, d):
    """A stand-in for the game: `look` answers with the city's saved screens, every order answers ok, advance does nothing."""
    def c3(env, *a):
        if a[0] == "look":
            p = os.path.join(FX, "%s.%s.txt" % (city, a[1]))
            if len(a) == 2 and os.path.exists(p):
                with open(p) as f:
                    return f.read()
        return ""
    return c3
def play(city, d, directive_file, years=1, reserve=3000, game=fake_game):
    open(os.path.join(d, "history.jsonl"), "w").write(json.dumps({"year": 1, "month": 1, "treasury": 21123, "mood": 60}) + "\n")
    args = autopilot.build_parser().parse_args(["--save", "x", "--dir", d, "--years", str(years), "--reserve", str(reserve), "--directive", directive_file])
    args.festivals = False      # no festivals: only the build wants compete for the money
    saved = (loop.c3, loop.subprocess.run, loop.time.sleep)
    loop.subprocess.run, loop.time.sleep = (lambda *a, **k: None), (lambda s: None)
    loop.c3 = game(city, d)        # last: a game may put its own start in place
    try:
        loop.run(args)
    finally:
        loop.c3, loop.subprocess.run, loop.time.sleep = saved
    with open(os.path.join(d, "decisions.jsonl")) as f:
        return [json.loads(l) for l in f]
class TLoop(unittest.TestCase):
    def test_class_order_in_the_directive_file_changes_the_loops_picks(self):
        got = {}
        for order in (["survival", "safety", "gating", "growth"], ["survival", "safety", "growth", "gating"]):
            with tempfile.TemporaryDirectory() as d:
                f = os.path.join(d, "dir.json"); open(f, "w").write(json.dumps({"class_order": order}))
                dec = play("Valentia", d, f, reserve=21050)       # money left over the reserve: 73 Dn, room for one 60 Dn build
                got[order[2]] = next(x for x in dec if x["q"] == 0 and x.get("round") == 0)["picks"]
        self.assertEqual(len(got["gating"]), 1); self.assertEqual(len(got["growth"]), 1)
        self.assertTrue(got["gating"][0].startswith(("service", "entertainment")))
        self.assertTrue(got["growth"][0].startswith("culture"))
    def test_a_city_that_meets_every_target_is_still_managed(self):
        def met(city, d):
            real = fake_game(city, d)
            def c3(env, *a):
                text = real(env, *a)
                if a[:2] == ("look", "ratings"):       # every rating and the population at their targets
                    text = re.sub(r"(Culture|Prosperity|Peace|Favour|Population) \d+/(\d+)", r"\1 \2/\2", text)
                return text
            return c3
        with tempfile.TemporaryDirectory() as d:
            f = os.path.join(d, "dir.json"); json.dump({}, open(f, "w"))
            dec = play("Valentia", d, f, game=met)
        picks = [n for x in dec if x["q"] == 0 for n in x["picks"]]
        self.assertTrue(any(n.startswith(("service", "entertainment")) for n in picks), picks)

    def test_a_refusal_by_the_months_tryout_is_not_done_and_does_not_stop_the_run(self):
        from test_replies import TRY_FIRST
        acts = []
        def refusing(city, d):
            real = fake_game(city, d)
            def c3(env, *a):
                if a[:2] == ("look", "ruins"):         # the same ruin every month: its rubble was never cleared
                    return "Ruins:\n- market at (37,83), 2x2: 40 Dn, 5 workers\n"
                if a[0] == "act":
                    o = json.loads(a[1])["orders"][0]
                    acts.append(o)
                    if o.get("what") == "clear_land":
                        return TRY_FIRST
                    if o.get("what") == "market":
                        return "- market at (37,83), 2x2: not built: rubble lies there.\n"
                return real(env, *a)
            return c3
        with tempfile.TemporaryDirectory() as d:
            f = os.path.join(d, "dir.json"); json.dump({}, open(f, "w"))
            play("Valentia", d, f, game=refusing)      # to the end of the year
            rows = [json.loads(l) for l in open(os.path.join(d, "fixes.jsonl"))]
        got = [r["outcome"] for r in rows if str(r["key"]).startswith("put back")]
        self.assertTrue(got)
        self.assertTrue(all(g.startswith("- refused, nothing was done") for g in got), got)
        self.assertFalse(any(o.get("force") for o in acts))
        clears = sum(o.get("what") == "clear_land" for o in acts)
        self.assertLessEqual(clears, 12)               # never twice in a month (it does ask again the next month)
        if os.environ.get("SHOW"):
            print("clear_land asked %d times in 12 months" % clears)

    def test_the_directive_is_reloaded_every_year(self):
        with tempfile.TemporaryDirectory() as d:
            f = os.path.join(d, "dir.json"); json.dump({}, open(f, "w"))
            calls = []
            real = loop.load_directive
            loop.load_directive = lambda p: calls.append(p) or real(p)
            try:
                play("Valentia", d, f, years=2)
            finally:
                loop.load_directive = real
            self.assertEqual(len(calls), 2)       # at the start, and once at month 12
class TDuty(unittest.TestCase):
    """The governor asks the game before it builds, and looks after what it built. The game's side is canned text."""
    def game(self, answer):
        self.asked, self.acts, saved = [], [], (loop.c3, loop.scan_map, loop.search.find)
        def c3(env, *a):
            if a[0] == "act":
                o = json.loads(a[1])["orders"][0]
                self.acts.append(o)
                return "1. built market (1 of 1 placed)\n" if o["do"] == "check" else "- built market\n" if o["do"] == "build" else "- clear_land: 1 of 1 placed\n"
            self.asked.append(a)
            return answer(*a)
        loop.c3 = c3
        loop.scan_map = lambda env, *a: {(x, y): "." if x < 50 else "M" for x in range(60) for y in range(60)}
        loop.search.find = lambda city, what, near, reserve: ([{"do": "build", "type": what, "x": near[0], "y": near[1], "reach": True}], near)
        self.addCleanup(lambda: (setattr(loop, "c3", saved[0]), setattr(loop, "scan_map", saved[1]), setattr(loop.search, "find", saved[2])))
    def want(self, code, zones, tried):
        self.game(lambda *a: "WHY market (5,6): %s - a reason\n" % code)
        out, pending = io.StringIO(), []
        o = {"key": "k", "kind": "service", "opts": ["market", "well"], "people": 9, "xys": [(5, 6)]}
        got = loop.run_want({}, out, pending, 8, 24, tried, {}, o, 0, zones)
        return got, [json.loads(l) for l in out.getvalue().splitlines()]
    def test_grow_stock_and_workers_stop_a_build(self):
        for code in ("WORKERS", "STOCK", "GROW"):
            zones, tried = {}, set()
            got, rows = self.want(code, zones, tried)
            self.assertEqual((got, self.acts, tried), ((0, 0), [], set()), code)          # may be asked again next quarter
            self.assertEqual([(r["outcome"], r["reason"]) for r in rows], [("not built", "WHY market (5,6): %s - a reason" % code)])
            self.assertEqual(zones, {"grow_q": 8} if code == "GROW" else {})
        self.assertEqual(self.want("OK", {}, set())[0], (1, 0)); self.assertTrue(self.acts[-1]["reach"])     # the house's word counts
        tried = set()
        self.assertEqual(self.want("BUILD", {}, tried)[0], (1, 0))
        self.assertEqual((self.asked, len(tried)), ([("look", "why", "market", "5", "6")], 1))
        self.assertEqual(self.want("STOCK", None, set())[0], (1, 0)); self.assertEqual(self.asked, [])        # without --duty: not asked
    def test_idle_twice_is_cleared_unless_the_start_had_it(self):
        text = ["Idle: 1 buildings, 5 workers.\n- market at (1,1): no houses in reach\n"]
        self.game(lambda *a: text[0] if a[1] == "idle" else "")
        out, state = io.StringIO(), {}
        loop.idle_round({}, out, 0, state)
        text[0] += ("- market at (2,2): no houses in reach\n- doctor at (3,3): no road to the city\n- market at (4,4): no stock\n"
                    "- market at (55,5): no houses in reach\n")          # (55,5): a building stood there at the start
        loop.idle_round({}, out, 2, state); self.assertEqual(self.acts, [])
        loop.idle_round({}, out, 4, state)
        self.assertEqual([(o["what"], o["x1"], o["y1"]) for o in self.acts], [("clear_land", 2, 2), ("clear_land", 3, 3)])
        rows = [json.loads(l) for l in out.getvalue().splitlines()]
        self.assertEqual([r["outcome"] for r in rows if r["q"] == 4], ["idle", "cleared", "cleared", "idle", "idle"])
        text[0] = "Idle: 12 buildings, 60 workers.\n" + "".join("- market at (%d,9): no houses in reach\n" % x for x in range(12))
        loop.idle_round({}, out, 6, state); self.acts.clear(); loop.idle_round({}, out, 8, state)
        self.assertEqual(len(self.acts), 10)
    def test_useless_is_remembered_while_its_ruin_lies_there(self):
        idle, ruin = ["- market at (2,2): no houses in reach\n"], ["- market at (2,2), 2x2: 40 Dn, 5 workers\n"]
        self.game(lambda *a: idle[0] if a[1] == "idle" else ruin[0])
        state = {}
        loop.idle_round({}, io.StringIO(), 0, state); idle[0] = "Idle: 0 buildings, 0 workers.\n"
        loop.idle_round({}, io.StringIO(), 2, state); self.assertEqual(state["useless"], {("market", 2, 2)})
        ruin[0] = ""; loop.idle_round({}, io.StringIO(), 4, state); self.assertEqual(state["useless"], set())
    def test_duty_is_off_unless_asked_for(self):
        real_parser = autopilot.build_parser
        for flags, asked, told in ([], set(), None), (["--duty"], {"why", "idle"}, "1"):
            looks, started = [], []
            def game(city, d):
                g = fake_game(city, d)
                loop.subprocess.run = lambda *a, **k: started.append((k.get("env") or os.environ).get("FORK_DUTY"))
                return lambda env, *a: looks.append(a[1] if a[0] == "look" else "") or g(env, *a)
            class Parser:
                def parse_args(self, argv): return real_parser().parse_args(argv + flags)
            autopilot.build_parser = Parser
            run = loop.subprocess.run
            try:
                with tempfile.TemporaryDirectory() as d:
                    f = os.path.join(d, "dir.json"); json.dump({}, open(f, "w")); play("Valentia", d, f, game=game)
            finally:
                autopilot.build_parser, loop.subprocess.run = real_parser, run
            self.assertEqual(({"why", "idle"} & set(looks), started), (asked, [told]))
if __name__ == "__main__":
    unittest.main()
