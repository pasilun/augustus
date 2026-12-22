#!/usr/bin/env python3
"""bench.py quick|full|unit [--runs N] [--baseline] [--cities A,B] [--years N] [--jobs N] [--flags "..."]: the one test command; it waits and prints a few lines.
  unit   the Python tests (seconds); not run again while nothing changed since they passed (--force runs them)
  quick  Tarsus and Valentia, 3 years: after every change
  full   the four bench saves (Mediolanum is left out for now), 10 years: once, when a batch of changes is in (logged in bench-log.txt)
--cities plays those saves instead (any of SAVES, Lugdunum too): own baseline, no GROWTH/TOTAL line, nothing in bench-log.txt.
A full run prints the scoreboard: per city and in total people, city quality (people x level / 1000; both averaged over the last
12 months, "a>b" from the first month), books (net of the last three years the ledger saw), unemployment, lowest treasury.
--runs 3 plays each save three times, governing from 0, 1 and 2 months in (--first 3: from 3, 4 and 5), all games in one
queue, longest city first; the scoreboard shows the averages. "busy" is the games' seconds / (jobs x the round's seconds).
A full round of the same commit, build, flags, starts and cities as a stored one is not played again (never with changes).
An item judged BETTER becomes the baseline, from the run that judged it.
--item 10.1 also adds a line to scores.jsonl with the verdict against the baseline (PLAN.md guards 3 and 4).
--baseline stores the result; later runs print the difference to it. A baseline holds only for one machine and one build of
the C code. Every run gets a new directory, and only games started here are ever stopped. Details: benchsum.py DIR."""
import argparse, concurrent.futures, glob, hashlib, json, os, re, shutil, signal, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.environ.get("C3_OUT", "/tmp/nm")
SAVES = {"Tarsus": "Tarsus 18-12-26 20-36.svx", "Valentia": "Valentia 20-12-26 13-34.svx", "Lugdunum": "Lugdunum 16-12-26 21-28.svx",
         "Mediolanum": "Mediolanum 11-12-26 11-23.svx", "Syracusae": "Syracusae 03-12-26 21-40.svx",
         "Mediolanum0912": "Mediolanum 09-12-26 18-22.svx"}
BENCH = {"quick": ["Tarsus", "Valentia"], "full": ["Tarsus", "Valentia", "Syracusae", "Mediolanum0912"]}
# Mediolanum (11-12) is left out of full for now (Patrik, 22 December): its games were the longest of a round.
ORDER = ["Lugdunum", "Mediolanum", "Valentia", "Mediolanum0912", "Tarsus", "Syracusae"]   # longest game first (SPEED.md)
STALL = 120            # seconds without a new game month: the run hangs
# Noise, on averages over three runs (Patrik, 22 December; measured in FORK.md "10.1" and "10.1 S6")
NOISE = 6              # total city quality
BOOKS_NOISE = 5383     # total books, Dn
CITY_DOWN = 0.05       # a city down by more than this share of its quality counts as worse
DEBT = -300            # a lowest treasury under this is debt, as in apscore.py
SCORES = os.path.join(HERE, "scores.jsonl")


def sh(cmd):
    return subprocess.run(cmd, shell=True, cwd=ROOT, capture_output=True, text=True).stdout.strip()


def tested_key(top=ROOT):
    """A hash of all the unit tests depend on: every .py file under tools/agent, the fixtures, the Python version."""
    files = glob.glob(os.path.join(top, "tools", "agent", "**", "*.py"), recursive=True) + \
        glob.glob(os.path.join(top, "test", "fork-saves", "fixtures", "**"), recursive=True)
    h = hashlib.sha256(sys.version.encode())
    for f in sorted(filter(os.path.isfile, files)):
        with open(f, "rb") as g:
            data = g.read()
        h.update(("\0%s\0%d\0" % (os.path.relpath(f, top), len(data))).encode() + data)
    return h.hexdigest()


