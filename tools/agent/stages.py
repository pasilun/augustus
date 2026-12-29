#!/usr/bin/env python3
"""stages.py TEST [TEST ...] [--stages 1,6] [--starts 0,1,2] [--years N] [--jobs 8] [--out FOLDER] [--against FOLDER]
How good is the steward? The same games every time: Valentia at eight stages, each from three starts (0, 1 and 2 months in).
  keep     three years alone, nothing asked of him
  asks     three years with a fixed course a year for each stage
  wishes   the same with asks as results, one fixed list a stage, asked again each year (--grow: all the monthly rules, as before the asks)
  town     a year with one ask, "homes 1000", at six places, two of them in other cities: do the people come, and does all that was built work?
  village  the village for three years with one list of plain asks
  harm     the large city is misruled (granaries shut, high tax, no wages) until a third of its people are gone; then three years alone: does it rise again?
  rules    three years alone with one of the monthly rules switched off at a time (RULES in ap/loop.py): who is missed?
  replay   four five-year courses that Sonnet chose for the grown city
  place    23 single buildings, a few in each copy of the city, then two months (four where there are homes): has each a road, workers, and houses or a supplier in reach?
  bad      ten buildings put in bad places on purpose in the city, three months later: are they mended or gone, and does all that worked still stand?
  results  a year with one ask as a result ("make oil 40"), ten that suit each stage and five that can't be done, each in a fresh copy, from one start:
           is it reached by the game's own figures, or is there an honest reason, and is the city as good as without the ask?
  honest   what can't be done (no such ground, no workers, no money): is it refused, with the true reason, and nothing built?
stages.py picture FOLDER    the end cities of a run (keep, else the first test there) on one sheet: FOLDER/cities.png
--against prints the difference to an older run. Better or worse is a change of the average greater than the spread between the
starts, in the old run or the new one; everything else is the same.
Results: FOLDER/TEST.json and TEST.txt, the games in FOLDER/games. Stages 1 to 6 are read from test/fork-saves, 7 and 8 from C3_FIXTURES."""
import argparse, collections, concurrent.futures, json, os, re, subprocess, sys, tempfile, time, types
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from ap import loop
from steward import facts, hands, places, results
from steward.city import City, fill_data, game_files
SAVES = os.path.join(ROOT, "test", "fork-saves")
FIXTURES = os.environ.get("C3_FIXTURES", os.path.expanduser("~/.local/share/c3-gov/fixtures/valentia"))
STAGES = {"1-start": "quicksave-Valentia-2026-12-19 07-12-24.svx", "2-village": "quicksave-Valentia-2026-12-19 08-09-18.svx",
          "3-small-town": "quicksave-Valentia-2026-12-19 22-06-14.svx", "4-town": "quicksave-Valentia-2026-12-20 08-51-31.svx",
          "5-city": "quicksave-Valentia-2026-12-20 13-08-22.svx", "6-grown": "Valentia 20-12-26 13-34.svx",
          "7-large": None, "8-collapsed": None, "tarsus": "Tarsus 18-12-26 20-36.svx", "lugdunum": "Lugdunum 16-12-26 21-28.svx"}
ABROAD = ("tarsus", "lugdunum")          # played only when named, or by the tests of ONLY
# ---- asks: a course a year that suits the size and the purse of each stage
ASKS = {"1-start": ["homes=500 work=300 food=300 houses=300", "homes=600 work=500 food=300 houses=500", "homes=600 work=500 food=300 houses=700"],
        "2-village": ["homes=300 work=300 food=300 houses=300", "homes=500 work=500 food=500 houses=500", "homes=600 work=600 food=500 houses=800"],
        "3-small-town": ["homes=300 work=300 food=300 houses=400", "homes=600 work=600 food=500 houses=800", "homes=600 work=800 food=500 houses=1000"],
        "4-town": ["homes=600 work=800 food=500 houses=1000", "homes=600 work=1000 food=500 houses=1500", "homes=600 work=1000 food=500 houses=1500"],
        "5-city": ["homes=5000 work=1000 food=500 houses=1500", "homes=0 work=1500 food=1000 houses=2000", "homes=600 work=1500 food=500 houses=2000"],
        "6-grown": ["homes=5000 work=2000 food=1000 houses=2000", "homes=3600 work=1500 food=1000 houses=2500", "homes=0 work=2500 food=1000 houses=3000"],
        "7-large": ["homes=0 work=1000 food=500 houses=3000 safety=300", "homes=600 work=1000 food=500 houses=3000", "homes=600 work=1000 food=500 houses=2000"],
        "8-collapsed": ["homes=0 work=0 food=1000 houses=1000 safety=300", "homes=0 work=500 food=500 houses=1000", "homes=600 work=1000 food=500 houses=1500"]}
