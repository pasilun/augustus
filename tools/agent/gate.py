#!/usr/bin/env python3
"""gate.py N: the 'done when' checks of PLAN.md step N. Prints one PASS/FAIL line per check and 'STEP N: PASS' only when all pass.
A step may be marked [done] only after this prints PASS. Runs in seconds (no game) unless a check says otherwise."""
import glob, json, os, re, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
def rd(p):
    return open(os.path.join(HERE, p)).read() if os.path.exists(os.path.join(HERE, p)) else ""
def run(cmd):
    r = subprocess.run(cmd, shell=True, cwd=ROOT, capture_output=True, text=True)
    return r.returncode == 0, (r.stdout + r.stderr).strip().splitlines()[-1:] or [""]
def unit_tests():
    out = []
    for t in sorted(glob.glob(os.path.join(HERE, "tests", "test_*.py"))):
        ok, last = run("python3 -I %s" % t)
        out.append(("unit tests %s" % os.path.basename(t), ok, last[0]))
    if os.path.exists(os.path.join(ROOT, "build", "fork_tests")):
        ok, last = run("cd build && ./fork_tests")
        out.append(("fork_tests", ok and " 0 failures" in last[0], last[0]))
    return out
def items_ticked(step):
    plan = rd("PLAN-v5.md")
    sec = re.search(r"^## Step %d:.*?(?=^## )" % step, plan, re.S | re.M)
    boxes = re.findall(r"^- \[( |x)\] (%d\.\d+)" % step, sec.group(0) if sec else "", re.M)
    open_ = [i for b, i in boxes if b == " "]
    return [("all items of step %d ticked" % step, bool(boxes) and not open_, "open: " + ", ".join(open_) if open_ else "%d items" % len(boxes))]
HANDS4 = ["gods", "favour", "chains", "exports", "imports", "housing", "jobs", "services", "culture", "tax", "fire_collapse", "water", "food", "curse", "defence"]
OLD = ["festival_hand(", "repair_chains(", "upkeep_trade(", "population_hands(", "forum_near_uncovered(", "safety_hand(",
       '"do": "tax"', '"do": "festival"']     # '"do": "gift"' may appear once: the executor turns the candidate gift_best into a gift
def step4():
    h, t, a = rd("ap/hands.py"), rd("tests/test_hands.py"), rd("autopilot.py") + rd("ap/loop.py")
    out = [("hand %s in hands.py with test_%s" % (n, n), ("def %s(" % n) in h and ("def test_%s" % n) in t, "") for n in HANDS4]
    left = [o for o in OLD if o in a] + (['"do": "gift" x%d' % a.count('"do": "gift"')] if a.count('"do": "gift"') != 1 else [])
    out.append(("no direct hand code in the loop", not left, "still there: " + ", ".join(left) if left else ""))
    out.append(("hands never call act", "act(" not in h, ""))
    return out
def step5():
    a, l, at = rd("autopilot.py"), rd("ap/loop.py"), rd("tests/test_arbiter.py")
    out = [("ap/loop.py exists", bool(l), ""), ("autopilot.py under 150 lines", 0 < a.count("\n") < 150, "%d lines" % a.count("\n")),
           ("30 or more decision tests", at.count("def test_") >= 30, "%d" % at.count("def test_"))]
    led = rd("ap/ledger.py")
    for k in ("workers", "coverage", "gods", "risk", "future"):
        out.append(("ledger row has %s" % k, '"%s"' % k in led, ""))
    return out
def step6():
    d, s = rd("drills.sh"), rd("drillscore.py")
    rows = ["favour", "ceres", "neptune", "mercury", "mars", "venus", "food", "water", "fire", "collapse", "health", "crime", "money", "labour", "defence"]
    out = [("drill %s in drills.sh" % r, re.search(r"^run %s\b" % r, d, re.M) is not None, "") for r in rows]
    res = sorted(glob.glob("/tmp/nm/drill-*"))
    out.append(("drills were run (results in /tmp/nm/drill-*)", len([x for x in res if os.path.isdir(x)]) >= len(rows), "%d dirs" % len(res)))
    if "--gate" in s:
        ok, last = run("python3 tools/agent/drillscore.py --gate")
        out.append(("every FAIL is in PLAN.md Known gaps", ok, last[0]))
    else:
        out.append(("drillscore.py --gate (FAILs must be listed under Known gaps)", False, "not built"))
    return out
def step7():
    plan = rd("PLAN-v5.md")
    m = re.findall(r"TOTAL criteria met (\d+) over (\d+) runs; runs that went into debt: (\d+); collapsed.*?: (\d+)", plan)
    return [("bench TOTAL recorded in PLAN.md", bool(m), ""),
            ("total >= 16, no debt, no collapse", bool(m) and int(m[-1][0]) >= 16 and m[-1][2] == "0" and m[-1][3] == "0", str(m[-1]) if m else "")]
def step8():
    h, t = rd("ap/hands.py"), rd("tests/test_hands.py")
    code = rd("ap/arbiter.py") + rd("ap/loop.py") + h + rd("ap/balance.py")
    sys.path.insert(0, HERE)
    from ap import directive
    out = [("%s exists with its test" % f, bool(rd("ap/%s.py" % f)) and bool(rd("tests/test_%s.py" % f)), "") for f in ("land", "planner", "balance")]
    out += [("hand %s with test_%s" % (n, n), ("def %s(" % n) in h and ("def test_%s" % n) in t, "") for n in ("district", "farms", "industry")]
    out.append(("housing strips and hands.jobs removed", "def housing_strip(" not in h and "def jobs(" not in h, ""))
    dead = [k for k in directive.DEFAULT if k != "note" and ('"%s"' % k) not in code]
    out.append(("every directive key is read", not dead, "unread: " + ", ".join(dead) if dead else ""))
    out.append(("land row in the ledger", '"land"' in rd("ap/ledger.py"), ""))
    plan = rd("PLAN-v5.md")
    sec = re.search(r"^## Step 8:.*?(?=^## )", plan, re.S | re.M)
    sec = sec.group(0) if sec else ""
    m = re.findall(r"TOTAL criteria met (\d+) over (\d+) runs; runs that went into debt: (\d+); collapsed.*?: (\d+)", sec)
    g = re.findall(r"GROWTH people (\d+) to (\d+) over (\d+) runs; smallest change ([+-]?\d+)%", sec)
    out.append(("bench TOTAL in step 8: >= 22 over 6, no debt, no collapse", bool(m) and int(m[-1][0]) >= 22 and m[-1][1] == "6" and m[-1][2:] == ("0", "0"), str(m[-1]) if m else ""))
    out.append(("GROWTH: people +15% summed, every save +5%", bool(g) and int(g[-1][1]) >= 1.15 * int(g[-1][0]) and int(g[-1][3]) >= 5, str(g[-1]) if g else ""))
    return out
STEPS = {4: step4, 5: step5, 6: step6, 7: step7, 8: step8}
def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 0
    if n not in STEPS:
        print("usage: gate.py N with N in", sorted(STEPS)); sys.exit(2)
    checks = unit_tests() + STEPS[n]() + items_ticked(n)
    for name, ok, note in checks:
        print("%s %s%s" % ("PASS" if ok else "FAIL", name, (" (" + note + ")") if note else ""))
    allok = all(ok for _, ok, _ in checks)
    print("STEP %d: %s" % (n, "PASS" if allok else "FAIL"))
    sys.exit(0 if allok else 1)
if __name__ == "__main__":
    main()
