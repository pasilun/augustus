#!/usr/bin/env python3
"""governor_test.py faults OUT [--mind claude|fake|none]      four games of two years, each with one planted fault (LAYERS-PLAN.md 2.2)
governor_test.py found OUT                                  for each game: whether the cause is gone, and the figure before, with the fault and at the end
governor_test.py sheet OUT                                  the places of the faults, before and after, as OUT/sheet.png
The faults are planted with orders a player can give, on a copy of the city. The steward alone has a year with the fault (two where the figures
show it only then); he mends none of these four. A cut road he mends in a month, and far workshops only lose their first year. Then the governor sits down and hears only which figure is worse than last year.
Mended: the cause is gone or bypassed (GONE below), looked up in the city and not in his words."""
import argparse, concurrent.futures, json, os, re, subprocess, tempfile
import governor, stages
from ap import search
from steward import facts, places
FIGURES = dict(quality="QUALITY", people="PEOPLE", sold="TRADE sold", grown="FOOD grown", mood="MOOD")


def around(xs):
    return tuple(sorted(v)[len(v) // 2] for v in zip(*xs))


def docks(city):
    grid = city.grid()
    shore = [k for k, c in sorted(grid.items()) if c == "b" and any(grid.get((k[0] + dx, k[1] + dy)) == "~" for dx, dy in places.SIDES)]
    found = {re.search(r"^Dock at \((\d+),(\d+)\)", t) for t in {city.look("building", *k) for k in shore}} - {None}
    return sorted({(int(m[1]), int(m[2])) for m in found})


def pits(city):
    """The clay pits that have workers."""
    return [(int(x), int(y)) for x, y, n in re.findall(r"^- Clay producer at \((\d+),(\d+)\)[^\n]*?workers (\d+)/", city.look("chain", "pottery"), re.M) if int(n)]


def open_granaries(city):
    return sum("refuses Wheat" not in city.look("stores", *g[:2]) for g in search.stores(city, "Granary"))


# ---- the faults: each returns (orders, the place)
def shut_dock(city):
    at = docks(city)
    return [{"do": "switch", "x": x, "y": y, "on": False} for x, y in at], at[0]


def shut_granary(city):
    """The granary nearest to most farms takes nothing in any more."""
    farms = around([k for k, c in city.grid().items() if c == "f"])
    x, y, _ = min(search.stores(city, "Granary"), key=lambda g: abs(g[0] - farms[0]) + abs(g[1] - farms[1]))
    return [{"do": "storage", "x": x, "y": y, "good": "all", "set": "refuse"}], (x, y)


def no_clay(city):
    """All clay pits but one are pulled down; the potters stand without clay."""
    gone = pits(city)[1:]
    return [{"do": "drag", "what": "clear_land", "x1": x, "y1": y, "x2": x + 1, "y2": y + 1} for x, y in gone], around(gone)


def high_tax(city):
    return [{"do": "tax", "value": 25}], None


# name: (how it is planted, years with the steward alone, whether its cause is gone)
FAULTS = {"dock": (shut_dock, 1, lambda city, at: any(int(re.search(r"workers (\d+)", city.look("building", *d))[1]) for d in docks(city))),
          "granary": (shut_granary, 2, lambda city, at: open_granaries(city) >= 2),
          "clay": (no_clay, 2, lambda city, at: len(pits(city)) >= 4),
          "tax": (high_tax, 1, lambda city, at: city.history()[-1]["tax"] <= 10)}


class Fault(governor.Course):
    def __init__(self, folder, fault, years, model):
        super().__init__(folder, os.path.join(stages.FIXTURES, "6-grown.svx"), years, model)
        self.fault = fault

    def before(self):
        plant, years, gone = FAULTS[self.fault]
        self.city.snapshot("sound")
        orders, at = plant(self.city)
        said = [self.city.order(orders[i:i + 12]) for i in range(0, len(orders), 12)]
        self.log("planted", fault=self.fault, orders=orders, said=said, at=at)
        for _ in range(12 * years):
            if self.city.history()[-1]["month"] == 0:
                self.januaries.append((self.date(), facts.facts(self.city)))
            self.go()
        was, now = self.januaries[-1][1], facts.facts(self.city)
        worst = min(FIGURES, key=lambda k: now[k] / max(1, was[k]))
        self.news = ["A figure is worse than last year: %s, %s now and %s then." % (FIGURES[worst], now[worst], was[worst])]
        self.city.snapshot("fault")
        self.log("handed over", figure=worst, sound=self.januaries[0][1][worst], gone=gone(self.city, at), news=self.news)

    def quarter(self):
        super().quarter()
        self.check()

    def january(self):
        super().january()
        self.check()

    def check(self):
        self.log("cause", gone=FAULTS[self.fault][2](self.city, None))


def play_faults(out, mind, years=2):
    os.makedirs(out, exist_ok=True)
    make = {"claude": governor.om.Claude, "fake": governor.Fake, "none": lambda s: None}[mind]
    model = lambda: make(dict(governor.om.SETTINGS, **governor.EFFORT))
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        list(pool.map(lambda f: Fault(os.path.join(out, f), f, years, model()).play(), FAULTS))


def found(out):
    for name in FAULTS:
        log = governor.read_log(os.path.join(out, name))
        over = next(x for x in log if x["what"] == "handed over")
        with open(os.path.join(out, name, "end.json")) as f:
            years = json.load(f)["facts"]
        gone = [x for x in log if x["what"] == "cause"]
        first = next((x["date"] for x in gone if x["gone"]), None)
        asked = [x for x in log if x["what"] == "question"]
        print("%-10s %s: %s by year %s; cause %s at the end%s; %d tokens, $%.3f" % (name, over["news"][0], over["figure"], [f[over["figure"]] for f in years],
              "GONE" if gone[-1]["gone"] else "still there", ", first gone " + first if first else "", sum(governor.tokens(q["usage"]) for q in asked), sum(q["cost"] or 0 for q in asked)))


def sheet(out):
    with tempfile.TemporaryDirectory(prefix="c3-shots.") as d:
        tiles = []
        for name in FAULTS:
            folder = os.path.join(out, name)
            log = governor.read_log(folder)
            at = next(x for x in log if x["what"] == "planted")["at"]
            with open(os.path.join(folder, "end.json")) as f:
                end = json.load(f)
            for when, word in (("sound", "before"), ("fault", "with the fault, when he sits down"), ("end", "after his two years")):
                whole, png = os.path.join(d, "%s-%s-whole.png" % (name, when)), os.path.join(d, "%s-%s.png" % (name, when))
                if stages.shoot(whole[:-4], os.path.join(folder, "city", "snap-%s.svx" % when), whole) and subprocess.run(
                        ["/usr/bin/python3", "-I", os.path.join(governor.HERE, "governor_picture.py"), whole, png, "%d,%d" % tuple(at) if at else "whole", ",".join(map(str, end["box"]))]).returncode == 0:
                    tiles.append((png, "%s: %s" % (name, word)))
        subprocess.run(["/usr/bin/python3", "-I", "-c", SHEET, os.path.join(out, "sheet.png")], input=json.dumps(tiles), text=True, check=True)


SHEET = """
import json, sys
from PIL import Image, ImageDraw, ImageFont
tiles, w, h = json.load(sys.stdin), 640, 420
font = ImageFont.truetype("DejaVuSans.ttf", 16)
page = Image.new("RGB", (3 * w, (len(tiles) + 2) // 3 * (h + 26)), "white")
for i, (png, text) in enumerate(tiles):
    im = Image.open(png).convert("RGB")
    im.thumbnail((w - 6, h))
    x, y = i % 3 * w, i // 3 * (h + 26)
    page.paste(im, (x, y + 24))
    ImageDraw.Draw(page).text((x + 4, y + 3), text, "black", font=font)
page.save(sys.argv[1])
"""


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["faults", "found", "sheet"])
    ap.add_argument("out")
    ap.add_argument("--mind", choices=["claude", "fake", "none"], default="claude")
    a = ap.parse_args()
    if a.what == "faults":
        play_faults(a.out, a.mind)
    if a.what == "sheet":
        sheet(a.out)
    else:
        found(a.out)


if __name__ == "__main__":
    main()
