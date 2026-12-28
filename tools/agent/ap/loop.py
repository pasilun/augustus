#!/usr/bin/env python3
"""ap/loop.py: the autopilot's main loop. Monthly: standing orders (Caesar's requests), incident recorder, survival hands and
one survival-only arbiter call. Quarterly: the ledger row and ONE arbiter call over the candidates of every hand (so the
budgets are shared), executed pick by pick; decisions.jsonl has every pick and rejection. Yearly: the directive is reloaded."""
import atexit
import json, os, re, subprocess, sys, time, types
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
from . import screens, incidents, ledger, arbiter, directive, hands, policy, replies, search, care, unhappy
PROFILE = {}        # C3_PROFILE=1: what was asked of the game -> [calls, seconds]


def c3(env, *a):
    """c3_call, counted and timed when C3_PROFILE=1 (written to <dir>/profile.json when the process ends)."""
    if not os.environ.get("C3_PROFILE"):
        return c3_call(env, *a)
    if not PROFILE:
        atexit.register(lambda: json.dump(PROFILE, open(os.path.join(env["FORK_AGENT_DIR"], "profile.json"), "w")))
    what = a[0]
    if a[0] == "look":
        what = "look " + " ".join(x for x in a[1:3] if not x.isdigit())
    elif a[0] == "act":
        what = "act check (dry run)" if '"check"' in a[1] else "act orders"
    t = time.monotonic()
    try:
        return c3_call(env, *a)
    finally:
        got = PROFILE.setdefault(what, [0, 0.0])
        got[0] += 1
        got[1] += time.monotonic() - t


def c3_call(env, *a):
    """One call to the game, as tools/agent/c3 makes it, but from this process: starting a program for each of the
    thousands of calls took most of a run's time. The game renames its answer into place, so it is whole when it is there."""
    d = env["FORK_AGENT_DIR"]
    req, resp = os.path.join(d, "request.json"), os.path.join(d, "response.txt")
    if os.path.exists(resp):
        os.remove(resp)
    with open(req + ".tmp", "w") as f:
        json.dump({"tool": a[0], "arg": " ".join(a[1:])}, f)
    os.rename(req + ".tmp", req)
    start = time.monotonic()
    while True:
        try:
            with open(resp) as f:
                text = f.read()
            os.remove(resp)
            return text
        except FileNotFoundError:
            waited = time.monotonic() - start
        if waited > 600:
            return "ERROR: no answer in 10 minutes (is the game running?)\n"
        # short naps while the answer is still young, so a short call does not lose most of a 0.5 ms nap
        time.sleep(min(max(waited / 8, 0.00005), 0.0005) if waited < 1 else 0.02)
ACTLOG = [None]
RESERVE = 500                            # Dn a building leaves in the treasury, as in the game's own plays (plays.c)
# The monthly rules by name (--off rests some of them). The steward keeps a city with RULES and has growing asked of it; RESTING is what it then
# doesn't miss (28 December, one rule off at a time in 24 games). The autopilot that grows by itself uses all but "decline" and "unhappy".
RULES = ("requests", "care", "unhappy", "labour", "ruins", "decline", "gods", "defence")
GROWTH = ("farms", "industry", "chains", "services", "culture", "homes", "district", "tax")
RESTING = GROWTH + ("curse", "crime", "health", "restock", "exports", "water")
def searched(o):
    return o.get("do") == "build" and o.get("reach") and search.knows(o["type"])
def city_of(env):
    """The game as ap/search.py and ap/care.py ask for it."""
    plan = lambda steps: [ln for ln in c3(env, "act", json.dumps({"orders": [{"do": "check", "plan": steps}]})).splitlines() if re.match(r"\d+\. ", ln)]
    return types.SimpleNamespace(look=lambda *a: c3(env, "look", *map(str, a)), grid=lambda overlay=None: scan_map(env, 0, 162, 40, overlay), plan=plan,
                                 folder=env.get("FORK_AGENT_DIR", ""), failed=lambda what: care.failed(env.get("FORK_AGENT_DIR", ""), what))
