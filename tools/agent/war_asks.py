"""Asks for war, which steward/results.py doesn't know: soldiers and guards. They have the same face: a line, a month, an answer in one line,
and nothing is begun without the hands and the money for it. What the game refuses is said in its own words."""
import re
from steward import hands, results
A_FORT, A_TOWER, POST = 16, (150, 6), 8          # soldiers a fort holds; Dn and workers of a tower; tiles within which a tower guards a warehouse
MENU = """  soldiers N     N soldiers in the forts; the barracks gets its workers first, and forts are built as far as the game allows
  guards N       a tower beside each of the N warehouses that hold most"""


class War:
    def __init__(self, line, kind, n):
        self.line, self.kind, self.n, self.month, self.now, self.first, self.stop, self.built, self.spent = line, kind, n, 0, None, None, None, 0, 0


def read(line):
    """The ask in a line, None if it is none of these."""
    m = re.fullmatch(r"(soldiers|guards) (\d+)(?: max (\d+))?", line.strip(" -*.").lower().replace(",", ""))
    if not m and re.match(r"(soldiers|guards)\b", line.strip().lower()):
        raise ValueError('not understood: "%s"; it is soldiers or guards and one number' % line)
    return War(line.strip(), m[1], int(m[2])) if m else None


def army(city):
    """(soldiers, forts, towers) as the military advisor counts them."""
    text = city.look("military")
    count = lambda what: int((re.search(r"(\d+) %ss?\b" % what, text) or [0, 0])[1])
    return count("soldier"), count("fort"), count("tower")


def towers(city):
    seen = set(re.findall(r"built tower at \((\d+),(\d+)\)", " ".join(city.recall("towers") or [])))
    return [(int(x), int(y)) for x, y in seen]


def fullest(city, n):
    """The n warehouses that hold most: [(x, y)]."""
    rows = re.findall(r"^Warehouse \d+ at \((\d+),(\d+)\).*?Holds: (.*)$", city.look("stores"), re.M)
    return [(int(x), int(y)) for x, y, held in sorted(rows, key=lambda r: -sum(map(int, re.findall(r" (\d+);", r[2]))))][:n]


def build(city, a, what, x, y, dn, workers):
    """One building by the tile, or why not."""
    have, free = hands.purse(city) - results.reserve(city), hands.spare(city)
    if dn > have or workers > max(0, free):
        a.stop = "a %s costs %d Dn and %d workers; %d Dn can be spent and %d workers are free" % (what, dn, workers, max(0, have), max(0, free))
        return False
    said = city.order([{"do": "build", "type": what, "x": x, "y": y, "reach": True}])
    if "built %s at" % what not in said:
        a.stop = re.sub(r"^\W*(build )?", "", said.split("\n")[0])[:120]
        return False
    city.remember("towers", (city.recall("towers") or []) + [said]) if what == "tower" else None
    a.built, a.spent, a.stop = a.built + 1, a.spent + dn, None
    return True


def soldiers(city, a):
    a.now, forts, _ = army(city)
    city.order([{"do": "labour", "sector": "military", "priority": 1}])
    a.stop = None
    if a.n > forts * A_FORT:
        x, y = fullest(city, 1)[0]
        build(city, a, "fort_javelin", x, y, 1000, 0)        # (javelin throwers need no weapons)


def guards(city, a):
    have, wanted = towers(city), fullest(city, a.n)
    bare = [w for w in wanted if not any(max(abs(w[0] - x), abs(w[1] - y)) <= POST for x, y in have)]
    a.now = len(wanted) - len(bare)
    a.stop = None
    for x, y in bare:
        if a.built >= a.n or not build(city, a, "tower", x, y, *A_TOWER):
            break
        a.now += 1


def month(city, asks):
    for a in asks:
        {"soldiers": soldiers, "guards": guards}[a.kind](city, a)
        a.first = a.now if a.first is None else a.first


def answer(a):
    if a.now is None:
        return "%s: not begun" % a.line
    state = "done" if a.now >= a.n else "stopped: " + a.stop if a.stop else "under way"
    return "%s: %s; %s%s" % (a.line, state, "%d soldiers (%d at first)" % (a.now, a.first) if a.kind == "soldiers" else "%d warehouses have a tower near" % a.now,
                             "; built %d for %d Dn" % (a.built, a.spent) if a.built else "")