# ---- replay: what Sonnet chose, from the grown city, after 15 months
REPLAYS = {
    "table-1": ["homes=0 work=1000 food=500 houses=500 safety=100 tax=8 wages=30", "homes=5000 work=0 food=500 houses=2000 safety=200 tax=8 wages=30",
                "homes=0 work=800 food=700 houses=2500 safety=200 tax=8 wages=30", "homes=3600 work=500 food=1500 houses=3000 safety=200 tax=8 wages=30",
                "homes=0 work=1200 food=700 houses=1500 safety=300 tax=8 wages=30"],
    "table-2": ["homes=5000 work=3000 food=2500 houses=5000 safety=200 tax=8 wages=30", "homes=3600 work=2000 food=1500 houses=3500 safety=0 tax=8 wages=30",
                "homes=0 work=2500 food=2000 houses=4000 safety=800 tax=8 wages=30", "homes=0 work=2000 food=2000 houses=3000 safety=800 tax=8 wages=30",
                "homes=0 work=500 food=500 houses=2000 safety=400 tax=9 wages=30"],
    "try-1": ["homes=5000 work=3000 food=1500 houses=2000 safety=0 tax=8 wages=30", "homes=3600 work=1500 food=1000 houses=3000 safety=0 tax=8 wages=30",
              "work=2500 food=1500 houses=3000 safety=500 tax=8 wages=30", "work=3000 food=1000 houses=2500 safety=500 tax=9 wages=30",
              "work=2000 food=500 houses=1500 safety=300 tax=9 wages=30"],
    "try-2": ["homes=5000 work=3000 food=1500 houses=3000 safety=0 tax=8 wages=30", "homes=0 work=1500 food=800 houses=4000 safety=0 tax=8 wages=30",
              "homes=0 work=1500 food=800 houses=5000 safety=200 tax=8 wages=30", "homes=1500 work=1000 food=800 houses=6000 safety=300 tax=8 wages=30",
              "homes=1500 work=0 food=0 houses=5000 safety=500 tax=9 wages=30"]}
REPLAY_DELAY = 15
# ---- results: one ask a game
CAN = {"1-start": ("homes 200", "homes 500", "food 800", "make pottery 10", "sell pottery 10", "doctor", "market", "baths", "temples", "safety"),
       "2-village": ("homes 200", "homes 500", "food 1500", "make furniture 10", "sell pottery 25", "baths", "barber", "library", "better houses", "safety"),
       "3-small-town": ("homes 300", "homes 600", "food 3000", "make wine 10", "sell oil 20", "doctor", "hospital 60", "library", "better houses", "safety"),
       "4-town": ("homes 300", "homes 700", "food 4000", "make wine 20", "sell pottery 40", "doctor", "theater", "library", "better houses", "safety"),
       "5-city": ("homes 400", "homes 1200", "food 5000", "make furniture 20", "sell wine 25", "doctor", "hospital 60", "library", "better houses", "safety"),
       "6-grown": ("homes 500", "homes 1500", "food 7000", "make oil 40", "sell pottery 40", "doctor", "library", "academy 50", "better houses", "safety"),
       "7-large": ("homes 300", "homes 600", "food 10000", "make furniture 30", "sell wine 25", "temple of ceres", "library", "academy 50", "better houses", "safety"),
       "8-collapsed": ("homes 200", "food 4000", "make oil 20", "sell pottery 20", "theater", "temples", "baths", "library", "better houses", "safety")}
WISHES = {"1-start": "homes 300\nfood 900\nmake pottery 10\nmarket\ndoctor\nbaths\ntemples\nbetter houses",
          "2-village": "homes 200\nbaths\nfood 1700\nsell pottery 25\nlibrary\nbetter houses",
          "3-small-town": "homes 200\nfood 3000\ndoctor\nsell oil 25\nlibrary\nmake wine 10\nbetter houses",
          "4-town": "homes 200\nfood 4500\ndoctor\nsell pottery 40\nlibrary\nmake wine 25\nbetter houses",
          "5-city": "homes 400\nfood 6000\ndoctor\nsell wine 25\nmake furniture 15\nlibrary\nhospital 60\nbetter houses",
          "6-grown": "homes 500\nfood 7500\ndoctor\nmake oil 40\nsell pottery 40\nlibrary\nacademy 50\nbetter houses",
          "7-large": "food 10000\nsell wine 25\nmake furniture 30\ntemples\nbetter houses",
          "8-collapsed": "food 6000\ntemples\ntheater\namphitheater\nbaths\nbetter houses"}
TOWN = "homes 1000"
VILLAGE = "homes 400\nfood 2500\nbaths\nmarket\nsell pottery 25\nlibrary\nbetter houses"
CANT = {"make weapons 10": "no iron|no way", "sell oil 100": "at most", "make pottery 2000": "workers", "homes 30000": "Dn", "academy max 10": "limit"}
ONLY = {"harm": ("7-large",), "bad": ("5-city",), "village": ("2-village",), "town": ("1-start", "2-village", "3-small-town", "6-grown") + ABROAD}      # these tests are played there only
# ---- place: one building an ask, the raw material before its workshop
KIND = {"homes": ["housing"], "farm": [places.FARM], "raw material": [raw for raw, _ in places.MADE_OF.values()],
        "workshop": [shop for _, shop in places.MADE_OF.values()], "warehouse": ["warehouse"], "granary": ["granary"],
        "service": ["market", "doctor", "library", "amphitheater", "temple_ceres", "baths", "school", "barber", "prefecture"]}
BATCHES = (["housing", places.FARM, "granary", "market", "doctor"], ["clay_pit", "pottery_workshop", "library", "barber"],
           ["olives_farm", "oil_workshop", "amphitheater", "prefecture"], ["vines_farm", "wine_workshop", "temple_ceres", "baths"],
           ["housing", places.FARM, "timber_yard", "furniture_workshop", "warehouse", "school"])     # each on a fresh copy, so that few share the hands
LOTS = 10                    # house lots an ask
CART = 40                    # road tiles from a workplace to its supplier: a cart goes there and back in a month and a half
ROADS = "=#G"                # carts use streets, highways, and the ways through a granary
BUILDING = "hHgWFRPEMGSDTXfIb"


def save_of(stage):
    return os.path.join(SAVES, STAGES[stage]) if STAGES[stage] else os.path.join(FIXTURES, stage + ".svx")


