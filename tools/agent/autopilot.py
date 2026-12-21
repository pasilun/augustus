#!/usr/bin/env python3
"""autopilot.py: governs a city through the c3 tool server with NO model.
  autopilot.py --save "Syracusae 03-12-26 21-40.svx" --dir RUNDIR --years 20 [--reserve 1500] [--no-build]
Hands: every month send Caesar's open requests (keeps favour up, so no army). Every month, when the treasury is above the
reserve, take the biggest housing group whose need maps to a building and build it within reach of its houses (the game
refuses and says why when it can't). Writes RUNDIR/autopilot.jsonl, one line per year."""
import argparse, json, os, re, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from ap import screens, incidents, ledger, arbiter, directive, hands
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
ACTLOG = [None]
def act(env, orders):
    r = c3(env, "act", json.dumps({"orders": orders}))
    if ACTLOG[0] and not (len(orders) == 1 and orders[0].get("do") == "send_request"):
        ACTLOG[0].write(json.dumps({"orders": orders, "reply": r.strip()[:160]}) + "\n"); ACTLOG[0].flush()
    return r
def won(env, tg):
    """Every win criterion met right now (ratings screen)."""
    rat = c3(env, "look", "ratings")
    cur = {k: int(v) for k, v in re.findall(r"- (Culture|Prosperity|Peace|Favour) (\d+)/", rat)}
    pm = re.search(r"Population (\d+)/", rat)
    if pm:
        cur["Population"] = int(pm[1])
    return bool(tg) and all(cur.get(k, 0) >= v for k, v in tg.items())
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
def scan_map(env, lo=10, hi=150, step=40, overlay=None):
    """The text map in chunks: {(x, y): letter}."""
    grid = {}
    for y0 in range(lo, hi, step):
        for x0 in range(lo, hi, step):
            txt = c3(env, "look", *(("overlay", overlay) if overlay else ("map",)), str(x0), str(y0), str(x0 + step - 1), str(y0 + step - 1))
            rows = txt.splitlines()
            hdr = next((i for i, r in enumerate(rows) if r.startswith("     ") and r.strip().isdigit()), None)
            if hdr is None:
                continue
            for r in rows[hdr + 2:]:
                m = re.match(r"y\s*(\d+) (.*)", r)
                if m:
                    for dx, ch in enumerate(m[2]):
                        grid[(x0 + dx, int(m[1]))] = ch
    return grid
def forum_near_uncovered(env, fixes, q):
    """Tax overlay: the most crowded spot of houses no collector reaches; the nearest forum plot with a road beside it."""
    grid = scan_map(env, overlay="tax")
    zeros = [t for t, ch in grid.items() if ch == "0"]
    if len(zeros) < 8:
        fixes.write(json.dumps({"q": q, "kind": "forum", "outcome": "no uncovered houses", "zeros": len(zeros)}) + "\n"); return False
    zs = set(zeros)
    ax, ay = max(zeros, key=lambda t: sum(((t[0] + i, t[1] + j) in zs) for i in range(-8, 9) for j in range(-8, 9)))
    sites = c3(env, "look", "sites", "forum", str(ax), str(ay))
    cand = []
    for ln in sites.splitlines():
        m = re.match(r"- \((\d+),(\d+)\): fits now, road beside it", ln)
        if m:
            x, y = int(m[1]), int(m[2]); cand.append((abs(x - ax) + abs(y - ay), x, y))
    for d, x, y in sorted(cand)[:3]:
        r = act(env, [{"do": "build", "what": "forum", "x": x, "y": y}])
        fixes.write(json.dumps({"q": q, "kind": "forum", "anchor": [ax, ay], "site": [x, y], "dist": d, "zeros": len(zeros), "reply": r.strip()[:120]}) + "\n"); fixes.flush()
        if "built" in r:
            return True
    return False
