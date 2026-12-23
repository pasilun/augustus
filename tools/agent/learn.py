#!/usr/bin/env python3
"""learn.py screen|table --out DIR [--games DIR] [--cities Syracusae,Tarsus] [--starts 40-45] [--jobs 10] [--minutes N]
  screen  plays every policy of the screening (one setting low or high, the rest default; ap/policy.py) on each city and start
  play    the same for the policies in --policies FILE: a JSON object, name -> settings that differ from the default
  table   only prints the table
Every finished game is a line in DIR/results.jsonl; games already there are not played again, so a stopped round goes on where it was.
A game's directory (--games) is removed once its line is written. The table: each policy against the default on the same city and start,
mean difference and its standard error; ** at 2 standard errors or more, which chance alone gives about once in ten with six starts."""
import argparse, json, os, shutil, subprocess, sys, time
import bench
from ap import policy
LOST = 0.5        # people at the end under this share of the start: a lost run, as in apscore.py
SCREEN = {"reserve": (1000, 10000), "payback_years": (0.5, 4), "services_a_quarter": (1, 8), "growth_a_quarter": (1, 8), "growth_first": (1,),
          "people_waiting": (60, 250), "labour_slack": (-0.04, 0.1), "wages_over_rome": (-2, 4), "homes_a_quarter": (5, 20), "tax_max": (7, 14),
          "tax_cut_above": (5000, 15000), "festivals_a_year": (0, 4), "export_floor_months": (0, 8), "jobs_above_unemployment": (4, 25), "food_months": (1, 8)}


def screening():
    return {"default": {}, **{"%s=%s" % (k, v): {k: v} for k, vs in SCREEN.items() for v in vs}}


def rows(out):
    f = os.path.join(out, "results.jsonl")
    return [json.loads(l) for l in open(f)] if os.path.exists(f) else []


def result(d):
    n = bench.numbers(d)
    s = n["score"]
    return {"quality0": s["quality0"], "quality": s["quality"], "people0": s["people0"], "people": s["people"], "books": s["books"], "low": s["low"],
            "treasury": n["treasury"], "level": n["level"], "unemp": s["unemp"], "lost": n["people"] < LOST * n["start"]}


def play(policies, cities, starts, out, games, jobs, end):
    """Every start of every policy, the default first; start by start, so a round cut short is still paired."""
    os.makedirs(out, exist_ok=True)
    os.makedirs(os.path.join(games, "policies"), exist_ok=True)
    for p in policies.values():
        policy.check(p)
    done = {(r["policy"], r["city"], r["start"]): r["settings"] for r in rows(out)}
    for (n, _, _), had in done.items():
        if n in policies and policies[n] != had:
            sys.exit("%s was played with other settings: use another --out" % n)
    todo = [(n, c, s) for s in starts for n in policies for c in cities if (n, c, s) not in done]
    live, t = {}, time.time()
    print("%d games to play, %d done before" % (len(todo), len(done)), flush=True)
    try:
        with open(os.path.join(out, "results.jsonl"), "a") as f:
            while live or (todo and time.time() < end):
                while todo and len(live) < jobs and time.time() < end:
                    n, c, s = g = todo.pop(0)
                    d = os.path.join(games, "%s-%s+%d" % (n, c, s))
                    shutil.rmtree(d, ignore_errors=True)
                    os.makedirs(d)
                    pf = os.path.join(games, "policies", n + ".json")
                    with open(pf, "w") as pp:
                        json.dump(policies[n], pp)
                    p = subprocess.Popen([sys.executable, os.path.join(bench.HERE, "autopilot.py"), "--save", bench.SAVES[c], "--dir", d, "--years", "10",
                                          "--delay", str(s), "--no-districts", "--policy", pf],
                                         stdout=open(d + ".out", "w"), stderr=subprocess.STDOUT, start_new_session=True, cwd=bench.ROOT)
                    live[g] = (p, d, time.time())
                time.sleep(0.1)
                for g, (p, d, t0) in list(live.items()):
                    h = os.path.join(d, "history.jsonl")
                    if p.poll() is None and time.time() - max(t0, os.path.getmtime(h) if os.path.exists(h) else 0) < bench.STALL:
                        continue
                    bench.stop(d, p)
                    del live[g]
                    if not os.path.exists(os.path.join(d, "DONE")):
                        print("NOT FINISHED %s: %s" % (d, open(d + ".out").read()[-200:]), flush=True)
                        continue
                    f.write(json.dumps({"policy": g[0], "city": g[1], "start": g[2], "settings": policies[g[0]], **result(d)}) + "\n")
                    f.flush()
                    shutil.rmtree(d)
                    os.remove(d + ".out")
    finally:
        for p, d, _ in live.values():
            bench.stop(d, p)
    print("%.0f s, %d games left" % (time.time() - t, len(todo)), flush=True)