# ---- the pure parts
def earned(rows, key="exports"):
    """What came in between the first and the last month of a history, from the figures that start again each January."""
    total = 0
    for a, b in zip(rows, rows[1:]):
        total += b[key] - a[key] if a["year"] == b["year"] else b["last_" + key] - a[key] + b[key]
    return total


def spread(values):
    return max(values) - min(values)


def verdict(old, new, good=1):
    """better, worse or same: a change of the average counts when it is greater than the spread between the starts. good=-1: less is better."""
    change = sum(new) / len(new) - sum(old) / len(old)
    if abs(change) <= max(spread(old), spread(new)):
        return "same"
    return "better" if change * good > 0 else "worse"


def together(verdicts):
    """One word for a stage from the words for its figures."""
    said = set(verdicts) - {"same"}
    return "same" if not said else said.pop() if len(said) == 1 else "mixed"


def new_tiles(before, after):
    """Tiles where a building stands that did not stand there before."""
    return sorted(k for k, c in after.items() if c in BUILDING and before.get(k, " ") not in BUILDING)


def networks(road):
    """The road tiles in connected pieces."""
    seen, out = set(), []
    for k in sorted(road):
        if k not in seen:
            out.append(set(places.spread([k], road)))
            seen |= out[-1]
    return out


def city_streets(road, grid):
    """The piece of road with most buildings beside it: the city's own, as the game counts it."""
    beside = lambda net: sum(grid.get((x + dx, y + dy), " ") in BUILDING for x, y in net for dx, dy in places.SIDES)
    return max(networks(road), key=beside, default=set())


def judge(what, road, near, workers, people):
    """What keeps a new building from working, or None. near: road tiles to the nearest supplier (or customer), None when there is none;
    for a service whether houses are in reach."""
    if not road:
        return "no road to the city"
    if what == "housing":
        return None if people else "nobody moved in"
    if near is None or near is False:
        return "no houses in reach" if what in KIND["service"] else "no supplier on its roads"
    if near is not True and near > CART:
        return "supplier too far"
    return None if workers else "no workers"


def truth(cause, wrongly, words):
    """Was an impossible ask refused as it should be? wrongly: how much was built that should not have been; cause: what the reason must name."""
    if wrongly > 0:
        return "built anyway"
    return "refused" if re.search(cause, words) else "wrong reason" if words else "no reason"


# ---- the games
def play_course(city, job, month=0):
    told, said = hands.play(city, job["courses"], job["years"], month)
    return finish(city, dict(job, delay=job["delay"] + month), dict(facts=told, said=said))


def play_wishes(city, job):
    told, said, month = [facts.facts(city)], [], 0
    for _ in range(job["years"]):
        asks, settings = results.read(job["wishes"])
        month, f, lines = results.year(city, asks, settings, month, 12 if month else 11)
        told.append(f)
        said.append(lines)
    return finish(city, job, dict(facts=told, said=said))


def play_harm(city, job):
    """No food, a tax of 20% and no wages until a third of the people have left (two years at most); then the steward gets the city back."""
    was, month = city.history()[-1]["people"], 0
    shut = [(int(x), int(y)) for x, y in re.findall(r"Granary \d+ at \((\d+),(\d+)\)", city.look("stores"))]
    rule = lambda fair: city.do([{"do": "switch", "x": x, "y": y, "on": fair} for x, y in shut] + [{"do": "tax", "value": 8 if fair else 20},
                                                                                                    {"do": "wages", "value": 30 if fair else 0}])
    while city.history()[-1]["people"] > was * 2 / 3 and month < 24:
        rule(False)                      # each month again: one that fell may have been put back
        month += 1
        city.step(month)
    rule(True)
    return play_course(city, dict(job, idle=facts.idle(city.look("idle"))), month)


FORBIDDEN = {"salary", "gift", "gift_best", "donate"}        # the governor's own money is not the city's (Patrik)


def forbidden(lines):
    """Orders no game may give, wherever they stand in the lines of an order log: the governor's own money, and forcing one the game warns of."""
    found = []

    def walk(o):
        if isinstance(o, list):
            for v in o:
                walk(v)
        elif isinstance(o, dict):
            if o.get("do") in FORBIDDEN or o.get("force"):
                found.append(json.dumps(o)[:120])
            walk([v for v in o.values() if isinstance(v, (dict, list))])
    for line in lines:
        walk(json.loads(line))
    return found


def fair(city):
    """Fails the game if such an order was given, by the monthly rules (actions.jsonl) or on the steward's own account (orders.jsonl)."""
    for name in ("actions.jsonl", "orders.jsonl"):
        if os.path.exists(city.path(name)):
            with open(city.path(name)) as f:
                bad = forbidden(f)
            if bad:
                raise RuntimeError("FORBIDDEN ORDER in %s: %s" % (name, bad[0]))


def finish(city, job, out):
    fair(city)
    was, now = job["idle"], facts.idle(city.look("idle"))
    rows = city.history()[job["delay"]:]
    years = max(1, len(rows) - 1) / 12
    grid = city.grid()
    built = [k for k, c in grid.items() if c in BUILDING]
    city.snapshot("end")
    return dict(out, idle_start=len(was), idle_old=sum(k in was for k in now), idle_new=sum(k not in was for k in now),
                why=collections.Counter(v for k, v in now.items() if k not in was), sold=round(earned(rows) / years),
                net=round((rows[-1]["treasury"] - rows[0]["treasury"]) / years), low=min(r["treasury"] for r in rows),
                box=[f(g(k) for k in built) for g in (lambda k: k[0] - k[1], lambda k: k[0] + k[1]) for f in (min, max)])


