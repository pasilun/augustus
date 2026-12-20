#!/usr/bin/env python3
"""autopilot.py: governs a city through the c3 tool server with NO model.
  autopilot.py --save "Syracusae 03-12-26 21-40.svx" --dir RUNDIR --years 20 [--reserve 1500] [--no-build]
Hands: every month send Caesar's open requests (keeps favour up, so no army). Every month, when the treasury is above the
reserve, take the biggest housing group whose need maps to a building and build it within reach of its houses (the game
refuses and says why when it can't). Writes RUNDIR/autopilot.jsonl, one line per year."""
import argparse, json, os, re, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
C3 = os.path.join(HERE, "c3")
NEEDS = [  # (text in the group's description, buildings to try in order)
    ("religious", ["temple_ceres", "temple_venus", "temple_mercury", "temple_mars", "temple_neptune"]),
    ("bath", ["baths"]), ("school", ["school"]), ("library", ["library"]), ("academy", ["academy"]),
    ("barber", ["barber"]), ("doctor", ["doctor"]), ("clinic", ["doctor"]), ("hospital", ["hospital"]),
    ("amphitheater", ["amphitheater"]), ("theater", ["theater"]), ("market", ["market"]), ("water", ["well"]),
    ("fountain", ["fountain"]),
]
def c3(env, *a):
    r = subprocess.run([sys.executable, C3, *a], env=env, capture_output=True, text=True)
    return r.stdout + r.stderr
def act(env, orders):
    return c3(env, "act", json.dumps({"orders": orders}))
def groups(text):
    out, cur = [], None
    for ln in text.splitlines():
        m = re.match(r"- (\d+) houses, (\d+) people: (.*)", ln)
        if m:
            cur = {"houses": int(m[1]), "people": int(m[2]), "need": m[3], "xy": []}; out.append(cur)
        elif cur is not None and "Houses at" in ln:
            cur["xy"] = [(int(a), int(b)) for a, b in re.findall(r"\((\d+),(\d+)\)", ln)]
    return out
CHAINS = {"Pottery": ("clay_pit", "pottery_workshop"), "Oil": ("olives_farm", "oil_workshop"),
          "Furniture": (None, "furniture_workshop"), "Weapons": ("iron_mine", "weapons_workshop")}
def site(env, name):
    for ln in c3(env, "look", "sites", name).splitlines():
        m = re.match(r"- \((\d+),(\d+)\): fits now, road beside it", ln)
        if m:
            return int(m[1]), int(m[2])
    return None
def repair_chains(env, tried, treasury_ok):
    """A good that houses use and the city makes none of: raw producer first, then the workshop, on plots with a road beside them."""
    done = 0
    for ln in c3(env, "look", "supply").splitlines():
        m = re.match(r"- (\w+): raw \w+ \((\d+) producers.*?; (\d+) workshops", ln)
        if not m or m[1] not in CHAINS or "HOUSES USE IT" not in ln or not treasury_ok:
            continue
        raw, work = CHAINS[m[1]]
        for need, b in ((int(m[2]) == 0 and "the land has none" not in ln, raw), (int(m[3]) == 0, work)):
            if need and b and (m[1], b) not in tried:
                xy = site(env, b)
                if xy:
                    r = act(env, [{"do": "build", "what": b, "x": xy[0], "y": xy[1]}])
                    ok = "built" in r
                    if ok or "not enough money" not in r:
                        tried.add((m[1], b))
                    done += ok
    return done
def upkeep_trade(env, treasury, reserve, imports=False):
    """A raw material the land lacks, which a route sells, with idle workshops waiting for it: import it (manual-import-cap: with an amount).
    Food short and a route sells food: import that too. Returns the goods set."""
    done = []
    sup = c3(env, "look", "supply")
    for ln in sup.splitlines():
        for good, prod, rest in re.findall(r"raw (\w+) \((\d+) producers, (\d+) in warehouses[^)]*a route sells it\)", ln):
            idle = re.search(r"(\d+) workshops \((\d+) idle for lack of raw material", ln)
            if imports and int(prod) == 0 and idle and int(idle[2]) > 0 and int(rest) < 15 and treasury > reserve:
                g = good.lower()
                if g not in done:
                    r = act(env, [{"do": "trade", "good": g, "set": "import", "amount": 15}])
                    if "import" in r.lower() and "refus" not in r.lower():
                        done.append(g)
    for ln in sup.splitlines():          # houses use it and it is being exported: keep it (manual-export-floor)
        g = re.match(r"- (\w+):", ln)
        if g and "HOUSES USE IT" in ln and "; export," in ln and g[1].lower() in ("pottery", "furniture", "oil", "wine") \
                and re.search(r"supplies of %s" % g[1].lower(), c3(env, "look", "housing").lower()):
            r = act(env, [{"do": "trade", "good": g[1].lower(), "set": "none"}])
            done.append("keep-" + g[1].lower())
    m = re.search(r"FOOD IS SHORT[^.]*sells (\w+) at", sup)
    if imports and m and treasury > reserve:
        r = act(env, [{"do": "trade", "good": m[1].lower(), "set": "import", "amount": 15}])
        if "import" in r.lower() and "refus" not in r.lower():
            done.append(m[1].lower())
    return done