def placed(env, o):
    """An order to build near a house becomes the orders for the best place in the city (ap/search.py): (orders, what to report if there is none)."""
    orders, at = search.find(city_of(env), o["type"], (o["x"], o["y"]), RESERVE)
    return (orders, "") if orders else ([], "- %s: not built: %s.\n" % (o["type"], at))
def act(env, orders):
    r = ""
    if any(map(searched, orders)):
        found = [placed(env, o) if searched(o) else ([o], "") for o in orders]
        orders, r = [o for got, _ in found for o in got], "".join(why for _, why in found)
    for i in range(0, len(orders), 12):
        r += c3(env, "act", json.dumps({"orders": orders[i:i + 12]}))
    if ACTLOG[0] and not (len(orders) == 1 and orders[0].get("do") == "send_request"):
        ACTLOG[0].write(json.dumps({"orders": orders, "reply": r.strip()}) + "\n"); ACTLOG[0].flush()
    return r
groups = hands.groups
def scan_map(env, lo=10, hi=150, step=40, overlay=None):
    """The text map in chunks: {(x, y): letter}."""
    grid = {}
    for y0 in range(lo, hi, step):
        for x0 in range(lo, hi, step):
            txt = c3(env, "look", *(("overlay", overlay) if overlay else ("map",)), str(x0), str(y0), str(x0 + step - 1), str(y0 + step - 1))
            rows = txt.splitlines()
            # past the map's edge the game clamps the window to its last column: place the columns where they really are
            at = re.search(r"\bx (\d+)-\d+, y", txt)
            left = int(at[1]) if at else x0
            hdr = next((i for i, r in enumerate(rows) if r.startswith("     ") and r.strip().isdigit()), None)
            if hdr is None:
                continue
            for r in rows[hdr + 2:]:
                m = re.match(r"y\s*(\d+) (.*)", r)
                if m:
                    for dx, ch in enumerate(m[2]):
                        grid[(left + dx, int(m[1]))] = ch
    return grid
def books(env):
    """(income, spending, net) of last year from the finance screen, or None."""
    m = re.search(r"last year income (-?\d+), spending (-?\d+).*?net ([+-]?\d+)", c3(env, "look", "finance"))  # net has a + sign
    return tuple(int(v) for v in m.groups()) if m else None
def culture_now(rat):
    m = re.search(r"culture (\d+)/", rat.lower())
    return int(m[1]) if m else 0
def try_build(env, fixes, pending, q, kind, key, b, x, y, people, cult):
    """Dry-run the build with `check`, then do it; remember it for the two-quarter outcome test."""
    order = {"do": "build", "type": b, "x": x, "y": y, "reach": True}
    chk = "" if searched(order) else c3(env, "act", json.dumps({"orders": [{"do": "check", "plan": [order]}]}))     # the search tries its own
    if any(replies.verdict(x) in (replies.REFUSED, replies.MONEY) for x in replies.steps(chk)):
        fixes.write(json.dumps({"q": q, "kind": kind, "key": key, "b": b, "xy": [x, y], "outcome": "refused", "reason": chk.strip()[:160]}) + "\n"); fixes.flush()
        return False
    r = act(env, [order])
    if replies.verdict(r) == replies.OK:
        pending.append({"q": q, "kind": kind, "key": key, "b": b, "xy": [x, y], "people": people, "cult": cult})
        return True
    fixes.write(json.dumps({"q": q, "kind": kind, "key": key, "b": b, "xy": [x, y], "outcome": "refused", "reason": r.strip()[:160]}) + "\n"); fixes.flush()
    return False
def why_not(env, fixes, q, kind, key, b, x, y, zones):
    """Asks the game whether a new `b` would help the house at (x, y): None = build it, else the logged reason not to. A game that
    gives no WHY line builds as before, and so does OK: the house itself says that it lacks the service. GROW: food is what is missing, so the farms hand is told."""
    text = c3(env, "look", "why", b, str(x), str(y)).strip()
    code = re.search(r"^WHY .*?\(\d+,\d+\): ([A-Z]+)\b", text, re.M)
    if not code or code[1] not in ("GROW", "STOCK", "WORKERS"):
        return None
    if code[1] == "GROW":
        zones["grow_q"] = q
    fixes.write(json.dumps({"q": q, "kind": kind, "key": key, "b": b, "xy": [x, y], "outcome": "not built", "reason": text[:160]}) + "\n"); fixes.flush()
    return text
