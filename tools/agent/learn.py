#!/usr/bin/env python3
"""learn.py screen|play|search|proof|table --out DIR [--games DIR] [--cities Syracusae,Tarsus] [--starts 40-45] [--jobs 10] [--minutes N]
  screen  plays every policy of the screening (one setting low or high, the rest default; ap/policy.py) on each city and start
  play    the same for the policies in --policies FILE: a JSON object, name -> settings that differ from the default
  search  three rounds on the starts 40 to 51 (--starts is not used): 55 policies spread over SEARCH and the default on 4 starts a city; the best 12 on 8 more;
          10 new ones near the best, half of them where the fitted model says, on all 12. Ends with DIR/finalists.json: at most 3
  proof   plays the finalists (--policies FILE) and the default on unused starts, and says which pass PLAN.md's bar for practice (verdict())
  table   only prints the table
Every finished game is a line in DIR/results.jsonl; games already there are not played again, so a stopped round goes on where it was.
A game's directory (--games) is removed once its line is written. The table: each policy against the default on the same city and start,
mean difference and its standard error; ** at 2 standard errors or more, which chance alone gives about once in ten with six starts."""
import argparse, json, os, random, shutil, subprocess, sys, time
import bench
from ap import policy
LOST = 0.75       # people under this share of the most in the 12 months before, at any time: a lost run (PLAN.md stage 1)
SCREEN = {"reserve": (1000, 10000), "payback_years": (0.5, 4), "services_a_quarter": (1, 8), "growth_a_quarter": (1, 8), "growth_first": (1,),
          "people_waiting": (60, 250), "labour_slack": (-0.04, 0.1), "wages_over_rome": (-2, 4), "homes_a_quarter": (5, 20), "tax_max": (7, 14),
          "tax_cut_above": (5000, 15000), "festivals_a_year": (0, 4), "export_floor_months": (0, 8), "jobs_above_unemployment": (4, 25), "food_months": (1, 8)}


SEARCH = {"homes_a_quarter": (0, 10), "people_waiting": (0, 200), "services_a_quarter": (1, 8), "growth_a_quarter": (1, 8), "festivals_a_year": (0, 4),
          "reserve": (1000, 10000), "labour_slack": (-0.04, 0.1), "jobs_above_unemployment": (4, 25)}
GUESSES = {"guess-1": {"festivals_a_year": 4, "growth_a_quarter": 1},          # what looked best in the screening, put together
           "guess-2": {"festivals_a_year": 4, "growth_a_quarter": 1, "services_a_quarter": 1, "people_waiting": 60, "reserve": 10000},
           "guess-3": {"festivals_a_year": 4, "jobs_above_unemployment": 25, "labour_slack": 0.1, "people_waiting": 60}}


def screening():
    return {"default": {}, **{"%s=%s" % (k, v): {k: v} for k, vs in SCREEN.items() for v in vs}}


def rows(out):
    f = os.path.join(out, "results.jsonl")
    return [json.loads(l) for l in open(f)] if os.path.exists(f) else []


def lost(people):
    return any(p < LOST * max(people[max(0, i - 12):i]) for i, p in enumerate(people) if i)


def year(h, y):
    """The means of the twelve months of the autopilot's year y of 10; the history also has the months before it took over."""
    e = len(h) - 12 * (10 - y)
    return {k: round(sum(x[k] for x in h[e - 12:e]) / 12, 2) for k in ("people", "level", "mood", "treasury", "unemployment")}


def result(d):
    n = bench.numbers(d)
    s = n["score"]
    h = [json.loads(l) for l in open(os.path.join(d, "history.jsonl"))]
    return {"quality0": s["quality0"], "quality": s["quality"], "people0": s["people0"], "people": s["people"], "books": s["books"], "low": s["low"],
            "treasury": n["treasury"], "level": n["level"], "unemp": s["unemp"], "lost": lost([x["people"] for x in h]),
            "years": {str(y): year(h, y) for y in (5, 8, 10)}}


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