def paired(rs, name, city, value):
    """(mean, standard error, starts) of value(policy's game) - value(default's game) over the starts both have."""
    by = lambda n: {r["start"]: value(r) for r in rs if r["policy"] == n and r["city"] == city}
    a, b = by(name), by("default")
    d = [a[s] - b[s] for s in sorted(set(a) & set(b))]
    if len(d) < 2:
        return None
    m = sum(d) / len(d)
    return m, (sum((x - m) ** 2 for x in d) / (len(d) - 1) / len(d)) ** 0.5, len(d)


VALUES = [("quality %", lambda r: 100 * r["quality"] / r["quality0"], "%+.1f"), ("people", lambda r: r["people"], "%+.0f"),
          ("books", lambda r: r["books"], "%+.0f"), ("lowest", lambda r: r["low"], "%+.0f")]


def table(rs, cities):
    names = list(dict.fromkeys(r["policy"] for r in rs if r["policy"] != "default"))
    for c in cities:
        base = [r for r in rs if r["policy"] == "default" and r["city"] == c]
        if not base:
            continue
        mean = lambda f: sum(f(r) for r in base) / len(base)
        print("\n%s: default over %d starts: quality %.1f%% of the start's, people %.0f, books %.0f, lowest %.0f, %d lost" % (
            c, len(base), *(mean(f) for _, f, _ in VALUES), sum(r["lost"] for r in base)))
        print("%-28s" % "policy" + "".join("%22s" % n for n, _, _ in VALUES) + "   lost")
        for n in names:
            line = "%-28s" % n
            for _, f, fmt in VALUES:
                p = paired(rs, n, c, f)
                line += "%22s" % ("-" if p is None else (fmt % p[0]) + " (" + (fmt % p[1])[1:] + ")" + ("**" if abs(p[0]) >= 2 * p[1] and p[0] else "  "))
            mine = [r for r in rs if r["policy"] == n and r["city"] == c]
            print(line + "   %d/%d" % (sum(r["lost"] for r in mine), len(mine)))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("kind", choices=["screen", "play", "table"])
    ap.add_argument("--out", required=True)
    ap.add_argument("--games", default=os.path.join(bench.OUT, "learn"))
    ap.add_argument("--policies")
    ap.add_argument("--cities", default="Syracusae,Tarsus")
    ap.add_argument("--starts", default="40-45", help="months before the autopilot starts, FIRST-LAST")
    ap.add_argument("--jobs", type=int, default=(os.cpu_count() or 2) + 2)
    ap.add_argument("--minutes", type=float, default=600, help="start no new game after this long")
    a = ap.parse_args()
    cities, (first, last) = a.cities.split(","), map(int, a.starts.split("-"))
    if a.kind != "table":
        chosen = screening() if a.kind == "screen" else {"default": {}, **json.load(open(a.policies))}
        play(chosen, cities, range(first, last + 1), a.out, os.path.abspath(a.games), a.jobs, time.time() + 60 * a.minutes)
    table(rows(a.out), cities)


if __name__ == "__main__":
    main()