def culture_now(rat):
    m = re.search(r"culture (\d+)/", rat.lower())
    return int(m[1]) if m else 0
def try_build(env, fixes, pending, q, kind, key, b, x, y, people, cult):
    """Dry-run the build with `check`, then do it; remember it for the two-quarter outcome test."""
    chk = c3(env, "act", json.dumps({"orders": [{"do": "check", "plan": [{"do": "build", "type": b, "x": x, "y": y, "reach": True}]}]}))
    low = chk.lower()
    if any(w in low for w in ("refused", "cannot", "not enough", "nothing", "no room", "does not fit")) and "built" not in low:
        fixes.write(json.dumps({"q": q, "kind": kind, "key": key, "b": b, "xy": [x, y], "outcome": "refused", "reason": chk.strip()[:160]}) + "\n"); fixes.flush()
        return False
    r = act(env, [{"do": "build", "type": b, "x": x, "y": y, "reach": True}])
    if "built" in r.lower() and "nothing" not in r.lower():
        pending.append({"q": q, "kind": kind, "key": key, "b": b, "xy": [x, y], "people": people, "cult": cult})
        return True
    fixes.write(json.dumps({"q": q, "kind": kind, "key": key, "b": b, "xy": [x, y], "outcome": "refused", "reason": r.strip()[:160]}) + "\n"); fixes.flush()
    return False
