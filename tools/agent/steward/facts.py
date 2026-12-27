"""The city in figures: its houses, trade and goods, the year's facts and the table the governor reads."""
import collections, json, re
KINDS = ("small tent,large tent,small shack,large shack,small hovel,large hovel,small casa,large casa,small insula,medium insula,large insula,"
         "grand insula,small villa,medium villa,large villa,grand villa,small palace,medium palace,large palace,luxury palace").split(",")
WAITS = (("desirab", "surroundings"), ("entertain", "entertainment"), ("food", "food"), ("oil|pottery|furniture|wine", "goods"),
         ("school|library|academy|education", "schools"), ("god|relig|temple", "temples"),
         ("bath|barber|doctor|clinic|hospital|health", "baths and doctors"), ("water|fountain", "water"))
FOODS = ("wheat", "vegetables", "fish", "meat", "fruit")
House = collections.namedtuple("House", "x y size people level text")


def level(text):
    kind = text.strip().lower().replace("insulae", "insula").split(" at ")[0]
    return KINDS.index(kind) if kind in KINDS else -1


def houses(city, grid=None):
    grid, seen, out = grid or city.grid(), set(), []
    for (x, y), letter in sorted(grid.items()):
        if letter not in "hHg" or (x, y) in seen:
            continue
        text = city.look("building", x, y)
        at, size = re.search(r"at \((\d+),(\d+)\)", text), re.search(r"(\d)x\1", text)
        hx, hy = (int(at[1]), int(at[2])) if at else (x, y)
        if (hx, hy) in seen:
            continue
        n = int(size[1]) if size else 1
        seen |= {(hx + a, hy + b) for a in range(n) for b in range(n) if grid.get((hx + a, hy + b)) in ("h", "H", "g")} | {(x, y)}
        people = re.search(r"(\d+) (?:people|of \d+ people|occupants)", text)
        out.append(House(hx, hy, n, int(people[1]) if people else 0, level(text), text))
    return out


def spare_workers(labour):
    """People without work, less the places that stand empty: the steward builds nothing the city can't staff."""
    return int(re.search(r"(\d+) unemployed", labour)[1]) - sum(int(a) - int(b) for a, b in re.findall(r"need (\d+)\D+have (\d+)", labour))


def routes(text):
    """What the open routes buy: good -> [sold this year, quota, price]."""
    price, out = {a: int(b) for a, b in re.findall(r"(\w+) \d+/(\d+);?", text.split("Prices")[-1])}, {}
    for line in text.splitlines():
        if ": open." in line and "Buys:" in line:
            for good, sold, quota in re.findall(r"(\w+) (\d+)/(\d+)", line.split("Buys:")[1]):
                r = out.setdefault(good, [0, 0, price.get(good, 0)])
                r[0] += int(sold)
                r[1] += int(quota)
    return out


def chains(text):
    out = {}
    for line in text.splitlines():
        m = re.match(r"- (\w+): raw \w+ \((\d+) producers, (\d+) in warehouses(.*?)\); (\d+) workshops \((\d+) idle.*?(\d+) in warehouses", line)
        if m:
            out[m[1]] = dict(raw=int(m[2]), rawstock=int(m[3]), none="land has none" in m[4], shops=int(m[5]), idle=int(m[6]), stock=int(m[7]))
    return out


def idle(text):
    """The game's screen of buildings that do nothing: {(name, x, y): why}."""
    return {(m[1], int(m[2]), int(m[3])): m[4] for m in re.finditer(r"^- (.+) at \((\d+),(\d+)\): (.*)$", text, re.M)}


def facts(city):
    now, hs, labour, buys = city.history()[-1], houses(city), city.look("labour"), routes(city.look("routes"))
    year = re.search(r"Last year: (.*?); net ([+-]?\d+)", city.look("finance"))
    paid = lambda k: int((re.search(k + r" (-?\d+)", year[1]) or [0, 0])[1]) if year else 0
    grown = [re.search(r"made (\d+) this year, (\d+) last", city.look("chain", f).split("\n")[0]) for f in FOODS]
    waits = collections.Counter()
    for h in hs:
        need = h.text.split("\n")[0].split(". ", 1)[-1].lower()
        waits[next((n for r, n in WAITS if re.search(r, need)), "other")] += h.people
    people = sum(h.people for h in hs)
    mean = sum(h.people * h.level for h in hs) / max(1, people)
    return dict(people=people, level=round(mean, 2), quality=round(people * mean / 1000, 1), jobs=sum(int(a) for a in re.findall(r"need (\d+)", labour)),
                hands=sum(int(a) for a in re.findall(r"have (\d+)", labour)) + int(re.search(r"(\d+) unemployed", labour)[1]),
                out=int(re.search(r"unemployed \((\d+)%", labour)[1]), grown=sum(int(r[2]) for r in grown if r), eaten=round(people * .06),
                store=now["food"], sold=paid("exports"), full=sum(quota * price for _, quota, price in buys.values()), treasury=now["treasury"],
                net=int(year[2]) if year else 0, taxes=paid("taxes"), wages=paid("wages"), build=paid("construction"), imports=paid("imports"),
                lost=paid("sundries"), theft=now["last_theft"], mood=now["mood"], tax=now["tax"], wage=now["wages"],
                waits=[(k, round(100 * n / max(1, people))) for k, n in waits.most_common(4) if k != "other"])


ROWS = (("TAXES a year, as if at 8%", lambda x: "%d" % round(x["taxes"] * 8 / max(1, x["tax"]))), ("PEOPLE", lambda x: x["people"]),
        ("HOUSE LEVEL", lambda x: "%.1f" % x["level"]), ("QUALITY (people x level / 1000)", lambda x: "%.1f" % x["quality"]),
        ("WORK jobs / workers", lambda x: "%d/%d" % (x["jobs"], x["hands"])), ("  without work", lambda x: "%d%%" % x["out"]),
        ("FOOD grown / eaten a year", lambda x: "%d/%d" % (x["grown"], x["eaten"])), ("  months in store", lambda x: x["store"]),
        ("TRADE sold / if routes were full", lambda x: "%d/%d" % (x["sold"], x["full"])), ("MONEY in the treasury", lambda x: x["treasury"]),
        ("  won or lost last year", lambda x: "%+d" % x["net"]), ("  taxes, as paid", lambda x: "+%d" % x["taxes"]),
        ("  wages", lambda x: "-%d" % x["wages"]), ("  building", lambda x: "-%d" % x["build"]), ("  bought abroad", lambda x: "-%d" % x["imports"]),
        ("  stolen", lambda x: "-%d" % x["theft"]), ("MOOD (0-100)", lambda x: x["mood"]),
        ("tax / wages (Rome pays 30)", lambda x: "%d%%/%d" % (x["tax"], x["wage"])))


def table(years, names):
    """The governor's table: a column for each year's facts."""
    lines = ["%-34s" % title + "".join("%14s" % cell for cell in cells) for title, cells in [("", names)] + [(t, map(f, years)) for t, f in ROWS]]
    return "\n".join(lines + ["HOUSES WAIT FOR, today: " + ", ".join("%s %d%%" % tuple(w) for w in years[-1]["waits"])])


def log(city, f, month):
    with open(city.path("facts.jsonl"), "a") as out:
        out.write(json.dumps(dict(f, month=month)) + "\n")