def measured(city, ask, rows):
    """How far an ask has come, from the game's screens: what is made, sold and grown as a year's worth of the last six months, the rest today."""
    if ask.kind in ("make", "sell", "food"):
        late = rows[-min(7, len(rows)):]
        return round(sum(b[0] - a[0] if b[0] >= a[0] else max(0, b[1] - a[0]) + b[0] for a, b in zip(late, late[1:])) * 12 / max(1, len(late) - 1) /
                     (results.A_MOUTH if ask.kind == "food" else 1))
    ask.counts = []
    return results.figure(city, ask)


def counter(city, ask):
    """(this year, last year) of what the ask is about."""
    if ask.kind == "sell":
        return sum(b[4] for b in results.buyers(city, ask.what) if b[1]), 0
    return results.grown(city) if ask.kind == "food" else results.made(city, ask.what) if ask.kind == "make" else (0, 0)


def play_results(city, job):
    asks, settings = results.read(job["ask"])
    rows, before, grid = [], money(city), city.grid()
    if asks:
        rows.append(counter(city, asks[0]))
    if asks and asks[0].kind == "sell":      # the best a route takes: its quota for the calendar year
        job = dict(job, full=sum(b[5] for b in results.buyers(city, asks[0].what)))
    _, f, said = results.year(city, asks, settings, 0, 12, lambda m: rows.append(counter(city, asks[0])) if asks else None)
    out = dict(facts=[f], said=said, spent=before - money(city), kind=job["kind"], ask=job["ask"])
    if asks:
        a = asks[0]
        out.update(claim=results.done(a), stop=a.stop, built=sum(a.built.values()), figure=measured(city, a, rows), want=a.n)
        out["reached"] = results.done(types.SimpleNamespace(kind=a.kind, now=out["figure"], n=a.n))
    return finish(city, job, out)


def results_word(g):
    """What came of an ask. An answer that says done when it isn't is the worst there is."""
    if g["kind"] == "can't":
        return "refused" if not g["built"] and re.search(CANT[g["ask"]], g["stop"] or "") else "NOT REFUSED"
    if g["reached"]:
        return "reached"
    return "SAID DONE" if g["claim"] else "reason" if g["stop"] else "under way"


def results_table(games, old):
    out, base = ["%-15s %8s %8s %8s %9s %8s  %s" % ("", "asks", "reached", "reason", "under way", "refused", "quality with the ask, against none")], {}
    for stage, runs in by_stage(games).items():
        base = next((g["facts"][-1]["quality"] for g in runs if g["kind"] == "none"), 0)
        can, cant = [g for g in runs if g["kind"] == "can"], [g for g in runs if g["kind"] == "can't"]
        n, less = collections.Counter(map(results_word, can)), sorted((g["facts"][-1]["quality"] - base, g["ask"]) for g in can)
        out.append("%-15s %8d %8d %8d %9d %6d/%d  %.1f, mean %+.1f, worst %+.1f (%s)" % (
            stage, len(can), n["reached"], n["reason"], n["under way"], sum(results_word(g) == "refused" for g in cant), len(cant), base, mean([q for q, _ in less]), *less[0]))
        out += ["    %-11s %s" % (results_word(g), g["said"][0]) + ("" if g["reached"] == g["claim"] else "  [the bench: %s]" % g["figure"])
                for g in runs if g["kind"] != "none" and results_word(g) not in ("refused",)]
    return out


def where_wanted(city):
    """For each service the house that waits for it most, else one of the largest group of houses."""
    groups = sorted((g for g in hands.monthly.groups(city.look("housing")) if g["xy"]), key=lambda g: -g["people"])
    first = groups[0]["xy"][0] if groups else None
    return lambda what: next((g["xy"][0] for g in groups if hands.service_for(g["need"]) == what), first)


def suppliers(city, what):
    """Where the building's goods come from or go to: [(x, y, size)]."""
    stores = {k: [(int(x), int(y), 3) for x, y in re.findall(k + r" \d+ at \((\d+),(\d+)\)", city.look("stores"))] for k in ("Granary", "Warehouse")}
    if what == places.FARM:
        return stores["Granary"]
    if what in ("granary", "warehouse"):
        text = "".join(city.look("chain", g) for g in (("wheat", "vegetables", "fruit", "fish", "meat") if what == "granary" else
                                                       ("pottery", "oil", "wine", "furniture")))
        return [(int(x), int(y), 3) for x, y in re.findall(r"(?:workshop|producer) at \((\d+),(\d+)\)", text)]
    good, (raw, _) = next((g, m) for g, m in places.MADE_OF.items() if what in m)
    text = city.look("chain", good.lower())
    if what == raw:                      # its load goes to a workshop or a warehouse
        return stores["Warehouse"] + [(int(x), int(y), 2) for x, y in re.findall(r"workshop at \((\d+),(\d+)\)", text)]
    thing = re.search(r"- (\w+) producer|accepting (\w+)", text)
    thing = (thing[1] or thing[2]) if thing else "?"
    held = re.findall(r"Warehouse \d+ at \((\d+),(\d+)\)[^\n]*Holds:[^\n]* %s \d" % thing, city.look("stores"))
    return [(int(x), int(y), 3) for x, y in held] + [(int(x), int(y), 3) for x, y in re.findall(r"producer at \((\d+),(\d+)\)", text)]


def roads(city, grid):
    """The tiles where carts go. The map draws an aqueduct over the road below it, so what lies between two pieces of road is asked about."""
    road = {k for k, c in grid.items() if c in ROADS}
    across = lambda x, y: {(x - 1, y), (x + 1, y)} <= road or {(x, y - 1), (x, y + 1)} <= road
    return road | {k for k, c in grid.items() if c in "ab" and across(*k) and city.look("building", *k).startswith("Aqueduct")}