def unit(force=False):
    passed, key = os.path.join(OUT, "unit-pass"), tested_key()       # only a pass is remembered
    if not force and os.path.exists(passed) and open(passed).read() == key:
        print("unit: all OK (unchanged since the last pass)")
        return True
    bad = []
    tests = sorted(glob.glob(os.path.join(HERE, "tests", "test_*.py")))
    with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 2) as pool:     # the files side by side
        done = pool.map(lambda t: subprocess.run([sys.executable, t], capture_output=True, text=True), tests)
    for t, r in zip(tests, done):
        if r.returncode:
            bad.append((os.path.basename(t), [l for l in r.stderr.splitlines() if l.startswith(("FAIL", "ERROR", "AssertionError"))][:6]))
    print("unit: all OK" if not bad else "unit FAILED: " + "; ".join("%s %s" % b for b in bad))
    if not bad:
        os.makedirs(OUT, exist_ok=True)
        with open(passed, "w") as f:
            f.write(key)
    return not bad


def stop(d, p):
    """End a run started here: its autopilot, then its game (which ignores a plain kill)."""
    try:
        os.killpg(p.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    try:
        pid = int(open(os.path.join(d, "game.pid")).read())
        if os.path.realpath("/proc/%d/cwd" % pid) == os.path.realpath(d):
            os.kill(pid, signal.SIGKILL)
    except (OSError, ValueError):
        pass


def queue(cities, starts):
    """The round's games, longest city first: (name of the run's directory, city, months before the autopilot starts)."""
    return [(c if not s else "%s+%d" % (c, s), c, s) for c in sorted(cities, key=ORDER.index) for s in starts]


def play(games, years, jobs, flags, top, data):
    """Play them, jobs at a time; returns the games that failed and each game's seconds."""
    todo, live, failed, secs = list(games), {}, [], {}
    for c in {g[1] for g in games}:
        if not os.path.exists(os.path.join(data, SAVES[c])):
            shutil.copy(os.path.join(ROOT, "test", "fork-saves", SAVES[c]), data)
    try:
        while todo or live:
            while todo and len(live) < jobs:
                n, c, start = todo.pop(0)
                d = os.path.join(top, n)
                os.makedirs(d)
                p = subprocess.Popen([sys.executable, os.path.join(HERE, "autopilot.py"), "--save", SAVES[c], "--dir", d, "--years", str(years),
                                      "--delay", str(start), *flags],
                                     stdout=open(d + ".out", "w"), stderr=subprocess.STDOUT, start_new_session=True, cwd=ROOT)
                live[n] = (p, d, time.time())
            time.sleep(0.3)
            for n, (p, d, t0) in list(live.items()):
                h = os.path.join(d, "history.jsonl")
                last = max(t0, os.path.getmtime(h) if os.path.exists(h) else 0)
                if p.poll() is None and time.time() - last < STALL:
                    continue
                if not os.path.exists(os.path.join(d, "DONE")):
                    failed.append(n)
                    tail = [l for l in open(d + ".out").read().splitlines() if l.strip()][-1:]
                    print("%s %s: %s" % (n, "HUNG" if p.poll() is None else "CRASHED", tail))
                stop(d, p)
                secs[n] = time.time() - t0
                del live[n]
    finally:
        for p, d, _ in live.values():
            stop(d, p)
    return failed, secs


def commit_name():
    """The short commit, "+changes" when tracked files differ from it (the bench's own logs don't count)."""
    changed = sh("git status --porcelain -uno -- . ':!tools/agent/bench-log.txt' ':!tools/agent/scores.jsonl'")
    return sh("git rev-parse --short HEAD") + ("+changes" if changed else "")


def round_file(commit, built, flags, years, games):
    """Where a round is stored; None with uncommitted changes, which no name can stand for."""
    if commit.endswith("+changes"):
        return None
    key = json.dumps([commit, built, flags, years, games, os.environ.get("FORK_DRY_RUN", "")])
    return os.path.join(OUT, "rounds", hashlib.sha1(key.encode()).hexdigest()[:16] + ".json")


def pick(kind, names):
    """The saves to play, whether they are a subset of the kind's own, and the baseline's file name."""
    if not names:
        return BENCH[kind], False, kind
    asked = [n.strip() for n in names.split(",")]
    unknown = [n for n in asked if n not in SAVES]
    if unknown:
        sys.exit("unknown city %s; the names are %s" % (", ".join(unknown), ", ".join(SAVES)))
    cities = [c for c in SAVES if c in asked]
    subset = set(cities) != set(BENCH[kind])
    return cities, subset, "%s-%s" % (kind, "+".join(cities)) if subset else kind


def score(history, ledger):
    """One city's scoreboard line from its run."""
    mean = lambda f: sum(f(r) for r in history[-12:]) / len(history[-12:])
    quality = lambda r: r["people"] * r["level"] / 1000
    books = [r["net"] for r in ledger if r["m"] and r["m"] % 12 == 0 and r["net"] is not None]
    return {"people0": history[0]["people"], "people": round(mean(lambda r: r["people"])), "quality0": round(quality(history[0]), 2),
            "quality": round(mean(quality), 2), "books": sum(books[-3:]), "unemp0": history[0]["unemployment"],
            "unemp": round(mean(lambda r: r["unemployment"]), 1), "low": min(r["treasury"] for r in history)}


def average(runs):
    """A city's line over its runs: the mean of each number; lows keeps every run's lowest treasury (guard 3 counts them)."""
    mean = lambda k: sum(r[k] for r in runs) / len(runs)
    out = {k: round(mean(k), 2) for k in runs[0]}
    out.update({k: round(mean(k)) for k in ("people0", "people", "books")})
    out["low"] = min(r["low"] for r in runs)
    out["lows"] = [r["low"] for r in runs]
    return out


def total(scores):
    rows = list(scores.values())
    add = lambda k: sum(r[k] for r in rows)
    weighted = lambda k, by: round(sum(r[k] * r[by] for r in rows) / max(1, add(by)), 1)
    return {"people0": add("people0"), "people": add("people"), "quality0": round(add("quality0"), 2), "quality": round(add("quality"), 2),
            "books": add("books"), "unemp0": weighted("unemp0", "people0"), "unemp": weighted("unemp", "people"), "low": min(r["low"] for r in rows)}


def board(scores):
    line = "%-15s %6s>%-6s %6s>%-6s %7s %5s>%-5s %7s"
    out = [line % ("city", "people", "", "quality", "", "books", "unemp", "", "lowest")]
    for c, r in list(scores.items()) + [("total", total(scores))]:
        out.append(line % (c, r["people0"], r["people"], "%.1f" % r["quality0"], "%.1f" % r["quality"], "%+d" % r["books"],
                           "%g%%" % r["unemp0"], "%g%%" % r["unemp"], r["low"]))
    return "\n".join(out)


def verdict(before, after, noise=NOISE, books_noise=BOOKS_NOISE):
    """Guard 3, on the averages of the runs. WORSE: total books down by more than their noise, a city down by more than 5%,
    or a city newly in debt in two or more runs. Else BETTER (total quality up by more than the noise) or SAME (within it)."""
    a, b = total(after), total(before)
    gain = a["quality"] - b["quality"]
    down = any(after[c]["quality"] < (1 - CITY_DOWN) * before[c]["quality"] for c in after)
    def in_debt(r):
        lows = r.get("lows", [r["low"]])
        return sum(l < DEBT for l in lows) >= min(2, len(lows))
    debt = any(in_debt(after[c]) and not in_debt(before[c]) for c in after)
    if b["books"] - a["books"] > books_noise or down or debt:
        return "WORSE"
    if gain > noise:
        return "BETTER"
    return "SAME" if gain >= -noise else "WORSE"


def two_in_a_row(lines):
    """Guard 4: the last two items of the latest step that got a verdict are both not BETTER. An item run again counts once."""
    last = {}
    for e in lines:
        if e["verdict"]:
            last.pop(e["item"], None)
            last[e["item"]] = e["verdict"]
    if not last:
        return False
    step = list(last)[-1].split(".")[0]
    got = [v for i, v in last.items() if i.split(".")[0] == step]
    return len(got) >= 2 and "BETTER" not in got[-2:]


def numbers(d):
    rows = lambda n: [json.loads(l) for l in open(os.path.join(d, n))] if os.path.exists(os.path.join(d, n)) else []
    h, ev = rows("history.jsonl"), rows("districts.jsonl")
    n = lambda k, paid=None: sum(e["event"] == k and (paid is None or bool(e.get("paid")) == paid) for e in ev)
    return {"score": score(h, rows("ledger.jsonl")), "start": h[0]["people"], "people": h[-1]["people"], "treasury": h[-1]["treasury"], "low": min(x["treasury"] for x in h),
            "level": h[-1]["level"], "built": n("finished"), "lost": n("abandoned", True)}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("kind", choices=["unit", "quick", "full"])
    ap.add_argument("--baseline", action="store_true")
    ap.add_argument("--force", action="store_true", help="run the unit tests even if nothing changed since they passed")
    ap.add_argument("--item", default="", help="plan item, e.g. 10.2: log the verdict in scores.jsonl (all five saves)")
    ap.add_argument("--cities", default="", help="comma-separated names to play instead of the kind's saves")
    ap.add_argument("--years", type=int)
    ap.add_argument("--jobs", type=int, default=(os.cpu_count() or 2) + 2)   # 10 on 8 threads was fastest (SPEED.md S2)
    ap.add_argument("--runs", type=int, default=1, help="games per save, each starting a month later")
    ap.add_argument("--first", type=int, default=0, help="months in that the first run starts")
    ap.add_argument("--flags", default="", help="more autopilot.py flags")
    a = ap.parse_args()
    cities, subset, name = pick(a.kind, a.cities) if a.kind != "unit" else ([], False, "")
    if a.item and (a.kind != "full" or subset or a.years):
        sys.exit("--item needs bench.py full on all its saves and 10 years")
    if a.item and a.runs != 3:
        sys.exit("--item needs --runs 3 (PLAN.md guard 3)")
    tested = concurrent.futures.ThreadPoolExecutor(1).submit(unit, a.force)    # while the games play, so it costs no extra time
    if a.kind != "full" and not tested.result():
        sys.exit(1)
    if a.kind == "unit":
        return
    started = time.time()
    env = dict(l.split("=", 1) for l in sh(". tools/agent/env.sh; env | grep '^C3_'").splitlines())
    data = env["C3_DATA"]
    if not glob.glob(os.path.join(data, "[cC]3.sg2")) or not os.path.exists(os.path.join(ROOT, "build", "augustus")):
        sys.exit("No game files in %s or no build: run tools/agent/setup.sh" % data)
    years = a.years or (3 if a.kind == "quick" else 10)
    top = os.path.join(OUT, "%s-%s" % (a.kind, time.strftime("%m%d-%H%M%S")))
    games = queue(cities, range(a.first, a.first + a.runs))
    commit = commit_name()
    stored = a.kind == "full" and round_file(commit, os.path.getmtime(os.path.join(ROOT, "build", "augustus")), a.flags, years, games)
    old = json.load(open(stored)) if stored and os.path.exists(stored) else None
    if old:
        print("%s %d years, %s: played before (%s), not played again" % (a.kind, years, commit, old["top"]))
        res = old["res"]
    else:
        res = None
    t = time.time()
    failed, secs = ([], {}) if old else play(games, years, a.jobs, a.flags.split(), top, data)
    for f in glob.glob(os.path.join(data, "fork_dry_run_*.svx")):          # a stopped game leaves its dry-run copy
        pid = int(re.search(r"(\d+)\.svx$", f)[1])
        if not os.path.exists("/proc/%d" % pid):
            os.remove(f)
    if not old:
        took = time.time() - t
        print("%s %d years, %s, %.0f s, %s" % (a.kind, years, commit, took, top))
        print("seconds: " + ", ".join("%s %.0f" % (g[0], secs[g[0]]) for g in games if g[0] in secs))
        print("%d games, %d at once, %.0f s a game on average, busy %.0f%%" % (len(games), a.jobs, sum(secs.values()) / max(1, len(secs)),
                                                                          100 * sum(secs.values()) / (a.jobs * took)))
        if failed:
            sys.exit("NO RESULT: %s did not finish" % ", ".join(failed))
        runs = {c: [numbers(os.path.join(top, n)) for n, city, _ in games if city == c] for c in cities}
        res = {c: dict(r[0], score=average([x["score"] for x in r])) for c, r in runs.items()}  # the table below: the first run
    bp = os.path.join(OUT, "baseline-%s-%d.json" % (name, years))
    base = json.load(open(bp)) if os.path.exists(bp) else None
    if base and set(base["res"]) != set(cities):          # an old six-save baseline is no measure for five
        base = None
    print("%-15s %6s %6s %5s %7s %7s %5s  districts" % ("city", "start", "people", "%", "money", "lowest", "level") + ("   against baseline " + base["commit"] if base else ""))
    for c, r in res.items():
        line = "%-15s %6d %6d %+4.0f%% %7d %7d %5.2f  %d done, %d lost" % (c, r["start"], r["people"], 100 * r["people"] / r["start"] - 100,
                                                                         r["treasury"], r["low"], r["level"], r["built"], r["lost"])
        b = base and base["res"].get(c)
        print(line + ("   people %+d, money %+d, level %+.2f" % (r["people"] - b["people"], r["treasury"] - b["treasury"], r["level"] - b["level"]) if b else ""))
    said = None
    if a.kind == "full":
        now = {c: r["score"] for c, r in res.items()}
        print(board(now))
        was = base and {c: r.get("score") for c, r in base["res"].items()}
        if was and all(was.values()) and base.get("runs", a.runs) == a.runs:
            said = verdict(was, now)
            print("against %s: total quality %+.1f (noise %.1f): %s" % (base["commit"], total(now)["quality"] - total(was)["quality"], NOISE, said))
        if a.item:
            with open(SCORES, "a") as f:
                f.write(json.dumps({"item": a.item, "commit": commit, "total": total(now), "verdict": None if a.baseline else said}) + "\n")
            if two_in_a_row([json.loads(l) for l in open(SCORES)]):
                print("STOP: two items in a row without BETTER")
    if not tested.result():
        sys.exit("NO RESULT: the unit tests failed")
    print("%.0f s in all, unit tests included" % (time.time() - started))
    marks = old["marks"] if old else ""
    if a.kind == "full" and not subset and not old:
        s = subprocess.run([sys.executable, os.path.join(HERE, "apscore.py")] + [os.path.join(top, n) for n, _, start in games if start == a.first],
                           capture_output=True, text=True).stdout
        marks = "\n".join(l for l in s.splitlines() if l.startswith(("GROWTH", "TOTAL", "NO TOTAL")))
    if marks:
        print(marks)
    if stored and not old:
        os.makedirs(os.path.dirname(stored), exist_ok=True)
        json.dump({"top": top, "res": res, "marks": marks}, open(stored, "w"))
    if a.kind == "full" and not subset and not old:
        with open(os.path.join(HERE, "bench-log.txt"), "a") as f:
            f.write("%s full %s \"%s\" %d%s\n" % (time.strftime("%F"), commit, a.flags, years, " runs %d from %d" % (a.runs, a.first) if (a.runs, a.first) != (1, 0) else ""))
    if a.baseline or (a.item and said == "BETTER"):
        json.dump({"commit": commit, "res": res, "runs": a.runs}, open(bp, "w"))
        print("stored as the baseline")


if __name__ == "__main__":
    main()