def housing_strip(grid):
    """Best 2-wide strip (length 3-6, either way) of clear tiles with a road along a long side, near houses, away from industry."""
    best, bs = None, 0
    ok = ".,x"
    for (x, y), ch in list(grid.items()):
        if ch not in ok:
            continue
        for w, h in ((2, 3), (2, 4), (2, 5), (2, 6), (3, 2), (4, 2), (5, 2), (6, 2)):
            tiles = [(x + i, y + j) for i in range(w) for j in range(h)]
            if any(grid.get(t) not in tuple(ok) for t in tiles):
                continue
            ring = [(x + i, y + j) for i in range(-1, w + 1) for j in range(-1, h + 1) if (i, j) not in [(a, b) for a in range(w) for b in range(h)]]
            letters = [grid.get(t, "?") for t in ring]
            if any(c in "IfbPRSG" for c in letters):
                continue
            side = [(x + i, y - 1) for i in range(w)] + [(x + i, y + h) for i in range(w)] if w > h else [(x - 1, y + j) for j in range(h)] + [(x + w, y + j) for j in range(h)]
            if sum(grid.get(t) == "=" for t in side) < max(w, h):
                continue
            near = sum(grid.get((x + i, y + j)) in ("h", "H", "g") for i in range(-4, w + 4) for j in range(-4, h + 4))
            if near < 4:
                continue
            sc = len(tiles) + 2 * sum(grid[t] == "," for t in tiles) + near / 4 - sum(grid[t] == "x" for t in tiles) * 0.5
            if sc > bs:
                best, bs = (x, y, x + w - 1, y + h - 1), sc
    return best