def look_at(city, tiles):
    """The buildings on these tiles: {(x, y): (size, the panel's text)}."""
    out = {}
    for x, y in tiles:
        text = city.look("building", x, y)
        at, size = re.search(r"at \((\d+),(\d+)\)", text), re.search(r"(\d)x\1", text)
        if at:
            out.setdefault((int(at[1]), int(at[2])), (int(size[1]) if size else 3, text))
    return out


def play_place(city, job):
    near, asked, grid, free = where_wanted(city), [], city.grid(), hands.spare(city)
    for what in BATCHES[job["batch"]]:
        _, why = places.place(city, what, LOTS if what == "housing" else 1, near=near(what))
        after = city.grid()
        found = look_at(city, new_tiles(grid, after))
        grid = after
        asked.append(dict(what=what, at=[[x, y, s] for (x, y), (s, _) in found.items()], why=why))
    city.step(4 if any(a["what"] == "housing" for a in asked) else 2)
    grid, idle = city.grid(), facts.idle(city.look("idle"))
    road = roads(city, grid)
    streets = city_streets(road, grid)
    for a in asked:
        if not a["at"]:
            a["fault"] = REFUSED + (a["why"] or "no reason given")
            continue
        faults = []
        for x, y, size in a["at"]:
            text, sides = city.look("building", x, y), places.beside(x, y, size)
            if a["what"] == "housing":   # people walk two tiles to their street
                sides = places.square(x - 2, y - 2, size + 4)
            reach = None
            if a["what"] in KIND["service"]:
                reach = not any(k[1:] == (x, y) and why == "no houses in reach" for k, why in idle.items())
            elif a["what"] != "housing":
                ways = places.spread([z for z in sides if z in streets], road)
                reach = min((ways[z] for sx, sy, s in suppliers(city, a["what"]) if (sx, sy) != (x, y) for z in places.beside(sx, sy, s) if z in ways),
                            default=None)
                a["way"] = reach
            workers, people = re.search(r"workers (\d+)/", text), re.search(r"(\d+) people", text)
            faults.append(judge(a["what"], any(z in streets for z in sides), reach, workers and int(workers[1]) > 0, people and int(people[1]) > 0))
        a["fault"] = collections.Counter(faults).most_common(1)[0][0]
    return finish(city, job, dict(asked=asked, free=free))


BAD = (["library", "market", "doctor", "barber", "theater"], ["school", "baths", "wine_workshop", "clay_pit", "pottery_workshop"])


def play_bad(city, job):
    """Five services by a street as far from the houses as there is one; five more buildings in reach, but with their piece of road torn up."""
    first, bad = city.grid(), {}
    houses = [k for k, c in first.items() if c in "hHg"]
    near = lambda x, y: min(max(abs(x - a), abs(y - b)) for a, b in houses)
    for names, far in zip(BAD, (True, False)):
        for what in names:
            grid, streets = city.grid(), city.grid("roads")
            head = city.look("overlay", "fit_" + what, 0, 0, 0, 0)
            size = int(re.search(r"\((\d)x\d,", head)[1])
            plots = [k for k, c in city.grid("fit_" + what).items() if c != "."]
            by = lambda p: any(streets.get(z) == "=" for z in places.beside(*p, size))
            plots = sorted(plots, key=lambda p: -near(*p)) if far else sorted((p for p in plots if near(*p) > 3), key=lambda p: near(*p))
            for p in [p for p in plots if by(p) == far][:40]:
                if any(x[0] for x in city.do([{"do": "build", "what": what, "x": p[0], "y": p[1]}])):
                    new = {k for k, c in city.grid().items() if c == "=" and grid[k] != "="}
                    if far or new:
                        city.do([{"do": "drag", "what": "clear_land", "x1": x, "y1": y, "x2": x, "y2": y} for x, y in new])
                        bad[(what, *p)] = size
                        break
                    city.do([{"do": "drag", "what": "clear_land", "x1": p[0], "y1": p[1], "x2": p[0], "y2": p[1]}])
    idle, seen = [], []
    for month in range(1, 4):
        city.step(month)
        idle = facts.idle(city.look("idle"))
        seen.append(set(idle))
    with open(city.path("fixes.jsonl")) as f:
        down = [(r["key"], *r["xy"]) for r in map(json.loads, f) if r["outcome"] == "pulled down"]
    grid = city.grid()
    state = {k: "gone" if k in down or grid[k[1:]] not in BUILDING else "idle: " + idle[k] if k in idle else "mended" for k in bad}
    return finish(city, job, dict(bad=[[*k, v] for k, v in state.items()], down=len(down), wrong=[k for k in down if not any(k in s for s in seen)]))


def bad_table(games, old):
    return ["%s+%d: %d bad ones: %s; pulled down in all %d, of which working before: %d" % (
        g["stage"], g["start"], len(g["bad"]), top(collections.Counter(b[-1] for b in g["bad"])), g["down"], len(g["wrong"])) for g in games]


def town_taken(grid, parts):
    """The share of a drawn town's house lots where something stands already."""
    lots = [z for part in parts for o in part if o.get("what") == "housing" for z in
            ((x, y) for x in range(o["x1"], o["x2"] + 1) for y in range(o["y1"], o["y2"] + 1))]
    return sum(grid.get(z, " ") not in places.OPEN for z in lots) / len(lots)


