#!/usr/bin/env python3
"""ap/loop.py helpers and the entry point. python3 tools/agent/tests/test_loop.py"""
import json, os, re, sys, tempfile, unittest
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
    loop.c3, loop.subprocess.run, loop.time.sleep = game(city, d), (lambda *a, **k: None), (lambda s: None)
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
if __name__ == "__main__":
    unittest.main()