def compare(rs, name, cities, starts=None):
    """The policy against the default on the starts both have in every city. score: the mean over the cities of quality / the default's quality, both
    averaged over those starts. gains: the same, less 1, start by start."""
    by = {(r["policy"], r["city"], r["start"]): r for r in rs if starts is None or r["start"] in starts}
    ss = [s for s in sorted({s for _, _, s in by}) if all((n, c, s) in by for n in (name, "default") for c in cities)]
    if not ss:
        return None
    mean = lambda f: sum(map(f, ss)) / len(ss)
    base = {c: mean(lambda s: by["default", c, s]["quality"]) for c in cities}
    diff = lambda c, s, k: by[name, c, s][k] - by["default", c, s][k]
    gains = [sum(diff(c, s, "quality") / base[c] for c in cities) / len(cities) for s in ss]
    m = sum(gains) / len(ss)
    count = lambda n, f: sum(f(by[n, c, s]) for c in cities for s in ss)
    return {"n": len(ss), "score": 1 + m, "se": (sum((g - m) ** 2 for g in gains) / max(1, len(ss) - 1) / len(ss)) ** 0.5, "gains": gains,
            "city": {c: 1 + mean(lambda s: diff(c, s, "quality")) / base[c] for c in cities}, "books": {c: mean(lambda s: diff(c, s, "books")) for c in cities},
            "lost": [count(n, lambda r: r["lost"]) for n in (name, "default")], "debt": [count(n, lambda r: r["low"] < bench.DEBT) for n in (name, "default")]}


def safe(c):
    """No more lost runs and no more debt runs than the default; asked from 8 starts a city."""
    return c["n"] < 8 or (c["lost"][0] <= c["lost"][1] and c["debt"][0] <= c["debt"][1])


def verdict(c, errors):
    """What a finalist fails, set before the proof (PLAN.md 11.6b); empty: it passes."""
    g = sorted(c["gains"])
    tests = {"3% better": c["score"] >= 1.03, "%s standard errors" % errors: c["score"] - 1 > errors * c["se"], "without its best start": sum(g[:-1]) > 0,
             "up on 2/3 of the starts": 3 * sum(x > 0 for x in g) >= 2 * len(g), "no city down 3%": min(c["city"].values()) >= 0.97,
             "books": min(c["books"].values()) >= -1500, "no more lost or in debt": safe(c)}
    return [k for k, ok in tests.items() if not ok]


def solve(a, b):
    n = len(b)
    m = [row[:] + [y] for row, y in zip(a, b)]
    for i in range(n):
        p = max(range(i, n), key=lambda r: abs(m[r][i]))
        m[i], m[p] = m[p], m[i]
        for r in range(n):
            if r != i:
                f = m[r][i] / m[i][i]
                m[r] = [x - f * y for x, y in zip(m[r], m[i])]
    return [m[i][n] / m[i][i] for i in range(n)]


def features(settings):
    p = {**policy.DEFAULT, **settings}
    x = [2 * (p[k] - lo) / (hi - lo) - 1 for k, (lo, hi) in SEARCH.items()]
    return x + [v * v for v in x]


def fit(rs, cities, value=None):
    """Ridge on the settings and their squares, over all games; each city and start has its own level. The shrinkage is the one that predicts left-out
    policies best. value(game): something else than the score. Returns (settings -> expected score, or 1 + the difference in value to the default, shrinkage, share of the spread between left-out games it explains)."""
    qs = {c: [r["quality"] for r in rs if r["city"] == c and r["policy"] == "default"] for c in cities}
    value = value or (lambda r: r["quality"] * len(qs[r["city"]]) / sum(qs[r["city"]]))
    games = [(r["policy"], (r["city"], r["start"]), features(r["settings"]), value(r)) for r in rs if r["city"] in cities]
    names = list(dict.fromkeys(g[0] for g in games))

    def centred(gs):
        groups = {}
        for g in gs:
            groups.setdefault(g[1], []).append(g)
        out = []
        for v in groups.values():
            mx, my = [sum(c) / len(v) for c in zip(*(g[2] for g in v))], sum(g[3] for g in v) / len(v)
            out += [([a - b for a, b in zip(g[2], mx)], g[3] - my) for g in v]
        return out

    def ridge(data, k):
        n = len(data[0][0])
        a = [[sum(x[i] * x[j] for x, _ in data) + (k if i == j else 0) for j in range(n)] for i in range(n)]
        return solve(a, [sum(x[i] * y for x, y in data) for i in range(n)])

    dot = lambda w, x: sum(a * b for a, b in zip(w, x))
    best = None
    for k in (3, 10, 30, 100, 300, 1000):
        err = tot = 0
        for f in range(8):
            out = set(names[f::8])
            w = ridge(centred([g for g in games if g[0] not in out]), k)
            for x, y in centred([g for g in games if g[0] in out]):
                err, tot = err + (y - dot(w, x)) ** 2, tot + y * y
        if best is None or err < best[0]:
            best = (err, k, 1 - err / tot)
    w = ridge(centred(games), best[1])
    zero = dot(w, features({}))
    return (lambda s: 1 + dot(w, features(s)) - zero), best[1], best[2]