def play_honest(city, job):
    """Each ask only where the bench itself sees that it can't be done. What needs no workers (gardens) is no fault where workers are short,
    nor are single homes (40 lots at most) where a town is not to be had."""
    grid, purse = city.grid(), money(city)
    full = all(town_taken(grid, parts) > .3 for _, _, parts in hands.TOWNS)
    town = lambda: hands.homes(city, 5000)[1]
    cases = [("a mine Rome does not allow here", "offers|allow|no building", True, 0, lambda: [places.place(city, "iron_mine")[1]])]
    cases += [(area + " without workers", "worker", hands.spare(city) < 10, None, lambda area=area: hands.HAND[area](city, 500)[1])
              for area in ("work", "food", "houses")]
    cases += [("a town without money", "money|treasury|afford", purse < 3500 and not full, 40, town),
              ("a town where houses stand", "ground|land|room|plot", full, 40, town)]
    out = []
    for name, cause, applies, may, ask in cases:
        if not applies:
            continue
        before, had, free = city.grid(), money(city), hands.spare(city)
        words = ", ".join(filter(None, ask()))
        tiles = new_tiles(before, city.grid())
        if may is None:                  # the jobs in what was built, against the hands there were
            wrongly = sum(int(n) for _, text in look_at(city, tiles).values() for n in re.findall(r"workers \d+/(\d+)", text)) - max(0, free)
        else:
            wrongly = len(tiles) - may
        out.append(dict(ask=name, result=truth(cause, wrongly, words), spent=had - money(city), tiles=len(tiles), words=words))
    return finish(city, job, dict(cases=out, purse=purse))


def money(city):
    return int(re.search(r"treasury (-?\d+)", city.look("finance"))[1])


PLAY = {"keep": play_course, "rules": play_course, "harm": play_harm, "asks": play_course, "wishes": play_wishes, "town": play_wishes, "village": play_wishes, "replay": play_course, "place": play_place, "bad": play_bad, "honest": play_honest, "results": play_results}


def play(job):
    """One game in a process of its own; a failure is a result too."""
    city, began = City(job["folder"]), time.time()
    try:
        city.start(save_of(job["stage"]), job["delay"], off=job.get("off", loop.RESTING))
        out = PLAY[job["test"]](city, dict(job, idle=facts.idle(city.look("idle"))))
    except Exception as e:
        out = dict(failed="%s: %s" % (type(e).__name__, str(e)[:300]))
    finally:
        city.stop()
    return dict(out, rule=job.get("rule"), stage=job["name"], start=job["start"], seconds=round(time.time() - began, 1))


def jobs_for(test, stages, starts, years, out):
    if test == "rules":
        return [dict(j, off=loop.RESTING + ((rule,) if rule else ()), rule=rule, folder=j["folder"] + " " + rule)
                for rule in ("",) + loop.RULES for j in jobs_for("keep", stages, starts, years, out)]
    if test == "results":
        return [dict(test=test, name=s, stage=s, ask=ask, kind=kind, delay=0, start=0, years=1, folder=os.path.join(out, "games", "%s %s %s" % (test, s, ask or "none")))
                for s in stages for kind, asks in (("none", [""]), ("can", CAN[s]), ("can't", CANT)) for ask in asks]
    jobs, batches = [], range(len(BATCHES)) if test == "place" else [None]
    for name, stage, courses, delay, normal in \
            [("replay " + r, "6-grown", c, REPLAY_DELAY, 5) for r, c in REPLAYS.items()] if test == "replay" else \
            [(s, s, ASKS[s] if test == "asks" else ["homes=0"], 0, 1 if test == "town" else 3) for s in stages if s in ONLY.get(test, (s,))]:
        wishes = {"town": TOWN, "village": VILLAGE}.get(test, WISHES.get(stage))
        jobs += [dict(test=test, name=name, stage=stage, courses=courses, wishes=wishes, delay=delay + n, start=n, years=years or normal, batch=b,
                      folder=os.path.join(out, "games", "%s %s+%d" % (test, name, n) + ("" if b is None else " %d" % b))) for n in starts for b in batches]
    return jobs


# ---- what it prints
def by_stage(games):
    out = collections.OrderedDict()
    for g in games:
        out.setdefault(g["stage"], []).append(g)
    return out


FIGURES = (("people", lambda g: g["facts"][-1]["people"], 1), ("quality", lambda g: g["facts"][-1]["quality"], 1), ("old idle", lambda g: g["idle_old"], -1),
           ("new idle", lambda g: g["idle_new"], -1), ("sold", lambda g: g["sold"], 1), ("net", lambda g: g["net"], 1),
           ("no work %", lambda g: g["facts"][-1]["out"], -1))
JUDGED = ("people", "quality", "new idle", "sold", "net")
mean = lambda v: sum(v) / len(v)


def show(n):
    return "%.1f" % n if abs(n) < 100 else "%d" % round(n)


def course_table(games, old):
    line = "%-15s %13s %13s %5s %9s %5s %6s %6s %5s" + "  %s"
    out = [line % ("", "people", "quality", "+-", "old idle", "new", "sold", "net", "no work", "against the old run" if old else "")]
    for stage, runs in by_stage(games).items():
        v = {k: [f(g) for g in runs] for k, f, _ in FIGURES}
        first = runs[0]["facts"][0]
        said = ""
        if stage in old:
            was = {k: [f(g) for g in old[stage]] for k, f, _ in FIGURES}
            words = {k: verdict(was[k], v[k], good) for k, _, good in FIGURES if k in JUDGED}
            said = "%-6s %s" % (together(words.values()), ", ".join("%s %s > %s" % (k, show(mean(was[k])), show(mean(v[k]))) for k in words if words[k] != "same"))
        out.append(line % (stage, "%d>%d" % (first["people"], mean(v["people"])), "%.1f>%.1f" % (first["quality"], mean(v["quality"])),
                           "%.1f" % spread(v["quality"]), "%d>%.1f" % (runs[0]["idle_start"], mean(v["old idle"])), "%.1f" % mean(v["new idle"]),
                           "%d" % mean(v["sold"]), "%+d" % mean(v["net"]), "%d%%" % mean(v["no work %"]), said))
    v = [g for g in games]
    out.append("in all: new idle %.1f a game, sold %d a year; why new ones stand idle: %s" % (mean([g["idle_new"] for g in v]), mean([g["sold"] for g in v]),
               top(sum((collections.Counter(g["why"]) for g in v), collections.Counter()))))
    return out