def population_hands(env, fixes, q, treasury, reserve, mood, tried_strips, target=0):
    pop = c3(env, "look", "population")
    room = re.search(r"room for (\d+) more", pop)
    lab = c3(env, "look", "labour")
    un = re.search(r"(\d+) unemployed \((\d+)%\)", lab)
    room = int(room[1]) if room else 999
    un = int(un[2]) if un else 0
    did = []
    if un > 10 and treasury > reserve:
        sup = c3(env, "look", "supply")
        for good, prodre, wk in (("Weapons", r"Weapons: raw Iron \((\d+) producers", "weapons_workshop"), ("Furniture", r"Furniture: raw Timber \((\d+) producers", "furniture_workshop")):
            m = re.search(prodre, sup)
            line = next((l for l in sup.splitlines() if l.startswith("- " + good)), "")
            idle = re.search(r"workshops \((\d+) idle", line)
            if m and int(m[1]) > 0 and idle and int(idle[1]) == 0:
                xy = site(env, wk)
                if not xy:
                    did.append("no-site-" + wk); continue
                r = act(env, [{"do": "build", "what": wk, "x": xy[0], "y": xy[1]}])
                did.append(("built-" if "built" in r else "refused-") + wk)
                if "built" in r:
                    break
            elif m:
                did.append("skip-%s(prod %s, idle %s)" % (wk, m[1], idle[1] if idle else "?"))
    pm = re.search(r"(\d+) people in", pop)
    people = int(pm[1]) if pm else 0
    bk = books(env)
    dyn = max(reserve, (bk[1] // 2) if bk else 0)
    if room < max(150, 0.1 * people) and (not target or people < target) and un < 10 and mood >= 50 and treasury > dyn and (not bk or bk[2] >= -300):
        grid = scan_map(env)
        strips = 0
        for _ in range(6):
            st = housing_strip(grid)
            if not st or st in tried_strips:
                break
            tried_strips.add(st)
            r = act(env, [{"do": "drag", "what": "housing", "x1": st[0], "y1": st[1], "x2": st[2], "y2": st[3]}])
            if "refus" not in r.lower() and "nothing" not in r.lower() and "cannot" not in r.lower():
                did.append("housing%s" % (st,)); strips += 1
                if strips >= 3:
                    break
                for x in range(st[0], st[2] + 1):
                    for y in range(st[1], st[3] + 1):
                        grid[(x, y)] = "h"
    fixes.write(json.dumps({"q": q, "kind": "population", "room": room, "unemployment": un, "did": did}) + "\n"); fixes.flush()
    return did
def safety_hand(env, fixes, q, treasury, tried_safety):
    """Fire and collapse: a prefecture (engineers post) beside the worst building that is URGENT or at >= 60% of the
    limit, once a quarter each, when the treasury allows. Candidate source: look risk."""
    if treasury < 400:
        return 0
    txt = c3(env, "look", "risk")
    done = 0
    for head, limit, b in (("Fire risk", 100, "prefecture"), ("Damage", 200, "engineers_post")):
        part = txt.split(head, 1)[1].split("\n\n")[0] if head in txt else ""
        part = part.split("Damage:")[0] if head == "Fire risk" else part
        for ln in part.splitlines():
            m = re.match(r"- (URGENT )?(.+?) at \((\d+),(\d+)\): (\d+)", ln)
            if not m or (not m[1] and int(m[5]) < 0.6 * limit):
                continue
            x, y = int(m[3]), int(m[4])
            if tried_safety.get((b, x, y), -99) > q - 4:
                continue
            tried_safety[(b, x, y)] = q
            chk = c3(env, "act", json.dumps({"orders": [{"do": "check", "plan": [{"do": "build", "type": b, "x": x, "y": y, "reach": True}]}]})).lower()
            ok = False
            if not any(w in chk for w in ("refused", "cannot", "not enough", "nothing", "no room", "does not fit")) or "built" in chk:
                r = act(env, [{"do": "build", "type": b, "x": x, "y": y, "reach": True}])
                ok = re.search(r"\b[1-9]\d* of \d+ placed|built", r.lower()) is not None
            fixes.write(json.dumps({"q": q, "kind": "safety", "reply": r[:100] if ok is False and 'r' in dir() else "", "key": b, "xy": [x, y], "outcome": "done" if ok else "refused"}) + "\n"); fixes.flush()
            if ok:
                done += 1; break
    return done
def books(env):
    """(income, spending, net) of last year from the finance screen, or None."""
    m = re.search(r"last year income (-?\d+), spending (-?\d+).*?net ([+-]?\d+)", c3(env, "look", "finance"))  # net has a + sign
    return tuple(int(v) for v in m.groups()) if m else None
def festival_hand(env, treasury, reserve):
    """A god's mood falls with the months since its last festival and a low mood gathers wrath (manual-god-moods; Ceres' wrath
    cursed Lugdunum's farms and wiped the city). One festival a year for the lowest-mood god."""
    rel = c3(env, "look", "religion")
    gods = [(int(m[2]), m[1].lower(), int(m[4]), int(m[3])) for m in re.finditer(r"- (\w+): mood (\d+)/100, coverage (\d+)%, wrath bolts (\d+), (\d+) months", rel)]
    gods = [(int(mm[2]), mm[1].lower(), int(mm[5]), int(mm[4])) for mm in re.finditer(r"- (\w+): mood (\d+)/100, coverage (\d+)%, wrath bolts (\d+), (\d+) months", rel)]
    if not gods or treasury < reserve:
        return None
    mood, god, months, bolts = min(gods)
    if mood >= 75 and bolts == 0 and months < 24:
        return None
    r = act(env, [{"do": "festival", "god": god, "size": "small"}])
    return god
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
def build_parser():
    ap = argparse.ArgumentParser()
    ap.add_argument("--save", required=True); ap.add_argument("--dir", required=True)
    ap.add_argument("--years", type=int, default=20); ap.add_argument("--reserve", type=int, default=3000)
    ap.add_argument("--no-build", action="store_true"); ap.add_argument("--ent", action="store_true", default=True); ap.add_argument("--culture", action="store_true", default=True); ap.add_argument("--upkeep", action="store_true", default=True); ap.add_argument("--imports", action="store_true"); ap.add_argument("--population", action="store_true", default=True); ap.add_argument("--no-forum", action="store_true", default=True); ap.add_argument("--forum", dest="no_forum", action="store_false"); ap.add_argument("--old-tax", action="store_true", default=True); ap.add_argument("--tax-gate", dest="old_tax", action="store_false"); ap.add_argument("--gifts", action="store_true", default=True); ap.add_argument("--festivals", action="store_true", default=True); ap.add_argument("--safety", action="store_true", default=False); ap.add_argument("--no-safety", dest="safety", action="store_false"); ap.add_argument("--directive", default=None); ap.add_argument("--hands", action="store_true", default=True); ap.add_argument("--no-hands", dest="hands", action="store_false"); ap.add_argument("--drill", default=None); ap.add_argument("--diag", action="store_true"); ap.add_argument("--per-quarter", type=int, default=1); ap.add_argument("--finance", action="store_true", default=True)
    return ap
def main():
    a = build_parser().parse_args()
    env = dict(os.environ, FORK_AGENT_DIR=os.path.abspath(a.dir))
    subprocess.run([os.path.join(HERE, "start.sh"), a.save, a.dir], capture_output=True)
    time.sleep(8)
    rat = c3(env, "look", "ratings")
    tg = {k: int(v) for k, v in re.findall(r"- (Culture|Prosperity|Peace|Favour) \d+/(\d+)", rat)}
    pm = re.search(r"Population (\d+)/(\d+)", rat)
    if pm:
        tg["Population"] = int(pm[2])
    json.dump(tg, open(os.path.join(a.dir, "targets.json"), "w"))
    ACTLOG[0] = open(os.path.join(a.dir, "actions.jsonl"), "a")
    built, refused, log = 0, 0, open(os.path.join(a.dir, "autopilot.jsonl"), "a")
    tried = set(); tre_hist = []; tried_strips = set(); tried_safety = {}
    fixes = open(os.path.join(a.dir, "fixes.jsonl"), "a"); pending, stats, banned = [], {}, {}
    act(env, [{"do": "salary", "rank": 0}])
    hold = False
    led = open(os.path.join(a.dir, "ledger.jsonl"), "a"); pend_new = []; last_gift = -99; crime_q = 0; tried_crime = {}
    decl = open(os.path.join(a.dir, "decisions.jsonl"), "a")
    DIRECTIVE, dbad = directive.validate(json.load(open(a.directive)) if a.directive else directive.DEFAULT)
    json.dump(DIRECTIVE, open(os.path.join(a.dir, "directive.json"), "w"))
    seen_msgs, last_people, inc_log = set(), None, open(os.path.join(a.dir, "incidents.jsonl"), "a")
    for m in range(a.years * 12):
        if a.drill and m == 1:   # test crisis (needs FORK_DRILLS=1 for the game)
            print("DRILL", act(env, json.loads(a.drill)["orders"]).strip()[:200], flush=True)
        act(env, [{"do": "send_request"}])
        # incident recorder: every new named message goes to incidents.jsonl; a serious one or a 10% fall in people
        # in a quarter also saves the screens as incident-<month>.txt
        msgs = screens.messages(c3(env, "look", "messages"))
        if m == 0:
            incidents.new_since(msgs, seen_msgs)  # the old city's past is not an incident
        new = incidents.new_since(msgs, seen_msgs)
        rt = screens.ratings(c3(env, "look", "ratings")); ppl = rt["population"][0] if rt.get("population") else None
        why = incidents.cause(msgs, last_people, ppl) if (m % 3 == 0 and ppl is not None) else None
        if m % 3 == 0 and ppl is not None:
            last_people = ppl
        fav_now = rt["favour"][0] if rt.get("favour") else None
        if a.gifts and fav_now is not None and fav_now <= 25 and m - last_gift >= 3:   # sentinel: Caesar's army comes at favour <= 10
            for size in ("lavish", "generous", "modest"):
                r = act(env, [{"do": "gift", "size": size}])
                if "sent" in r.lower() or ("gift" in r.lower() and "refus" not in r.lower() and "savings" not in r.lower()):
                    last_gift = m; inc_log.write(json.dumps({"m": m, "hand": "favour gift " + size, "favour": fav_now}) + "\n"); break
        if a.hands:
            # hands as candidates: labour priority and gods every month; crime and health every quarter; the arbiter picks
            lab_t = c3(env, "look", "labour")
            cands = hands.labour(lab_t) + hands.gods(c3(env, "look", "religion"))
            crime_q += sum(1 for x in new if x["kind"] == "crime")
            if m % 3 == 2:
                grid = scan_map(env, overlay="crime") if crime_q else {}
                crime_q = 0
                worst = max(((int(ch), x, y) for (x, y), ch in grid.items() if ch.isdigit()), default=None)
                if worst and worst[0] >= 5 and tried_crime.get((worst[1] // 10, worst[2] // 10), -99) < m - 36:
                    tried_crime[(worst[1] // 10, worst[2] // 10)] = m   # one prefecture per 10x10 block per three years
                    cands += hands.crime("y%d %s%s" % (worst[2], "." * worst[1], worst[0]))
                gs_h = groups(c3(env, "look", "housing"))
                cands += hands.health(c3(env, "look", "health"), sum(1 for x in new if x["name"] == "sickness"), gs_h[0]["xy"][0] if gs_h and gs_h[0]["xy"] else None)
            if cands:
                hs_h = [json.loads(l) for l in open(os.path.join(a.dir, "history.jsonl"))]
                un = re.search(r"(\d+) unemployed", lab_t)
                led_h = {"treasury": hs_h[-1]["treasury"] if hs_h else 0, "unemployed": int(un[1]) if un else 0, "last_net": None}
                dec = arbiter.choose(cands, led_h, DIRECTIVE)
                for c in dec["picks"]:
                    r = act(env, c.orders)
                    fixes.write(json.dumps({"q": m // 3, "kind": "hand", "key": c.name, "outcome": r.strip()[:100]}) + "\n"); fixes.flush()
                decl.write(json.dumps({**arbiter.log_line(m // 3, led_h, dec), "hands": True}) + "\n"); decl.flush()
        for x in new:
            inc_log.write(json.dumps({"m": m, "msg": x["name"], "kind": x["kind"], "serious": x["serious"], "date": "%d/%d" % (x["year"], x["month"])}) + "\n")
        if why:
            inc_log.write(json.dumps({"m": m, "cause": why}) + "\n")
        if why or any(x["serious"] for x in new):
            with open(os.path.join(a.dir, "incident-%d.txt" % m), "w") as df:
                df.write("month %d: %s\n" % (m, why or ", ".join(x["name"] for x in new if x["serious"])))
                for sc in ("ratings", "finance", "housing", "risk", "stores", "messages"):
                    df.write("##### " + sc + "\n" + "\n".join(c3(env, "look", sc).splitlines()[:40]) + "\n")
        inc_log.flush()
        pend_new = pend_new + new
        if m % 3 == 0:
            ledger.append(led, ledger.row(m, c3(env, "look", "ratings"), c3(env, "look", "finance"), c3(env, "look", "housing"), msgs, pend_new)); pend_new = []
        if m % 3 == 0:
            hold = won(env, tg)
        if a.diag and m % 12 == 0:
            with open(os.path.join(a.dir, "diag-year%d.txt" % (m // 12)), "w") as df:
                for sc in ("housing", "supply", "stores", "labour", "risk", "finance", "trade", "population"):
                    df.write("##### " + sc + "\n" + "\n".join(c3(env, "look", sc).splitlines()[:45]) + "\n")
        if a.festivals and m % 12 == 3:
            hsf = [json.loads(l) for l in open(os.path.join(a.dir, "history.jsonl"))]
            festival_hand(env, hsf[-1]["treasury"] if hsf else 0, 1200)
        if m % 12 == 6:      # favour below its target (or 40): the best gift the savings allow, once a year
            fav = re.search(r"Favour (\d+)/", c3(env, "look", "ratings"))
            if fav and int(fav[1]) < max(40, tg.get("Favour", 0) + (10 if a.gifts else 0)):
                for size in (("lavish", "generous", "modest") if a.gifts else ("modest",)):
                    r = act(env, [{"do": "gift", "size": size}])
                    if "sent" in r.lower() or "gift" in r.lower() and "refus" not in r.lower() and "savings" not in r.lower():
                        break
        if not a.no_build and not hold and m % 3 == 1:
            n = repair_chains(env, tried, True); built += n; print("m", m, "chains", n, len(tried), flush=True)
        if m % 12 == 9 and a.finance and not a.no_build and not hold:
            fin = c3(env, "look", "finance")
            t = re.search(r"tax (\d+)% \((\d+)% of people registered", fin)
            net = re.search(r"net (-?\d+)\.", fin)
            if t and net and int(net[1]) < 0:
                if int(t[2]) < 90 and not a.no_forum:
                    forum_near_uncovered(env, fixes, m // 3)
                if int(t[1]) < 10 and (a.old_tax or int(t[2]) >= 90):
                    act(env, [{"do": "tax", "value": int(t[1]) + 1}])
        if a.population and not a.no_build and not hold and m % 12 == 5:
            hs1 = [json.loads(l) for l in open(os.path.join(a.dir, "history.jsonl"))]
            population_hands(env, fixes, m // 3, hs1[-1]["treasury"] if hs1 else 0, a.reserve, hs1[-1].get("mood", 0) if hs1 else 0, tried_strips, json.load(open(os.path.join(a.dir, "targets.json"))).get("Population", 0))
        if a.upkeep and m % 12 == 2:
            hs0 = [json.loads(l) for l in open(os.path.join(a.dir, "history.jsonl"))]
            got = upkeep_trade(env, hs0[-1]["treasury"] if hs0 else 0, 1500, a.imports)
            if got:
                fixes.write(json.dumps({"q": m // 3, "kind": "upkeep", "key": "import " + ",".join(got), "outcome": "done"}) + "\n"); fixes.flush()
        if a.safety and not a.no_build and m % 3 == 2:
            hsx = [json.loads(l) for l in open(os.path.join(a.dir, "history.jsonl"))]
            safety_hand(env, fixes, m // 3, hsx[-1]["treasury"] if hsx else 0, tried_safety)
        if m % 3 == 0:
            hs = [json.loads(l) for l in open(os.path.join(a.dir, "history.jsonl"))]
            tre_hist.append(hs[-1]["treasury"] if hs else 0)
        bk = books(env) if m % 3 == 0 else bk if "bk" in dir() else None
        dyn = max(a.reserve, (bk[1] // 2) if bk else 0)
        can = len(tre_hist) > 0 and tre_hist[-1] > dyn and (len(tre_hist) < 5 or tre_hist[-1] >= tre_hist[-5] - 300) and (not bk or bk[2] >= -300)
        budget = 3 if (can and bk and bk[2] > 0 and tre_hist[-1] > dyn + 2000) else a.per_quarter
        if not a.no_build and not hold and m % 3 == 0 and can:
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
            # shadow arbiter: what the arbiter would pick from today's wants, logged next to what the loop then does
            cands = [arbiter.Cand("%s@%d,%d" % (opts[0], xys[0][0], xys[0][1]) if xys else opts[0], "growth" if key.startswith("cult-") else "gating",
                                  60, 0, float(people)) for people, key, opts, xys in wants]
            led_now = {"treasury": tre_hist[-1], "unemployed": 99, "last_net": bk[2] if bk else None}
            dec = arbiter.choose(cands, led_now, DIRECTIVE)
            decl.write(json.dumps({**arbiter.log_line(m // 3, led_now, dec), "autopilot_budget": budget}) + "\n"); decl.flush()
            for people, key, opts, xys in wants:
                if spent >= budget:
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
    open(os.path.join(a.dir, "DONE"), "w").write("finished %d years\n" % a.years)   # apscore scores only finished runs
    json.dump(stats, open(os.path.join(a.dir, "fix_stats.json"), "w"))
    c3(env, "quit")
if __name__ == "__main__":
    main()