def setting(k, share):
    lo, hi = SEARCH[k]
    v = lo + max(0, min(1, share)) * (hi - lo)
    return round(v, 3) if isinstance(policy.DEFAULT[k], float) else 100 * round(v / 100) if k == "reserve" else round(v)


def spread(n, rnd):
    """n policies, every setting evenly over its range (Latin hypercube)."""
    cols = {k: [(i + rnd.random()) / n for i in rnd.sample(range(n), n)] for k in SEARCH}
    return {"r1-%02d" % (i + 1): {k: setting(k, cols[k][i]) for k in SEARCH} for i in range(n)}


def ranking(rs, cities):
    """[(second opinion, name, comparison, the model's score)], best first. The second opinion is the mean of the measured score and the model's."""
    model, k, r2 = fit(rs, cities)
    print("model: shrinkage %d, explains %.0f%% of the spread between left-out games" % (k, 100 * r2))
    cs = {r["policy"]: r["settings"] for r in rs if r["policy"] != "default"}
    out = [(n, compare(rs, n, cities), model(s)) for n, s in cs.items()]
    return sorted((((c["score"] + m) / 2, n, c, m) for n, c, m in out if c), key=lambda r: -r[0]), model, cs


def report(rk, cities, settings, top=20):
    print("%-9s %2s %7s %6s %7s %s %6s %6s  %s" % ("policy", "n", "score", "(se)", "model", " ".join("%9s" % c[:9] for c in cities), "lost", "debt", " ".join(k.split("_")[0] for k in SEARCH)))
    for _, n, c, m in rk[:top]:
        print("%-9s %2d %7.3f (%.3f) %7.3f %s %6s %6s  %s%s" % (n, c["n"], c["score"], c["se"], m, " ".join("%9.3f" % c["city"][x] for x in cities), "%d/%d" % tuple(c["lost"]),
              "%d/%d" % tuple(c["debt"]), " ".join(str(settings[n].get(k, "-")) for k in SEARCH), "" if safe(c) else "  OUT"), flush=True)


def search(cities, out, games, jobs, end):
    """The three rounds. Each round's policies are written down before they are played, so a stopped search goes on with the same ones."""
    def round_(n, starts, make):
        f = os.path.join(out, "round%d.json" % n)
        if not os.path.exists(f):
            with open(f, "w") as o:
                json.dump(make(), o, indent=1)
        ps = json.load(open(f))
        play({"default": {}, **ps}, cities, starts, out, games, jobs, end)
        rs = [r for r in rows(out) if r["start"] in range(40, 52)]
        want = {(p, c, s) for p in ps for c in cities for s in starts} - {(r["policy"], r["city"], r["start"]) for r in rs}
        if want:
            sys.exit("round %d: %d games missing; start again to go on" % (n, len(want)))
        rk, model, cs = ranking(rs, cities)
        print("\nround %d" % n)
        report(rk, cities, cs)
        return rs, rk, model, cs

    os.makedirs(out, exist_ok=True)
    rnd = random.Random(116)
    first = {**spread(52, rnd), **GUESSES}
    rs, rk, _, cs = round_(1, range(40, 44), lambda: first)
    by_score = lambda rk: sorted((r for r in rk if safe(r[2])), key=lambda r: -r[2]["score"])
    rs, rk, model, cs = round_(2, range(44, 52), lambda: {r[1]: cs[r[1]] for r in by_score(rk)[:12]})

    def near():
        """Rounds 1 and 2 on 23 December: every policy that looked better also ran into debt more often. So only policies are taken that by a second model,
        of the lowest treasury, leave as much as the default does."""
        low, _, _ = fit(rs, cities, lambda r: max(-3000, min(3000, r["low"])) / 1000)
        rich = lambda s: low(s) >= 0.9                          # 100 Dn less at most
        share = lambda n, k: ({**policy.DEFAULT, **cs.get(n, {})}[k] - SEARCH[k][0]) / (SEARCH[k][1] - SEARCH[k][0])
        top = [r[1] for r in rk if r[2]["n"] >= 12][:5]
        blends = []
        for _ in range(5000):                                  # between two of the best, or one of them and the default, with a small step aside
            a, b = rnd.sample(top + ["default"], 2)
            t = rnd.uniform(0.3, 0.7)
            blends.append({k: setting(k, t * share(a, k) + (1 - t) * share(b, k) + rnd.gauss(0, 0.07)) for k in SEARCH})
        pool = [{k: setting(k, rnd.random()) for k in SEARCH} for _ in range(20000)]
        far = lambda a, b: sum((x - y) ** 2 for x, y in zip(features(a)[:len(SEARCH)], features(b)[:len(SEARCH)])) ** 0.5
        new = []
        for most, some in ((5, blends), (10, pool)):           # where the model expects most, not all in one place
            for s in sorted(filter(rich, some), key=lambda s: -model(s)):
                if len(new) < most and all(far(s, x) > 0.8 for x in new):
                    new.append(s)
        return {"r3-%02d" % (i + 1): s for i, s in enumerate(new)}

    rs, rk, model, cs = round_(3, range(40, 52), near)
    last = [r for r in rk if r[2]["n"] >= 12 and safe(r[2])][:3]
    with open(os.path.join(out, "finalists.json"), "w") as o:
        json.dump({r[1]: cs[r[1]] for r in last}, o, indent=1)
    print("finalists: %s" % ", ".join(r[1] for r in last) or "none")