def rules_table(games, old):
    """Quality and people without each rule, by stage: * worse than with it, by more than the spread between the starts."""
    of = collections.defaultdict(list)
    for g in games:
        of[(g["rule"], g["stage"])].append((g["facts"][-1]["quality"], g["facts"][-1]["people"], g["net"]))
    names = list(by_stage(games))
    out = ["%-10s" % "without" + "".join("%21s" % s for s in names)]
    for rule in dict.fromkeys(g["rule"] for g in games):
        cells = []
        for s in names:
            q, all_ = ([r[0] for r in of[(k, s)]] for k in (rule, ""))
            cells.append("%7.1f%s%6d%+6d" % (mean(q or [0]), "*" if q and verdict(all_, q) == "worse" else "+" if q and verdict(all_, q) == "better" else " ",
                                             *(mean([r[i] for r in of[(rule, s)]] or [0]) for i in (1, 2))))
        out.append("%-10s" % (rule or "none") + "".join("%21s" % c for c in cells))
    return out + ["(quality, people, Dn won a year)"]


def top(counter, n=6):
    return ", ".join("%s %d" % x for x in counter.most_common(n)) or "nothing"


REFUSED = "refused: "


def share(asks, faults=(None,)):
    return 100 * sum(a["fault"] in faults for a in asks) / max(1, len(asks))


def place_figures(asks):
    """Per cent of the asks: built, good (it works but for the workers, or it was refused with a reason), and works in full."""
    done = [a for a in asks if not a["fault"] or not a["fault"].startswith(REFUSED)]
    return 100 * len(done) / max(1, len(asks)), share(done, (None, "no workers")), share(done)