def run_want(env, fixes, pending, q, m, tried, banned, o, cult0, zones=None):
    """Carry out one build want: each anchor not tried or banned in turn, each option dry-run with `check` and built (a service
    stops at its first success, the entertainment bundle builds every option it can). With `zones` (duty on) the game is asked first
    whether a new one would help; an anchor where it would not may be asked about again next quarter. Returns (built, refused)."""
    key, kind, opts, people = o["key"], o["kind"], o["opts"], o["people"]
    bkey = key if kind != "entertainment" else "entertainment"
    built = refused = 0
    for (x, y) in o["xys"]:
        k = (key, x, y, m // 24)
        if k in tried or banned.get((bkey, x, y), 0) > q:
            continue
        tried.add(k)
        ok = False
        for b in opts:
            if zones is not None and why_not(env, fixes, q, kind, bkey, b, x, y, zones):
                tried.discard(k)
                if kind != "entertainment":
                    break               # the other options are for a plot refused, not for a service that isn't missing
            elif try_build(env, fixes, pending, q, kind, bkey, b, x, y, people, cult0):
                built += 1; ok = True
                if kind != "entertainment":
                    break
            else:
                refused += 1
        if ok:
            tried.add(k)
            break
    return built, refused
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

def hist_last(d):
    """The last history.jsonl line the game wrote, or {}."""
    try:
        ls = open(os.path.join(d, "history.jsonl")).read().splitlines()
        return json.loads(ls[-1]) if ls else {}
    except (OSError, ValueError):
        return {}
def load_directive(path):
    """The directive from a file (validated, never raises) or the default; returns (directive, problems)."""
    try:
        return directive.validate(json.load(open(path)) if path else directive.DEFAULT)
    except (OSError, ValueError):
        return directive.validate(directive.DEFAULT)
def run(a):
    P = policy.load(a.policy)             # a bad policy stops here, before a game is started
    if a.reserve is None:
        a.reserve = P["reserve"]
    os.makedirs(a.dir, exist_ok=True)
    with open(os.path.join(a.dir, "policy.json"), "w") as f:
        json.dump(P, f, indent=1)
    feasts = policy.festival_months(P["festivals_a_year"])
    env = dict(os.environ, FORK_AGENT_DIR=os.path.abspath(a.dir))
    subprocess.run([os.path.join(HERE, "start.sh"), a.save, a.dir], capture_output=True, env=dict(os.environ, FORK_DUTY="1") if a.duty else None)      # returns when the game is ready
    rat = c3(env, "look", "ratings")
    tg = {k: int(v) for k, v in re.findall(r"- (Culture|Prosperity|Peace|Favour) \d+/(\d+)", rat)}
    pm = re.search(r"Population (\d+)/(\d+)", rat)
    if pm:
        tg["Population"] = int(pm[2])
    json.dump(tg, open(os.path.join(a.dir, "targets.json"), "w"))
    ACTLOG[0] = open(os.path.join(a.dir, "actions.jsonl"), "a")
    op = lambda n: open(os.path.join(a.dir, n), "a")
    log, fixes, led, decl, inc_log = op("autopilot.jsonl"), op("fixes.jsonl"), op("ledger.jsonl"), op("decisions.jsonl"), op("incidents.jsonl")
    built = refused = 0
    tried, tre_hist, tried_safety, tried_chain, tried_crime = set(), [], {}, set(), {}
    tax_prev, homes_tried = {}, set()
    district = {"plan": None, "stage": 0, "taken": set(), "closed": a.no_districts}
    zones = {}          # when farms and an industry block were last built
    sad = {}            # the unhappy houses: since when they stand, and when they were served
    idle = {}           # what stands idle, and what stood at the start
    owed = {}           # what fell and was cleared, but could not be put back yet -> how often it was tried
    pending, stats, banned = [], {}, {}
    pend_new, crime_q, sick_q, bk, last_row = [], 0, 0, None, None
    seen_msgs, last_people = set(), None
    look = lambda *x: c3(env, "look", *x)
    off = set(a.off.split(","))
    rule = lambda name, hand: hand() if name not in off else []         # a monthly rule's candidates, unless it is switched off
    DIRECTIVE, dbad = load_directive(a.directive)
    if not a.directive:
        DIRECTIVE = policy.into_directive(P, DIRECTIVE)
    json.dump(DIRECTIVE, open(os.path.join(a.dir, "directive.json"), "w"))

    def district_log():
        """The districts' events (planned, rejected, finished, abandoned and why) to districts.jsonl."""
        if district.get("log"):
            with open(os.path.join(a.dir, "districts.jsonl"), "a") as f:
                f.writelines(json.dumps(e) + "\n" for e in district.pop("log"))

    def execute(c, m):
        """Carry out one picked candidate; returns the game's reply (or a note)."""
        nonlocal built, refused
        o = c.orders[0] if c.orders else {}
        if o.get("do") == "want":           # a build want: dry-run, build, remembered for judge()
            b_, r_ = run_want(env, fixes, pending, m // 3, m, tried, banned, o, cult0[0], zones if a.duty or o.get("ask") else None)
            built += b_; refused += r_
            r = "built %d, refused %d" % (b_, r_)
        elif o.get("do") == "first_of":       # the first order the game accepts
            r = ""
            for o_ in o["orders"]:
                r = act(env, [o_])
                if replies.verdict(r) in (replies.OK, replies.MONEY):
                    break
        elif not c.orders:                    # an alert: nothing to do in the game, the decision is logged
            r = "alert"
        else:      # one order at a time, so each has its own reply
            each = [act(env, [o_]) for o_ in c.orders]
            r = "".join(each)
        if c.key is not None and c.key[0] == "safety":
            tried_safety[c.key[1:]] = m // 3
        elif c.key is not None and c.key[0] in ("farms", "industry"):
            got = [replies.verdict(x) for x in each]
            if replies.OK in got or replies.MONEY not in got:     # short of money for all of it: again next quarter
                zones[c.key[0] + "_q"] = c.key[1]
            built += replies.OK in got
        elif c.key is not None and c.key[0] == "district":
            built += replies.OK in [replies.verdict(x) for x in each]
            hands.district_done(district, each)
        elif c.key is not None and c.key[0] == "homes":
            got = [replies.verdict(x) for x in each]
            built += replies.OK in got
            if replies.OK in got or replies.MONEY not in got:
                homes_tried.update(hands.home_tiles(c))
        elif c.key is not None and c.key[0] == "ruins":
            for line, reply in zip(c.key[1:], each[1::2]):       # each ruin has two orders: clear, then build
                stands = replies.verdict(reply) == replies.OK
                owed.pop(line, None) if stands else owed.update({line: owed.get(line, 0) + 1})
                built += stands
        elif c.key is not None and c.key[0] in ("rebuild", "posts"):
            built += replies.OK in [replies.verdict(x) for x in each]
        elif c.key is not None and c.key[0] == "statues":
            hands.statues_done(district, c.key[1], each)
        elif c.key is not None:                                   # a chain step: built, or refused for a lasting reason
            got = [replies.verdict(x) for x in each]
            if replies.OK in got or replies.REFUSED in got and replies.MONEY not in got:
                tried_chain.add(c.key)
            built += replies.OK in got
        fixes.write(json.dumps({"q": m // 3, "kind": "hand", "key": c.name, "outcome": r.strip()[:100]}) + "\n"); fixes.flush()
        district_log()
        return r
    cult0 = [None]
    for _ in range(a.delay):
        c3(env, "advance", "1", "quiet")
    for m in range(a.years * 12):
        if m and m % 12 == 0 and a.directive:        # yearly: the directive file may have been rewritten
            DIRECTIVE, dbad = load_directive(a.directive)
            json.dump(DIRECTIVE, open(os.path.join(a.dir, "directive.json"), "w"))
        if a.drill and m == 1:   # test crisis (needs FORK_DRILLS=1 for the game)
            print("DRILL", act(env, json.loads(a.drill)["orders"]).strip()[:200], flush=True)
        if "requests" not in off:
            act(env, [{"do": "send_request"}])
        for i in range(0, len(DIRECTIVE["standing_orders"]), 10):     # the directive's own orders, every month
            act(env, DIRECTIVE["standing_orders"][i:i + 10])
        # incident recorder: every new named message goes to incidents.jsonl; a serious one or a 10% fall in people
        # in a quarter also saves the screens as incident-<month>.txt
        msgs = screens.messages(look("messages"))
        if m == 0:
            incidents.new_since(msgs, seen_msgs)  # the old city's past is not an incident
        new = incidents.new_since(msgs, seen_msgs)
        rt = screens.ratings(look("ratings")); ppl = rt["population"][0] if rt.get("population") else None
        why = incidents.cause(msgs, last_people, ppl) if (m % 3 == 0 and ppl is not None) else None
        if m % 3 == 0 and ppl is not None:
            last_people = ppl
        for x in new:
            inc_log.write(json.dumps({"m": m, "msg": x["name"], "kind": x["kind"], "serious": x["serious"], "date": "%d/%d" % (x["year"], x["month"])}) + "\n")
        if why:
            inc_log.write(json.dumps({"m": m, "cause": why}) + "\n")
        if why or any(x["serious"] for x in new):
            with open(os.path.join(a.dir, "incident-%d.txt" % m), "w") as df:
                df.write("month %d: %s\n" % (m, why or ", ".join(x["name"] for x in new if x["serious"])))
                for sc in ("ratings", "finance", "housing", "risk", "stores", "messages"):
                    df.write("##### " + sc + "\n" + "\n".join(look(sc).splitlines()[:40]) + "\n")
        inc_log.flush()
        pend_new = pend_new + new
        crime_q += sum(1 for x in new if x["kind"] == "crime"); sick_q += sum(1 for x in new if x["name"] == "sickness")
        if not a.no_build and "care" not in off:
            for name, x, y, why, done in care.monthly(city_of(env), lambda orders: act(env, orders), idle):
                fixes.write(json.dumps({"q": m // 3, "kind": "idle", "key": name, "xy": [x, y], "outcome": done, "reason": why, "month": m}) + "\n")
        if not a.no_build and "unhappy" not in off:
            for x, y, people, mood, done in unhappy.monthly(city_of(env), lambda orders: act(env, orders), sad):
                fixes.write(json.dumps({"q": m // 3, "kind": "unhappy", "xy": [x, y], "people": people, "mood": mood, "outcome": done, "month": m}) + "\n")
        # --- monthly hands: labour priority, gods, curses, and the scripted invasions (quarterly, or at once on an enemy message)
        hs = hist_last(a.dir); tre = hs.get("treasury", 0)
        lab_t = look("labour")
        un = re.search(r"(\d+) unemployed", lab_t)
        cands = rule("labour", lambda: hands.labour(lab_t))
        if a.festivals:
            cands += rule("gods", lambda: hands.gods(look("religion"), yearly=(m % 12 in feasts), treasury=tre, months_since_limit=DIRECTIVE["festival_months"]))
        cands += rule("curse", lambda: hands.curse(new, tre, look))
        if not a.no_build:
            cands += rule("ruins", lambda: hands.ruins(look("ruins"), tre, idle.get("useless", ()), owed))
        if m % 3 == 0 or any(x["kind"] == "invasion" for x in new):
            cands += rule("defence", lambda: hands.defence(look("scenario"), new, hs.get("year", 0), hs.get("month", 0), lab_t, look("housing"), look("military")))
        led_h = ledger.for_arbiter(last_row, tre, DIRECTIVE) if last_row else {"treasury": tre, "unemployed": int(un[1]) if un else 0, "last_net": None}
        if un:
            led_h["unemployed"] = int(un[1])   # this month's labour screen is newer than the quarter's row
        Dq = DIRECTIVE
        q = m // 3
        if m % 3 != 0:
            # monthly: a survival-only arbiter call
            cands = [c for c in cands if c.cls == "survival"]
            if cands:
                dec = arbiter.choose(cands, led_h, DIRECTIVE)
                for c in dec["picks"]:
                    execute(c, m)
                decl.write(json.dumps({**arbiter.log_line(q, led_h, dec), "month": m}) + "\n"); decl.flush()
        else:
            # quarterly: the ledger row, then one arbiter call over every hand
            last_row = ledger.row(m, look("ratings"), look("finance"), look("housing"), msgs, pend_new, lab_t, look("religion"), look("risk"), look("scenario"), look("population")); ledger.append(led, last_row); pend_new = []
            if a.diag and m % 12 == 0:
                with open(os.path.join(a.dir, "diag-year%d.txt" % (m // 12)), "w") as df:
                    for sc in ("housing", "supply", "stores", "labour", "risk", "finance", "trade", "population"):
                        df.write("##### " + sc + "\n" + "\n".join(look(sc).splitlines()[:45]) + "\n")
            tre_hist.append(tre)
            bk = books(env)
            dyn = max(a.reserve, (bk[1] // 2) if bk else 0)
            keep = max(a.reserve, DIRECTIVE["reserve_dn"])          # for problems; the arbiter judges the rest by payback
            can = tre_hist[-1] > keep and (len(tre_hist) < 5 or tre_hist[-1] >= tre_hist[-5] - 300) and (not bk or bk[2] >= -300)
            good = can and bk and bk[2] > 0 and tre_hist[-1] > dyn + 2000
            budget = P["services_a_quarter"] if good else a.per_quarter
            growth = P["growth_a_quarter"] if good else a.per_quarter
            led_h = ledger.for_arbiter(last_row, tre, DIRECTIVE)
            if un:
                led_h["unemployed"] = int(un[1])
            led_h["cushion"] = dyn
            led_h["spare"] = hands.spare_workers(lab_t, led_h.get("unemployed", 0), P["labour_slack"])
            led_h["payback_years"] = P["payback_years"]
            cands += hands.wages(lab_t, P["wages_over_rome"])
            wg = re.search(r"wages (\d+) Dn", lab_t)
            led_h["wage"] = int(wg[1]) if wg else 0
            h = look("housing")
            cult0[0] = culture_now(look("ratings"))
            if not a.no_build:
                judge(pending, fixes, q, groups(h), cult0[0], stats, banned)
            grid = scan_map(env, overlay="crime") if crime_q and "crime" not in off else {}
            worst = max(((int(ch), x, y) for (x, y), ch in grid.items() if ch.isdigit()), default=None)
            if worst and worst[0] >= 5 and tried_crime.get((worst[1] // 10, worst[2] // 10), -99) < m - 36:
                tried_crime[(worst[1] // 10, worst[2] // 10)] = m   # one prefecture per 10x10 block per three years
                cands += hands.crime("y%d %s%s" % (worst[2], "." * worst[1], worst[0]))
            gs_h = groups(h)
            cands += rule("health", lambda: hands.health(look("health"), sick_q, gs_h[0]["xy"][0] if gs_h and gs_h[0]["xy"] else None))
            crime_q = sick_q = 0
            if a.imports:
                cands += hands.food(look, tre)
            if a.upkeep and a.imports and m % 12 == 0:
                cands += hands.imports(look, bk[2] if bk else None, tre)
            if a.upkeep:                # an order already set, so also without --imports
                cands += rule("restock", lambda: hands.restock(look, tre))
            if a.upkeep and m % 12 == 0:
                cands += rule("exports", lambda: hands.exports(look, DIRECTIVE["export_floor_months"]))
            if not a.no_build:
                cands += rule("water", lambda: hands.water(h, tried, banned, q, m))
                cands += rule("decline", lambda: hands.decline(h, led_h["spare"], tried, banned, q, m))
                if "fire_collapse" not in DIRECTIVE["hands_off"]:
                    cands += hands.fire_collapse(look, tried_safety, q, tre)
            if not a.no_build:
                cands += rule("chains", lambda: hands.chains(look, tried_chain))
                lots = district["plan"]["lots"] if district["plan"] else ()
                cands = rule("farms", lambda: hands.farms(look, zones, q, district["plan"], P["food_months"])) + \
                    rule("industry", lambda: hands.industry(look, zones, q, lots, P["jobs_above_unemployment"])) + cands
                cands += rule("homes", lambda: hands.homes(look, lambda: scan_map(env, 0, 162, 40), homes_tried, P["homes_a_quarter"]))
                if a.population and "district" not in off:          # first, so the dry run prices it
                    cands = hands.district(look, lambda: scan_map(env, 0, 162, 40), district, hs.get("mood", 0), DIRECTIVE, led_h.get("needs"), q=q,
                                           check=lambda o: c3(env, "act", json.dumps({"orders": [{"do": "check", "plan": o}]}))) + cands
                    district_log()
                if m % 12 == 9 and a.finance:
                    fin_t = look("finance")
                    cands += rule("tax", lambda: hands.tax(fin_t, hs.get("mood", 0), DIRECTIVE["tax_max"], DIRECTIVE["tax_mood_min"], a.old_tax, tax_prev.get("mood")))
                    cands += hands.tax_cut(fin_t, tre, P["tax_cut_above"])
                    tax_prev["mood"] = hs.get("mood", 0)
                    if not a.no_forum:
                        cands += hands.forum(fin_t, look, lambda: scan_map(env, overlay="tax"))
                if can:
                    cands += rule("services", lambda: hands.services(h, tried, banned, q, m, a.ent, district.get("villa_box"), P["people_waiting"]))
                    if a.culture and "culture" not in off:
                        cands += hands.culture(look("ratings"), h, tried, banned, q, m)
            Dq = dict(DIRECTIVE, reserve_dn=keep, max_picks={**DIRECTIVE["max_picks"], "gating": max(budget, 1) if can else DIRECTIVE["max_picks"]["gating"], "growth": max(growth, 1) if can else DIRECTIVE["max_picks"]["growth"]})
            arbiter.annotate(cands, lambda o: c3(env, "act", json.dumps({"orders": [{"do": "check", "plan": o}]})))
            remaining = budget
            for rnd in range(12):                  # a refused build want lets the next one try, up to the quarter's budget
                if not cands or (rnd and remaining <= 0):
                    break
                dec = arbiter.choose(cands, led_h, Dq)
                decl.write(json.dumps({**arbiter.log_line(q, led_h, dec), "round": rnd, "budget_left": remaining}) + "\n"); decl.flush()
                if not dec["picks"]:
                    break
                for c in dec["picks"]:
                    b0 = built
                    execute(c, m)
                    if c.orders and c.orders[0].get("do") == "want":
                        remaining -= built - b0; led_h["treasury"] -= 60 * (built - b0)
                    cands.remove(c)
                    if not (c.orders and c.orders[0].get("do") == "want") or built > b0:
                        led_h["spare"] -= c.workers      # later rounds see these workers as taken
                cands = [c for c in cands if c.orders and c.orders[0].get("do") == "want"]   # later rounds: only more build wants
        c3(env, "advance", "1", "quiet")
        if m % 12 == 11:
            hist = hist_last(a.dir)
            log.write(json.dumps({"year": m // 12 + 1, "level": hist.get("level"), "people": hist.get("people"),
                                  "treasury": hist.get("treasury"), "favour": hist.get("favour"), "culture": hist.get("culture"),
                                  "built": built, "refused": refused}) + "\n"); log.flush()
    print("FIX SUCCESS BY KIND (success, failure):", json.dumps(stats), flush=True)
    open(os.path.join(a.dir, "DONE"), "w").write("finished %d years\n" % a.years)   # apscore scores only finished runs
    json.dump(stats, open(os.path.join(a.dir, "fix_stats.json"), "w"))
    c3(env, "quit")
    for fh in (log, fixes, led, decl, inc_log, ACTLOG[0]):
        fh.close()
    ACTLOG[0] = None