def proof(rs, names, cities, starts, errors):
    for n in names:
        c = compare(rs, n, cities, starts)
        bad = verdict(c, errors)
        print("%-9s %d starts: score %.3f (%.3f), %.1f standard errors, up on %d; %s; books %s; lost %d/%d, debt %d/%d: %s" % (
            n, c["n"], c["score"], c["se"], (c["score"] - 1) / (c["se"] or 1), sum(g > 0 for g in c["gains"]), ", ".join("%s %.3f" % x for x in c["city"].items()),
            ", ".join("%+.0f" % x for x in c["books"].values()), *c["lost"], *c["debt"], "PASS" if not bad else "FAILS " + ", ".join(bad)))
    print("%-10s %-10s %4s %7s %6s %5s %9s %6s" % ("policy", "city", "year", "people", "level", "mood", "treasury", "unemp"))
    for c in cities:
        for y in ("5", "8", "10"):
            for n in ["default", *names]:
                v = [r["years"][y] for r in rs if r["policy"] == n and r["city"] == c and r["start"] in starts]
                a = lambda k: sum(x[k] for x in v) / len(v)
                print("%-10s %-10s %4s %7.0f %6.2f %5.1f %9.0f %6.1f" % (n, c, y, a("people"), a("level"), a("mood"), a("treasury"), a("unemployment")))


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
    ap.add_argument("kind", choices=["screen", "play", "search", "proof", "table"])
    ap.add_argument("--out", required=True)
    ap.add_argument("--games", default=os.path.join(bench.OUT, "learn"))
    ap.add_argument("--policies")
    ap.add_argument("--cities", default="Syracusae,Tarsus")
    ap.add_argument("--starts", default="40-45", help="months before the autopilot starts, FIRST-LAST")
    ap.add_argument("--jobs", type=int, default=(os.cpu_count() or 2) + 2)
    ap.add_argument("--minutes", type=float, default=600, help="start no new game after this long")
    ap.add_argument("--errors", type=float, default=2.4, help="proof: standard errors asked for (2 with one finalist, 2.4 with three)")
    a = ap.parse_args()
    cities, (first, last) = a.cities.split(","), map(int, a.starts.split("-"))
    if a.kind == "search":
        return search(cities, a.out, os.path.abspath(a.games), a.jobs, time.time() + 60 * a.minutes)
    if a.kind != "table":
        chosen = screening() if a.kind == "screen" else {"default": {}, **json.load(open(a.policies))}
        play(chosen, cities, range(first, last + 1), a.out, os.path.abspath(a.games), a.jobs, time.time() + 60 * a.minutes)
    if a.kind == "proof":
        return proof(rows(a.out), [n for n in chosen if n != "default"], cities, range(first, last + 1), a.errors)
    table(rows(a.out), cities)


if __name__ == "__main__":
    main()