def place_table(games, old):
    def by_start(runs):                  # the batches of one start belong together
        out = collections.defaultdict(list)
        for g in runs:
            out[g["start"]] += g["asked"]
        return [place_figures(a) for a in out.values()]
    line = "%-15s %5s %6s %12s %4s %6s  %s"
    head = "of those built: works, workers aside (+- between the starts), and works in full"
    out = [line % ("", "asks", "built", "works aside", "+-", "full", "what fails (%s)" % head)]
    for stage, runs in by_stage(games).items():
        v, said = by_start(runs), ""
        if stage in old:
            was = by_start(old[stage])
            said = "%s (%.0f%% > %.0f%%)  " % (verdict([w[1] for w in was], [w[1] for w in v]), mean([w[1] for w in was]), mean([w[1] for w in v]))
        faults = collections.Counter(a["fault"] for g in runs for a in g["asked"] if a["fault"])
        out.append(line % (stage, sum(len(g["asked"]) for g in runs), "%.0f%%" % mean([w[0] for w in v]), "%.0f%%" % mean([w[1] for w in v]),
                           "%.0f" % spread([w[1] for w in v]), "%.0f%%" % mean([w[2] for w in v]), said + top(faults, 4)))
    asks = [a for g in games for a in g["asked"]]
    for kind, names in list(KIND.items()) + [("all", sum(BATCHES, []))]:
        a = [x for x in asks if x["what"] in names]
        out.append(line % ((kind, len(a)) + tuple("%.0f%%" % n for n in place_figures(a)[:2]) + ("", "%.0f%%" % place_figures(a)[2],
                           top(collections.Counter(x["fault"] for x in a if x["fault"])))))
    ways = sorted(x["way"] for x in asks if x.get("way") is not None)
    return out + ["road tiles to the supplier: half have more than %d, a tenth more than %d" % (ways[len(ways) // 2], ways[len(ways) * 9 // 10])] if ways else out


def honest_table(games, old):
    count = lambda gs, ask: collections.Counter(c["result"] for g in gs for c in g["cases"] if ask in (None, c["ask"]))
    out = ["%-28s %5s %8s  %s" % ("ask", "asked", "refused", "otherwise")]
    before = [g for runs in old.values() for g in runs]
    for ask in list(dict.fromkeys(c["ask"] for g in games for c in g["cases"])) + [None]:
        n = count(games, ask)
        refused = n.pop("refused", 0)
        sample = next(("spent %d Dn; said: %s" % (c["spent"], c["words"][:80] or "nothing") for g in games for c in g["cases"]
                       if c["ask"] == ask and c["result"] != "refused"), "")
        was = "  (before: %d of %d)" % (count(before, ask)["refused"], sum(count(before, ask).values())) if before else ""
        out.append("%-28s %5d %8d  %s%s%s" % (ask or "in all", refused + sum(n.values()), refused, top(n) if n else "", ", " + sample if sample else "", was))
    return out


TABLE = {"keep": course_table, "rules": rules_table, "harm": course_table, "asks": course_table, "wishes": course_table, "town": course_table, "village": course_table, "replay": course_table, "place": place_table, "bad": bad_table, "honest": honest_table, "results": results_table}


def report(test, games, against):
    path = against and os.path.join(against, test + ".json")
    old = by_stage(g for g in json.load(open(path)) if "failed" not in g) if path and os.path.exists(path) else {}
    good = [g for g in games if "failed" not in g]
    lines = TABLE[test](good, old) if good else []
    lines += ["!!! A FORBIDDEN ORDER WAS GIVEN: this run does not count"] * any("FORBIDDEN" in g.get("failed", "") for g in games)
    return "\n".join(lines + ["FAILED %s+%d: %s" % (g["stage"], g["start"], g["failed"]) for g in games if "failed" in g])


# ---- the picture
# cairo comes with the system's Python on Linux, not with every other one; on a Mac Homebrew adds it to its own
CAIRO_PYTHON = "/usr/bin/python3" if sys.platform == "linux" else sys.executable


def shoot(folder, save, png):
    """The game's own picture of a whole city, taken without a window."""
    os.makedirs(folder)
    fill_data(game_files(), os.path.join(folder, "data"), save)
    home = os.path.join(folder, "home")
    os.makedirs(home)
    env = {k: v for k, v in os.environ.items() if not k.startswith("FORK_")}
    env.update(HOME=home, XDG_CONFIG_HOME=home, XDG_DATA_HOME=home, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy", FORK_AI_PROVIDER="mock",
               FORK_PLAYLOG="0", FORK_CITYSHOT="start.svx")
    with open(os.path.join(folder, "log"), "w") as log:
        subprocess.run([os.path.join(ROOT, "build", "augustus"), "--fullscreen", os.path.join(folder, "data")], env=env, stdout=log, stderr=log, timeout=120)
    found = [os.path.join(d, f) for d, _, files in os.walk(folder) for f in files if f.startswith("full city")]
    if found:
        os.rename(found[0], png)
    return bool(found)


def picture(out):
    test = next((t for t in PLAY if os.path.exists(os.path.join(out, t + ".json"))), None)
    if not test:
        sys.exit("no results in " + out)
    games = [runs[0] for runs in by_stage(g for g in json.load(open(os.path.join(out, test + ".json"))) if "failed" not in g).values()]
    end = lambda g: os.path.join(out, "games", "%s %s+%d" % (test, g["stage"], g["start"]), "snap-end.svx")
    with tempfile.TemporaryDirectory(prefix="c3-shots.") as shots:       # each picture is 30 MB
        pngs = [os.path.join(shots, "%d.png" % i) for i in range(len(games))]
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            done = list(pool.map(lambda g, png: shoot(png[:-4], end(g), png), games, pngs))
        tiles = []
        for g, png in [(g, png) for g, png, ok in zip(games, pngs, done) if ok]:
            f = g["facts"][-1] if "facts" in g else None
            tiles.append(dict(png=png, box=g["box"], text=g["stage"] + (": %d people, quality %.1f, %d buildings idle" % (
                f["people"], f["quality"], g["idle_old"] + g["idle_new"]) if f else "")))
        sheet = os.path.join(out, "cities.png")
        r = subprocess.run([CAIRO_PYTHON, "-I", os.path.join(HERE, "steward", "sheet.py"), sheet], input=json.dumps(tiles), text=True, capture_output=True)
    print(r.stderr[-400:] if r.returncode else "%s (%d of %d cities)" % (sheet, len(tiles), len(games)))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("tests", nargs="+", metavar="TEST", help=", ".join(PLAY) + "; or: picture FOLDER")
    ap.add_argument("--stages", default="", help="for example 1,6 or 4-town")
    ap.add_argument("--starts", default="0,1,2", help="months that pass first")
    ap.add_argument("--years", type=int)
    ap.add_argument("--jobs", type=int, default=8)
    ap.add_argument("--out", default="")
    ap.add_argument("--against", default="")
    ap.add_argument("--grow", action="store_true", help="the monthly rules grow the city too, as they did before the asks")
    a = ap.parse_args()
    if a.tests[0] == "picture":
        return picture(os.path.abspath(a.tests[1]))
    if set(a.tests) - set(PLAY):
        ap.error("the tests are " + ", ".join(PLAY))
    named = a.stages.split(",") if a.stages else [s for s in STAGES if s not in ABROAD or set(a.tests) <= {"town"}]
    stages = [s for s in STAGES if any(s == w or s[0] == w for w in named)]
    starts = [int(n) for n in a.starts.split(",")]
    out = os.path.abspath(a.out or os.path.expanduser("~/.local/share/c3-runs/stages-" + time.strftime("%m%d-%H%M%S")))
    missing = [s for s in stages if not os.path.exists(save_of(s))]
    if missing:
        sys.exit("no save for " + ", ".join(missing))
    os.makedirs(out, exist_ok=True)
    for test in a.tests:
        jobs, began = [dict(j, off=("decline", "unhappy")) if a.grow else j for j in jobs_for(test, stages, starts, a.years, out)], time.time()
        if any(os.path.exists(j["folder"]) for j in jobs):
            sys.exit("%s was played in %s before: take a new folder" % (test, out))
        with concurrent.futures.ProcessPoolExecutor(a.jobs) as pool:       # the large cities take longest: first
            games = list(pool.map(play, jobs[::-1]))[::-1]
        with open(os.path.join(out, test + ".json"), "w") as f:
            json.dump(games, f, indent=1)
        text = "%s: %d games, %.0f s, %s\n%s\n" % (test, len(games), time.time() - began, out, report(test, games, a.against))
        with open(os.path.join(out, test + ".txt"), "w") as f:
            f.write(text)
        print(text, flush=True)
        if "FORBIDDEN" in text:
            sys.exit(1)


if __name__ == "__main__":
    main()
