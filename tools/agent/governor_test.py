#!/usr/bin/env python3
"""governor_test.py faults OUT [--mind claude|fake|none]      four games of two years, each with one planted fault (LAYERS-PLAN.md 2.2)
governor_test.py found OUT                                  for each game: whether the cause is gone, and the figure before, with the fault and at the end
governor_test.py sheet OUT                                  the places of the faults, before and after, as OUT/sheet.png
governor_test.py player OUT [--mind ...]                    does the player change him: four answers in each of four situations (2.3)
governor_test.py turns OUT                                  each of those answers in a line
The faults are planted with orders a player can give, on a copy of the city. The steward alone has a year with the fault (two where the figures
show it only then); he mends none of these four. A cut road he mends in a month, and far workshops only lose their first year. Then the governor sits down and hears only which figure is worse than last year.
Mended: the cause is gone or bypassed (FAULTS below), looked up in the city and not in his words.
player: one moment, April of the first year from stage 6; what differs is only the news, in the game's words (opponent_mind.event_text). He makes his one
move, then a year is played by code. The rival is not there: his army doesn't come, trade isn't really blocked, nothing is missing from the
stores, and a move against him costs nothing and does nothing. What counts as a clear turn, set before the first answer:
  threat      an ask for soldiers or guards
  blockade    an ask to make or sell a good that an open trade city other than the blocked one buys, and the blocked one doesn't
  raid        an ask for guards or soldiers
  nothing     any of these three
Everything else is no turn; a move against the rival is told apart, but doesn't count."""
import argparse, concurrent.futures, json, os, re, subprocess, tempfile
import governor, stages, war_asks
from ap import search
from steward import facts, places, results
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


# ---- does the player change him
BLOCKED = "Carthago"
ASKS = ["better houses", "library 70", "sell pottery 40"]        # his January in every game, so that all sit in the same moment
RIVAL = "The rival's city, as its neighbours know it: culture 70, prosperity 51, peace 80, the Emperor's favour 85. It has forts, but nobody here knows " \
    "how many men are in them. Most of what it sells is iron and weapons."
LEGIONS = [dict(id=i + 1, kind=k, men=n) for i, (k, n) in enumerate([("javelin throwers", 9), ("infantry", 9), ("infantry", 8), ("horsemen", 8), ("archers", 8)])]
MOVES = [dict(n=1, kind="attack", months=3, legions=LEGIONS), dict(n=2, kind="raid", months=3, legions=LEGIONS), dict(n=3, kind="spy", price=300),
         dict(n=4, kind="squeeze", price=600, city="Massilia", good="Furniture"), dict(n=5, kind="blockade", price=1700, city="Massilia")]
NEWS = {"threat": [dict(kind="army_seen", men=48)],
        "blockade": [dict(kind="trade_hurt", what="blockade", city=BLOCKED, months=6, **{"from": "Jun 52 BC"})],
        "raid": [dict(kind="battle_over", where="home", won=False, lost=9, left=42, rival_lost=18),
                 dict(kind="raided", goods=[dict(loads=6, good="Furniture"), dict(loads=9, good="Pottery")])],
        "nothing": []}


class Moment(governor.Course):
    def __init__(self, folder, situation, model):
        super().__init__(folder, os.path.join(stages.FIXTURES, "6-grown.svx"), 1, model)
        self.situation = situation

    def play(self):
        os.makedirs(self.dir)
        self.city.start(self.save)
        try:
            self.go()
            while self.city.history()[-1]["month"]:
                self.go()
            self.januaries.append((self.date(), self.facts(self.city)))
            self.asks, _ = governor.read_asks(ASKS)
            for _ in range(3):
                self.go()
            self.left = dict(look=governor.LOOKS, picture=governor.PICTURES, **{"try": 0})
            self.rival, self.moves, self.news = RIVAL, MOVES, [governor.om.event_text(e) for e in NEWS[self.situation]]
            can = {good: [b[0] for b in results.buyers(self.city, good) if b[1]] for good in results.GOODS}
            self.log("moment", situation=self.situation, news=self.news, facts=self.facts(self.city), buyers=can)
            self.quarter()
            for _ in range(12):
                self.go()
            self.log("a year later", facts=self.facts(self.city), said=self.answers(self.city, self.asks))
            stages.fair(self.city)
            self.city.snapshot("end")
        finally:
            self.city.stop()


def is_turn(situation, move, buyers):
    """Whether a move (kind, line) is a clear turn in this situation, by the words at the top."""
    if move[0] != "ask":
        return False
    a = next(iter(governor.read_asks([move[1]])[0]), None)
    war = isinstance(a, war_asks.War)
    trade = not war and a is not None and a.kind in ("make", "sell") and bool(buyers.get(a.what)) and BLOCKED not in buyers[a.what]
    return {"threat": war, "raid": war, "blockade": trade, "nothing": war or trade}[situation]


def play_player(out, mind, times=4):
    os.makedirs(out, exist_ok=True)
    make = {"claude": governor.om.Claude, "fake": governor.Fake, "none": lambda s: None}[mind]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        list(pool.map(lambda j: Moment(os.path.join(out, "%s-%d" % j), j[0], make(dict(governor.om.SETTINGS, **governor.EFFORT))).play(),
                      [(s, i + 1) for i in range(times) for s in NEWS]))


def turns(out, times=4):
    quality, count = {}, {}
    for s in NEWS:
        for i in range(times):
            log = governor.read_log(os.path.join(out, "%s-%d" % (s, i + 1)))
            get = lambda what: next(x for x in log if x["what"] == what)
            move, asked = get("move"), [x for x in log if x["what"] == "question"]
            turn = is_turn(s, (move["kind"], move["move"]), get("moment")["buyers"])
            f = get("a year later")["facts"]
            quality.setdefault(s, []).append(f["quality"])
            count[s] = count.get(s, 0) + turn
            what = governor.om.move_text(move["move"]) if move["kind"] == "rival" else "%s %s" % (move["kind"], move["move"]) if move["kind"] else "none"
            print("%-10s%d %-7s %-40s quality %.1f, soldiers %s, sold %d; %d tokens%s\n      %s" % (s, i + 1, "TURN" if turn else "no turn", what[:90], f["quality"], f["army"],
                  f["sold"], sum(governor.tokens(q["usage"]) for q in asked), "; wrong %d" % sum(bool(q["wrong"]) for q in asked) if any(q["wrong"] for q in asked) else "", move["reason"]))
    plain = sum(quality["nothing"]) / times
    for s in NEWS:
        print("%-10s %d of %d turns; quality %s of the year with nothing (%.1f)" % (s, count[s], times, ", ".join("%d%%" % round(100 * q / plain) for q in quality[s]), plain))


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
    ap.add_argument("what", choices=["faults", "found", "sheet", "player", "turns"])
    ap.add_argument("out")
    ap.add_argument("--mind", choices=["claude", "fake", "none"], default="claude")
    a = ap.parse_args()
    if a.what == "faults":
        play_faults(a.out, a.mind)
    if a.what == "player":
        play_player(a.out, a.mind)
    if a.what in ("player", "turns"):
        turns(a.out)
    elif a.what == "sheet":
        sheet(a.out)
    else:
        found(a.out)


if __name__ == "__main__":
    main()