def judge(pending, fixes, q, gs, cult, stats, banned):
    """Two quarters on: did the group's people fall 20 percent, or culture rise?"""
    keep = []
    for p in pending:
        if q - p["q"] < 2:
            keep.append(p); continue
        if p["kind"] == "culture":
            ok = cult > p["cult"]
        else:
            now = next((g["people"] for g in gs if g["need"].lower()[:40] == p["key"]), 0)
            ok = p["kind"] == "entertainment" and not any("entertainment" in g["need"].lower() for g in gs) or now <= 0.8 * p["people"]
        out = "success" if ok else "failure"
        stats.setdefault(p["kind"], [0, 0])[0 if ok else 1] += 1
        if not ok:
            banned[(p["key"], p["xy"][0], p["xy"][1])] = q + 8
        fixes.write(json.dumps({**p, "outcome": out, "q_judged": q}) + "\n"); fixes.flush()
    pending[:] = keep
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--save", required=True); ap.add_argument("--dir", required=True)
    ap.add_argument("--years", type=int, default=20); ap.add_argument("--reserve", type=int, default=3000)
    ap.add_argument("--no-build", action="store_true"); ap.add_argument("--ent", action="store_true", default=True); ap.add_argument("--culture", action="store_true", default=True); ap.add_argument("--upkeep", action="store_true", default=True); ap.add_argument("--imports", action="store_true"); ap.add_argument("--diag", action="store_true"); ap.add_argument("--per-quarter", type=int, default=1); ap.add_argument("--finance", action="store_true", default=True)
    a = ap.parse_args()
    env = dict(os.environ, FORK_AGENT_DIR=os.path.abspath(a.dir))
    subprocess.run([os.path.join(HERE, "start.sh"), a.save, a.dir], capture_output=True)
    time.sleep(8)
    rat = c3(env, "look", "ratings")
    tg = {k: int(v) for k, v in re.findall(r"- (Culture|Prosperity|Peace|Favour) \d+/(\d+)", rat)}
    pm = re.search(r"Population (\d+)/(\d+)", rat)
    if pm:
        tg["Population"] = int(pm[2])
    json.dump(tg, open(os.path.join(a.dir, "targets.json"), "w"))
    built, refused, log = 0, 0, open(os.path.join(a.dir, "autopilot.jsonl"), "a")
    tried = set(); tre_hist = []
    fixes = open(os.path.join(a.dir, "fixes.jsonl"), "a"); pending, stats, banned = [], {}, {}
    act(env, [{"do": "salary", "rank": 0}])
    for m in range(a.years * 12):
        act(env, [{"do": "send_request"}])
        if a.diag and m % 12 == 0:
            with open(os.path.join(a.dir, "diag-year%d.txt" % (m // 12)), "w") as df:
                for sc in ("housing", "supply", "stores", "labour", "risk", "finance", "trade", "population"):
                    df.write("##### " + sc + "\n" + "\n".join(c3(env, "look", sc).splitlines()[:45]) + "\n")
        if m % 12 == 6 and "favour" in c3(env, "look", "ratings").lower():
            fav = re.search(r"Favour (\d+)/", c3(env, "look", "ratings"))
            if fav and int(fav[1]) < 40:
                act(env, [{"do": "gift", "size": "modest"}])
        if not a.no_build and m % 3 == 1:
            n = repair_chains(env, tried, True); built += n; print("m", m, "chains", n, len(tried), flush=True)
        if m % 12 == 9 and a.finance and not a.no_build:
            fin = c3(env, "look", "finance")
            t = re.search(r"tax (\d+)% \((\d+)% of people registered", fin)
            net = re.search(r"net (-?\d+)\.", fin)
            if t and net and int(net[1]) < 0:
                if int(t[2]) < 90:
                    for xy in groups(c3(env, "look", "housing"))[:2]:
                        if xy["xy"]:
                            act(env, [{"do": "build", "type": "forum", "x": xy["xy"][0][0], "y": xy["xy"][0][1], "reach": True}])
                            break
                if int(t[1]) < 10:
                    act(env, [{"do": "tax", "value": int(t[1]) + 1}])
        if a.upkeep and m % 12 == 2:
            hs0 = [json.loads(l) for l in open(os.path.join(a.dir, "history.jsonl"))]
            got = upkeep_trade(env, hs0[-1]["treasury"] if hs0 else 0, 1500, a.imports)
            if got:
                fixes.write(json.dumps({"q": m // 3, "kind": "upkeep", "key": "import " + ",".join(got), "outcome": "done"}) + "\n"); fixes.flush()
        if m % 3 == 0:
            hs = [json.loads(l) for l in open(os.path.join(a.dir, "history.jsonl"))]
            tre_hist.append(hs[-1]["treasury"] if hs else 0)
        can = len(tre_hist) > 0 and tre_hist[-1] > a.reserve and (len(tre_hist) < 5 or tre_hist[-1] >= tre_hist[-5] - 300)
        if not a.no_build and m % 3 == 0 and can:
            spent = 0
            h = c3(env, "look", "housing")
            gs = [g for g in sorted(groups(h), key=lambda g: -g["people"]) if g["xy"]]
            q = m // 3
            judge(pending, fixes, q, groups(h), culture_now(c3(env, "look", "ratings")), stats, banned)
            wants = []                       # (people stuck, key, buildings to build, anchor)
            for g in gs:
                need = g["need"].lower()
                if "entertainment" in need and a.ent:
                    wants.append((g["people"], "entertainment", ["amphitheater", "actor_colony", "gladiator_school", "theater"], g["xy"]))
                    continue
                opts = next((b for k, b in NEEDS if k in need), None)
                if opts:
                    wants.append((g["people"], need[:40], opts[:1] if opts[0] != "temple_ceres" else opts, g["xy"]))
            rat = c3(env, "look", "ratings").lower()       # culture is a win criterion: aim at what the advisor names
            if a.culture and gs and re.search(r"culture (\d+)/(\d+)", rat) and int(re.search(r"culture (\d+)/(\d+)", rat)[1]) < int(re.search(r"culture (\d+)/(\d+)", rat)[2]):
                for word, b in (("academ", "academy"), ("librar", "library"), ("school", "school"), ("theat", "theater"), ("temple", "temple_mercury"), ("religio", "temple_neptune")):
                    if word in rat.split("culture", 1)[1][:200]:
                        wants.append((1, "cult-" + b, [b], gs[0]["xy"]))
            cult0 = culture_now(rat)
            for people, key, opts, xys in wants:
                if spent >= a.per_quarter:
                    break
                kind = "entertainment" if key == "entertainment" else ("culture" if key.startswith("cult-") else "service")
                for (x, y) in xys[:3]:
                    k = (key, x, y, m // 24)
                    if k in tried or banned.get((key if kind != "entertainment" else "entertainment", x, y), 0) > q:
                        continue
                    tried.add(k)
                    ok = False
                    for b in opts:
                        if try_build(env, fixes, pending, q, kind, key if kind != "entertainment" else "entertainment", b, x, y, people, cult0):
                            built += 1; spent += 1; ok = True
                            if kind != "entertainment":
                                break
                        else:
                            refused += 1
                    if ok:
                        break
        c3(env, "advance", "1", "quiet")
        if m % 12 == 11:
            hist = [json.loads(l) for l in open(os.path.join(a.dir, "history.jsonl"))][-1]
            log.write(json.dumps({"year": m // 12 + 1, "level": hist.get("level"), "people": hist.get("people"),
                                  "treasury": hist.get("treasury"), "favour": hist.get("favour"), "culture": hist.get("culture"),
                                  "built": built, "refused": refused}) + "\n"); log.flush()
    print("FIX SUCCESS BY KIND (success, failure):", json.dumps(stats), flush=True)
    json.dump(stats, open(os.path.join(a.dir, "fix_stats.json"), "w"))
    c3(env, "quit")
main()
