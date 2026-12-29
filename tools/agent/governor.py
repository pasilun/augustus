#!/usr/bin/env python3
"""governor.py play FOLDER [--save FILE] [--years 5] [--mind claude|fake|none] [--model NAME]
governor.py marks FOLDER [FOLDER ...]         the marks, tokens, looks and trials of games that were played
governor.py show FOLDER                       every question's news, his answers and what came of them, in short
governor.py sheet OUT.png FOLDER [...]        the end cities side by side
One mind for the city and the war (LAYERS.md, "The governor"): one page (governor-page.md), one table, one notebook he writes himself.
Each January he sets asks (steward/results.py), tax and wages; each quarter, or when something happens, he makes one move or none.
Before he answers he may look at screens and pictures of his own city, or try a year on a copy of it. FOLDER/log.jsonl holds every question
and answer. Here he plays alone from a save; opponent_governor.py has him beside the player's game. --mind none: the steward alone, for comparison."""
import argparse, collections, json, os, re, subprocess, sys, tempfile, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import opponent_mind as om
import stages
import war_asks
from ap import search
from steward import facts, hands, results
from steward.city import City
with open(os.path.join(HERE, "governor-page.md")) as f:
    PAGE = f.read()
SYSTEM = "You are the governor of a Roman city in a game. You decide as this governor would, from what is in front of you and nothing else. " \
    "You answer with one JSON object and no other text.\n\n" + PAGE
SCREENS = {"finance": "income and spending", "labour": "workers by trade", "supply": "raw material, workshops and stock of each good", "routes": "the trade cities",
           "housing": "what each group of houses waits for, and where", "population": "", "stores": "warehouses and granaries", "idle": "buildings that do nothing, and why",
           "ratings": "", "risk": "fire and damage", "health": "", "religion": "", "education": "", "entertainment": "", "military": ""}
MAP, EDGE = r"map\s*\(?(\d+)\s*[, ]\s*(\d+)\)?", 159        # the look at the letter map round a place; the last tile a map can have
LOOKS, PICTURES, TRIALS = 4, 2, 2        # a year
ASKS, NOTE_WORDS = 8, 100                # asks a year, words in the notebook
ROUNDS = {"yearly": 2, "small": 1}       # how often he may look or try before one answer
EFFORT = {"yearly_effort": "medium", "small_effort": "low"}
SCREEN_LONG, LINE_LONG, GOODS, NEWS = 2500, 230, 8, 6      # characters of a screen and of a steward's line, rows of goods and of news: page and table never grow
FLOWS = {"  taxes, as paid", "  wages", "  building", "  bought abroad", "  stolen", "FOOD grown / eaten a year"}


# ---- the one table
ROWS = facts.ROWS[1:] + (("SOLDIERS / forts have room for / towers", lambda x: x.get("army", ".")),)      # (the first row is the taxes again, for comparing games)


def table(columns, more):
    """columns: [(name, facts, {title: other text})], at most four; more: lines below it."""
    cells = [(title.replace("  months", "FOOD, months"), [str(over.get(title, show(f))) for _, f, over in columns]) for title, show in ROWS]
    lines = ["%-40s" % t + "".join("%13s" % c for c in row) for t, row in [("", [n for n, _, _ in columns])] + [r for r in cells if r[1][-1] != "."]]
    return "\n".join(lines + more)


def waits(city):
    """What the houses wait for, in the words of the asks."""
    n, groups = collections.Counter(), hands.monthly.groups(city.look("housing"))
    for g in groups:
        good = re.search(r"supplies of (\w+)", g["need"])
        n["pleasant surroundings" if "desirab" in g["need"].lower() else "more " + good[1] if good else (hands.service_for(g["need"]) or "other things").replace("_", " ")] += g["people"]
    room = re.search(r"room for (\d+) more", city.look("population"))
    return ["HOUSES WAIT FOR, today: " + ", ".join("%s (%d people)" % w for w in n.most_common(5)), "ROOM IN THE HOUSES, today: for %s more people" % (room[1] if room else 0)]


def goods_sold(text):
    """{good: [sold so far this year, the most open routes take, Dn a load, what closed routes would take, Dn to open one]} from the empire map."""
    out = {g: [*v, 0, 0] for g, v in facts.routes(text).items()}
    price = {a: int(b) for a, b in re.findall(r"(\w+) \d+/(\d+);?", text.split("Prices")[-1])}
    for line in text.splitlines():
        cost = re.search(r"costs (\d+) Dn", line)
        if cost and "Buys:" in line:
            for good, most in re.findall(r"(\w+) \d+/(\d+)", line.split("Buys:")[1]):
                row = out.setdefault(good, [0, 0, price.get(good, 0), 0, 0])
                row[3] += int(most)
                row[4] = min(int(cost[1]), row[4] or 10 ** 6)
    return out


def sales(goods, made, when):
    rows = sorted(((g, v) for g, v in goods.items() if g in results.GOODS), key=lambda g: -(g[1][1] + g[1][3]) * g[1][2])[:GOODS]
    return ["LOADS %s, made and sold abroad / the most the open routes take in a year: " % when + "; ".join(
        "%s made %d, sold %d/%d at %d Dn" % (g.lower(), made[g], v[0], v[1], v[2]) + (" (+%d if you open a route for %d Dn)" % (v[3], v[4]) if v[3] else "") for g, v in rows)]


# ---- what he points at himself
POINT = r"(build) ([a-z][a-z_ ]*?) at %s|(road) %s to %s" % ((r"\(?(\d+) ?, ?(\d+)\)?",) * 3)
POINT_MENU = """  build WHAT at X,Y      one building, its north corner on that tile of the map; WHAT by its name in the game, as library or clay_pit
  road X,Y to X,Y        a road from tile to tile, as the road tool lays it
(these two go straight to the game, not through the steward's search: the game says yes or no)"""


class Point:
    """A building or a road at a place he names himself. The game alone judges it, on a copy first; hands, money and the reserve are as for every ask."""
    def __init__(self, line, kind, what, at):
        self.line, self.kind, self.name, self.at, self.what = line, kind, what, at, (what, *at)
        self.month, self.said, self.stop, self.spent, self.done = 0, None, None, 0, False

    def order(self):
        if self.kind == "build":
            return {"do": "build", "what": self.name, "x": self.at[0], "y": self.at[1]}
        return dict(zip(("x1", "y1", "x2", "y2"), self.at), do="drag", what="road")


def read_point(line):
    """The ask in a line, None if it is neither of the two."""
    s = line.strip(" -*.").lower()
    m = re.fullmatch(POINT, s)
    if not m:
        if re.match(r"(build|road)\b", s):
            raise ValueError('not understood: "%s"; it is build WHAT at X,Y or road X,Y to X,Y' % line)
        return None
    at = tuple(int(n) for n in (m.groups()[2:4] if m[1] else m.groups()[5:]))
    if max(at) > EDGE:
        raise ValueError('"%s" is outside the map' % line)
    return Point(line.strip(), m[1] or m[5], (m[2] or "road").strip().replace(" ", "_"), at)


def words(lines):
    return re.sub(r"^\W*(\d+\. )?", "", " ".join(x.strip() for x in lines if x.strip()))[:LINE_LONG - 60]


def paid(a):
    """What the game asks for it, None if it said no."""
    costs = re.findall(r"for (\d+) Dn", a.said)
    return sum(map(int, costs)) if costs and "not built" not in a.said and (a.kind == "road" or " built " in " " + a.said) else None


def tile(z):
    return "(%d,%d)" % z


def past(city, a):
    """For a road the tool can't lay in one drag: (orders, what to say). Where only stairs or the like lie between, which carts cross as they are, a drag for
    each part, as a player does; else no orders, and how far a road gets and what stands in its way."""
    runs = search.stretch(city, a.at[:2], a.at[2:])
    span = lambda t: tile(t[0]) + (" to " + tile(t[-1]) if len(t) > 1 else "")
    blocks = [i for i, (kind, crossed, _) in enumerate(runs) if kind and not crossed]
    if not blocks:
        orders = [{"do": "drag", "what": "road", "x1": t[0][0], "y1": t[0][1], "x2": t[-1][0], "y2": t[-1][1]} for kind, _, t in runs if not kind]
        return orders, ", ".join("carts cross the %s at %s without a road" % (kind.split()[-1], span(t)) if kind else "road " + span(t) for kind, _, t in runs)
    say = []
    for i, (kind, crossed, t) in enumerate(runs):
        if kind and (crossed or i in blocks[:2]):
            on = "; beyond it land for a road goes on from %s" % tile(runs[i + 1][2][0]) if i + 1 < len(runs) and not runs[i + 1][0] else ""
            say.append("%s at %s%s%s" % (kind, span(t), " (carts cross it, no road is needed on it)" if crossed else "", on))
        if i == blocks[min(1, len(blocks) - 1)]:
            break
    far = [t for kind, _, t in runs[:blocks[0]] if not kind]
    return [], ("a road can go as far as %s" % tile(far[-1][-1]) if far else "no road can begin at %s" % tile(a.at[:2])) + ". In the way: " + ". Then ".join(say)


def point(city, a):
    """Carries it out once, when the game takes it and the city can pay and staff it."""
    if a.done:
        return
    orders, how = [a.order()], ""
    a.said, a.stop = words(city.plan(orders)), "the game says no"
    dn = paid(a)
    if dn is None and a.kind == "road" and "nothing was placed" in a.said:
        orders, how = past(city, a)
        lines = city.plan(orders) if orders else []
        a.said = how if not lines or not any("nothing was placed" in x for x in lines) else words(lines)
        dn = None if a.said != how else sum(int(n) for x in lines for n in re.findall(r"for (\d+) Dn", x)) or None
    if dn is None:
        return
    head = re.search(r"(\d+) workers", city.look("overlay", "fit_" + a.name, 0, 0, 0, 0)) if a.kind == "build" else None
    need, have, free = int(head[1]) if head else 0, hands.purse(city) - results.reserve(city), hands.spare(city)
    if dn > have or need > max(0, free):
        a.stop = "costs %d Dn and %d workers; %d Dn can be spent and %d workers are free" % (dn, need, max(0, have), max(0, free))
        return
    a.said = words(city.order(orders).splitlines())
    if how and paid(a) is not None:
        a.done, a.stop, a.spent, a.said = True, None, paid(a), "laid for %d Dn: %s" % (paid(a), how)
    elif paid(a) is not None:
        a.done, a.stop, a.spent = True, None, paid(a)
        at = re.search(r"built \w+ at \((\d+),(\d+)\)", a.said)
        a.at = (int(at[1]), int(at[2])) if at else a.at      # (the game may take a tile close by)


def pointed(city, a):
    """One line for him: the game's own words, and how the building stands now."""
    if not a.month and a.said is None:
        return "%s: not begun" % a.line
    now = ""
    if a.done and a.kind == "build":
        now = "; today: " + " ".join(city.look("building", *a.at).split())[:140]
    return "%s: %s: \"%s\"%s" % (a.line, "done" if a.done else a.stop, a.said, now)


def letter_map(city, x, y):
    """The game's own map, 40 by 40 tiles round a place, its legend cut to what is on it."""
    x, y = (min(max(0, v - 20), EDGE - 39) for v in (x, y))
    head, _, rows = city.look("map", x, y, x + 39, y + 39).strip().partition("\n")
    title, _, legend = head.partition("Legend: ")
    there = set("".join(r[5:] for r in rows.splitlines()[2:]))
    return title + "Legend: " + ", ".join(p for p in re.split(r", (?=\S )", legend.rstrip(".")) if p[0] in there) + ".\n" + rows


# ---- his answers
def as_list(x):
    return [x] if isinstance(x, (str, dict)) else x if isinstance(x, list) else []


def read_asks(lines):
    """(asks, settings) of a list of lines; ValueError names the first that can't be used."""
    lines = [om.clean(x, 120) for x in as_list(lines)]
    war = [war_asks.read(x) for x in lines]
    points = [None if a else read_point(x) for x, a in zip(lines, war)]
    asks, settings = results.read("\n".join(x for x, a, b in zip(lines, war, points) if not a and not b))
    asks = [a for a in war if a] + [a for a in points if a] + asks
    if len(asks) > ASKS:
        raise ValueError("at most %d asks a year" % ASKS)
    for k, (low, high) in {"tax": (0, 25), "wages": (0, 60)}.items():
        if k in settings and not low <= settings[k] <= high:
            raise ValueError("%s must be from %d to %d" % (k, low, high))
    return asks, settings


def readable(lines):
    """The lines of a list that can be used, when he was wrong twice."""
    good, bad = [], []
    for line in as_list(lines):
        try:
            read_asks(good + [line])
            good.append(line)
        except ValueError:
            bad.append(om.clean(line, 120))
    return good, bad


def wants(d, left, january):
    """What he wants to see first: {"look": [...], "picture": [...], "try": [...]} within what is left this year; {} if he decides."""
    out = {"look": [str(s).strip().lower() for s in as_list(d.get("look"))][:left["look"]]}
    p = d.get("picture")
    if p and left["picture"]:
        spot = p if isinstance(p, list) and len(p) == 2 and all(isinstance(n, (int, float)) for n in p) else re.findall(r"\d+", str(p))
        out["picture"] = ["%d,%d" % tuple(int(n) for n in spot) if len(spot) == 2 else "whole"]
    if january and d.get("try"):
        plans = as_list(d["try"])
        plans = [plans] if all(isinstance(x, str) and ";" not in x and "\n" not in x for x in plans) else plans
        out["try"] = [x if isinstance(x, list) else re.split(r"[;\n]", str(x)) for x in plans][:left["try"]]
        for plan in out["try"]:
            read_asks(plan)
    for s in out["look"]:
        if s not in SCREENS and not re.fullmatch(MAP, s):
            raise ValueError("there is no screen %s" % om.clean(s, 30))
    return {k: v for k, v in out.items() if v}


def read_move(text, asks, moves):
    """One move: None, ("ask", line), ("drop", line), or one of the numbered moves against the rival."""
    text = om.clean(text, 120)
    if text.lower() in ("", "none", "0", "no move"):
        return None
    if text[0].isdigit():
        n, *legions = map(int, re.findall(r"\d+", text))
        return "rival", om.check_small(json.dumps(dict(move=n, legions=legions, reason="", notes="")), moves)["move"]
    word, _, rest = text.partition(" ")
    if word.lower() == "drop":
        line = next((a.line for a in asks if a.line.lower() == rest.strip().lower()), None)
        if not line:
            raise ValueError("there is no ask '%s' to drop" % rest)
        return "drop", line
    line = rest if word.lower() in ("ask", "add") else text
    a, s = read_asks([line])
    if len(a) + len(s) != 1:
        raise ValueError("one ask is one move")
    return "ask", line


HOW_TO_LOOK = """Before you decide you may first ask to see something, with one object that has only these fields:
{"look": [names of screens, or "map X,Y": the map in letters, 40 by 40 tiles round a place], "picture": "whole" or [x, y]%s}
Left this year: %d looks (%s), %d pictures (the whole city, or close at a place on the map)%s."""
TRY = ', "try": [["ask", "ask", ...], ...]'
JANUARY = """WHAT YOU CAN ASK THE STEWARD FOR
%s
%s
(homes 800 or more in one ask: a whole new quarter with streets and services of its own, about 4,500 Dn. Less: single houses along the old streets. sell GOOD builds what making it takes.)
%s
The number for homes and food is how many people it shall serve, never loads or months; loads are only for make and sell.

%s

Or decide the year: {"asks": [at most %d lines as above, the first first, "tax N" and "wages N" too if you change them], "reason": "one sentence: what limits the city now", "notes": "your notebook, at most %d words; it replaces the old one"}"""
QUARTER = ("""Your move can be one more ask for the rest of the year (one of the forms of January: homes N, food N, make GOOD N, sell GOOD N, soldiers N, guards N, tax N, wages N, better houses, safety, the name of one service: %s, build WHAT at X,Y, or road X,Y to X,Y. N is a single number (X,Y a tile of the map) and the line ends there; it counts people for homes and food, loads for goods, warehouses for guards), "drop " and one of your asks%%s, or "none".

%%s

Or decide: {"move": "...", "reason": "one sentence", "notes": "only if there is something new to remember: your whole notebook, at most %%d words; it replaces the old one"}""" % ", ".join(list(results.SERVED) + ["temples"]))


class Fake:
    """Stands in for the model in a dry run: looks, takes a picture and tries a plan, answers wrongly once, then decides the same every time."""
    name = "fake"
    ANSWERS = {"yearly": [{"look": ["finance", "idle"], "picture": "whole"}, {"try": [["homes 500", "make oil 40"]]}, {"asks": ["build a big wall"], "reason": "x", "notes": "x"},
                          {"asks": ["sell pottery 40", "homes 500", "better houses", "tax 8"], "reason": "a test", "notes": "my first note"}],
               "small": [{"move": "none", "reason": "a test", "notes": "still the same"}, {"move": "ask library", "reason": "a test", "notes": "a library"},
                         {"move": "WAR", "reason": "a test", "notes": "a move against him"}]}

    def __init__(self, settings):
        self.n = {"yearly": 0, "small": 0}

    def stop(self):
        pass

    def ask(self, kind, system, text, moves, pictures=()):
        self.n[kind] += 1
        a = self.ANSWERS[kind]
        a = a[(self.n[kind] - 1) % len(a)]
        if a.get("move") == "WAR":           # the first that takes no legions
            war = re.search(r"^(\d+)\. (?:Send a spy|Squeeze|Blockade)", text, re.M)
            a = dict(a, move=war[1] if war else "none")
        return {"text": json.dumps(a), "cost": 0, "usage": {"input_tokens": len(system + text) // 4, "output_tokens": 50}}


class Course:
    """A game he governs, month by month."""
    system = SYSTEM
    def __init__(self, folder, save, years, model):
        self.dir, self.save, self.years, self.model = os.path.abspath(folder), save, years, model
        self.city = City(os.path.join(self.dir, "city"))
        self.rival, self.moves = "Nothing is heard of him.", []        # what is known of him, and the moves open against him (opponent_mind.py)
        self.month, self.asks, self.settings, self.notes, self.news, self.januaries = 0, [], {}, "", [], []
        self.left, self.goods, self.last_goods, self.tries, self.seen, self.last = {}, {}, {}, 0, None, 0

    def log(self, what, **more):
        with open(os.path.join(self.dir, "log.jsonl"), "a") as f:
            f.write(json.dumps(dict(more, what=what, date=self.date(), month=self.month)) + "\n")

    def date(self):
        return self.city.history()[-1]["date"]

    # ---- time
    def pass_month(self, city, asks, settings, month):
        if settings:
            city.order([{"do": k, "value": v} for k, v in settings.items()])
        war = [a for a in asks if isinstance(a, war_asks.War)]
        war_asks.month(city, war)
        points = [a for a in asks if isinstance(a, Point)]
        for a in points:
            point(city, a)
        results.month(city, [a for a in asks if a not in war and a not in points])
        city.step(month)
        for a in asks:
            a.month += 1

    def go(self):
        """One month in his own city; what he would hear of at once goes into the news."""
        self.goods = goods_sold(self.city.look("routes"))
        self.pass_month(self.city, self.asks, self.settings, self.month + 1)
        self.month += 1
        now, was = self.city.history()[-1], self.city.history()[-2]
        if now["month"] == 0:
            self.last_goods = self.goods
        if was["treasury"] >= 1000 and now["treasury"] < was["treasury"] * 2 / 3:
            self.news.append(om.event_text({"kind": "treasury_fell", "before": was["treasury"], "after": now["treasury"]}))
        if self.seen and now["people"] < self.seen * .95:
            self.news.append("Fewer people live here: %d now, %d when you last looked." % (now["people"], self.seen))
            self.seen = now["people"]

    def answers(self, city, asks):
        """What came of the asks, a line each."""
        for a in asks:
            if a.month and not isinstance(a, (war_asks.War, Point)):
                a.now = results.figure(city, a)
        return [pointed(city, a) if isinstance(a, Point) else (war_asks if isinstance(a, war_asks.War) else results).answer(a) for a in asks] + results.cared(city, self.month - 12)

    def facts(self, city):
        n, forts, towers = war_asks.army(city)
        return dict(facts.facts(city), army="%d/%d/%d" % (n, forts * war_asks.A_FORT, towers))

    # ---- what he sees
    def today(self):
        """Today's column between two Januaries: what runs over a year is counted over the last twelve months, or left out."""
        rows, f = self.city.history(), self.facts(self.city)
        late = rows[-13:]
        full = len(late) == 13
        return ("today", f, {**dict.fromkeys(FLOWS, "."), "TRADE sold / if routes were full": "%s/%d" % (stages.earned(late) if full else "?", f["full"]),
                             "  won or lost last year": "%+d" % (late[-1]["treasury"] - late[0]["treasury"]) if full else "."})

    def figures(self, january):
        """The table's columns and the lines below it."""
        columns = [(d, f, {}) for d, f in self.januaries[-3 if january else -1:]] + ([] if january else [self.today()])
        goods = self.last_goods if january else goods_sold(self.city.look("routes"))
        return columns, waits(self.city) + sales(goods, {g: results.made(self.city, g)[january] for g in goods}, "last year" if january else "so far this year")

    def came(self):
        return self.answers(self.city, self.asks)

    def question(self, january, said, shown, wrong):
        date, trials = self.date(), ""
        if january and self.left["try"]:
            trials = ", %d trials (each a list of asks: the steward plays a year with them on a copy of the city, and you see what came of it before you choose; your city does not move)" % self.left["try"]
        may = HOW_TO_LOOK % (TRY if trials else "", self.left["look"], ", ".join(k + (" (%s)" % v if v else "") for k, v in SCREENS.items()) if january else ", ".join(SCREENS),
                             self.left["picture"], trials) if len(shown) < ROUNDS["yearly" if january else "small"] and any(self.left.values()) else "You have looked enough; decide now."
        parts = ["It is %s. %s" % (date, "You decide the year." if january else "A quarter has passed, or something has happened. One move, or none."),
                 "YOUR CITY (each column is one %s)\n" % ("January; what runs over a year is the year before it" if january else "moment; money and trade today are the last 12 months") +
                 table(*self.figures(january)),
                 "YOUR ASKS %s\n" % ("LAST YEAR, AND WHAT CAME OF THEM" if january else "THIS YEAR") + ("\n".join("- " + s for s in said) or "(none)"),
                 "NEWS\n" + ("\n".join("- " + n for n in self.news[-NEWS:]) or "(none)"),
                 "THE RIVAL\n" + "\n".join([self.rival] + ["Moves open against him:"] * bool(self.moves) + [om.move_text(m) for m in self.moves]), "YOUR NOTEBOOK\n" + (self.notes or "(empty)")]
        parts += ["WHAT YOU ASKED TO SEE\n" + s for s in shown]
        parts.append(JANUARY % (results.menu(), war_asks.MENU, POINT_MENU, may, ASKS, NOTE_WORDS) if january else QUARTER % (", the number of a move against the rival (with those of the legions that go)" if self.moves else "", may, NOTE_WORDS))
        return "\n\n".join(parts + (["Your last answer could not be used: %s. Answer again." % wrong] if wrong else []))

    def see(self, want):
        """Carries out what he wants to see: (text, picture files)."""
        text, pictures = [], []
        for s in want.get("look", []):
            self.left["look"] -= 1
            spot = re.fullmatch(MAP, s)
            if spot:
                text.append(letter_map(self.city, int(spot[1]), int(spot[2])))
                continue
            t = self.city.look(s).strip()
            text.append("The screen %s:\n%s" % (s, t if len(t) <= SCREEN_LONG else t[:SCREEN_LONG].rsplit("\n", 1)[0] + "\n(more is not shown)"))
        for where in want.get("picture", []):
            self.left["picture"] -= 1
            png = os.path.join(self.dir, "picture-%02d-%d.png" % (self.month, self.left["picture"]))
            if self.shoot(where, png):
                pictures.append(png)
                text.append("The picture above: %s; the lines show the map's x and y." % ("your whole city" if where == "whole" else "your city around " + where))
            else:
                text.append("The picture could not be made.")
        plans = want.get("try", [])
        if plans:
            self.left["try"] -= len(plans)
            save, columns, told = self.city.snapshot("try"), [("today", self.januaries[-1][1], {})], []
            for i, plan in enumerate(plans):
                f, said = self.trial(save, plan)
                columns.append(("in a year: %s" % "ABC"[i], f, {}))
                told.append("%s: %s\n%s" % ("ABC"[i], "; ".join(plan), "\n".join("- " + s for s in said)))
            text.append("Your trial, a year on a copy; your city has not moved.\n" + table(columns, []) + "\n" + "\n".join(told))
        return "\n\n".join(text), pictures

    def another(self, name):
        return City(os.path.join(self.dir, name))

    def trial(self, save, plan):
        self.tries += 1
        copy = self.another("try-%02d" % self.tries)
        asks, settings = read_asks(plan)
        try:
            copy.start(save)
            for k, v in self.city.memory().items():
                copy.remember(k, v)
            for m in range(12):
                self.pass_month(copy, asks, {**self.settings, **settings}, m + 1)
            f, said = self.facts(copy), self.answers(copy, asks)
            stages.fair(copy)
            self.log("trial", asks=plan, facts=f, said=said)
            return f, [s[:LINE_LONG] for s in said]
        finally:
            copy.stop()

    def shoot(self, where, png):
        grid = self.city.grid()
        built = [k for k, c in grid.items() if c in stages.BUILDING]
        box = [f(g(k) for k in built) for g in (lambda k: k[0] - k[1], lambda k: k[0] + k[1]) for f in (min, max)]
        with tempfile.TemporaryDirectory(prefix="c3-look.") as d:
            whole = os.path.join(d, "whole.png")
            return stages.shoot(os.path.join(d, "shot"), self.city.snapshot("picture"), whole) and subprocess.run(
                [stages.CAIRO_PYTHON, "-I", os.path.join(HERE, "governor_picture.py"), whole, png, where, ",".join(map(str, box))]).returncode == 0

    # ---- one turn
    def turn(self, january):
        """Asks him until he decides; an answer that can't be used is asked again once. Returns his decision, {} if there is none."""
        kind, said, shown, pictures, wrong, d = "yearly" if january else "small", [s[:LINE_LONG] for s in self.came()], [], [], None, {}
        for _ in range(ROUNDS[kind] + 2):
            text = self.question(january, said, shown, wrong)
            began = time.monotonic()
            a = self.model.ask(kind, self.system, text, [], pictures)
            want, out, error = {}, None, a.get("error")
            if not error:
                try:
                    d = om.first_object(a["text"])
                    want = {} if "asks" in d or "move" in d else wants(d, self.left, january) if len(shown) < ROUNDS[kind] else {}
                    if not want:
                        out = self.decide(d, january)
                except (ValueError, TypeError, AttributeError) as e:
                    error = str(e).split("\n")[0]        # (what can be asked stands in the question)
            self.log("question", kind=kind, question=text, pictures=pictures, answer=a.get("text"), wrong=error, seconds=round(time.monotonic() - began, 1),
                     usage=a.get("usage", {}), cost=a.get("cost"), wants=want)
            if want:
                began = time.monotonic()
                seen, new = self.see(want)
                shown.append(seen)
                pictures += new
                self.log("seen", text=seen, seconds=round(time.monotonic() - began, 1))
                wrong = None
            elif out:
                return out
            elif wrong:                      # wrong twice: what can be used is used
                break
            else:
                wrong = om.clean(error or "", 300)
        good, bad = readable(d.get("asks") if january and isinstance(d, dict) else [])
        self.log("unusable", used=good, bad=bad, wrong=wrong)
        self.news.append("Your last answer could not be used in full%s." % (": " + "; ".join(bad) if bad else ""))
        return dict({"asks": good} if january else {}, move=None, notes=self.notes, reason="", failed=True)

    def decide(self, d, january):
        out = {"reason": om.clean(d.get("reason", ""), 400), "notes": " ".join(str(d.get("notes", self.notes)).split()[:NOTE_WORDS])}
        if january:
            if not isinstance(d.get("asks"), list):
                raise ValueError('"asks" must be a list of lines')
            read_asks(d["asks"])
            return dict(out, asks=as_list(d["asks"]))
        if "move" not in d:
            raise ValueError('"move" must be there')
        return dict(out, move=read_move(d["move"], self.asks, self.moves))

    def january(self):
        f = self.facts(self.city)
        self.januaries.append((self.date(), f))
        self.log("facts", facts=f, asks=self.answers(self.city, self.asks))
        if self.model and self.month < self.last:
            self.left = dict(zip(("look", "picture", "try"), (LOOKS, PICTURES, TRIALS)))
            d = self.turn(True)
            self.news, self.notes = [], d["notes"]
            self.asks, settings = read_asks(d["asks"])
            self.settings.update(settings)
            self.log("year", asks=d["asks"], reason=d["reason"], notes=d["notes"])

    def quarter(self):
        d = self.turn(False)
        self.news, self.notes = [], d["notes"]
        kind, what = d["move"] or (None, None)
        if kind == "drop":
            self.asks = [a for a in self.asks if a.line != what]
        elif kind == "ask":
            asks, settings = read_asks([what])
            results.add(self.asks, asks)
            self.settings.update(settings)
        self.log("move", kind=kind, move=what, reason=d["reason"], notes=d["notes"])

    def before(self):
        """What happens to the city before he sits down, in a test (governor_test.py)."""

    def play(self):
        os.makedirs(self.dir)
        self.city.start(self.save)
        idle, began = facts.idle(self.city.look("idle")), time.time()
        try:
            self.go()                        # the save is of a December; a year is over when he sits down
            while self.city.history()[-1]["month"]:
                self.go()
            self.before()
            first = self.month
            self.last = first + 12 * self.years
            self.january()
            self.seen, asked = self.city.history()[-1]["people"], self.month
            while self.month < self.last:
                self.go()
                if (self.month - first) % 12 == 0:
                    self.january()
                elif self.model and (self.month >= asked + 3 or self.news and self.month > asked + 1):
                    self.quarter()
                else:
                    continue
                self.seen, asked = self.city.history()[-1]["people"], self.month
            out = stages.finish(self.city, dict(idle=idle, delay=0), dict(facts=[f for _, f in self.januaries], seconds=round(time.time() - began)))
            with open(os.path.join(self.dir, "end.json"), "w") as f:
                json.dump(out, f)
        finally:
            self.city.stop()


# ---- after the game
def read_log(folder):
    with open(os.path.join(folder, "log.jsonl")) as f:
        return [json.loads(x) for x in f]


def tokens(usage):
    return sum(usage.get(k, 0) for k in ("input_tokens", "cache_creation_input_tokens", "cache_read_input_tokens", "output_tokens"))


def marks(folder):
    with open(os.path.join(folder, "end.json")) as f:
        end = json.load(f)
    log, last = read_log(folder), end["facts"][-1]
    asked = [x for x in log if x["what"] == "question"]
    total = sum(tokens(q["usage"]) for q in asked)
    wanted = lambda k: sum(len(q["wants"].get(k, [])) for q in asked)
    say = lambda ok: "met" if ok else "MISSED"
    lines = [os.path.basename(os.path.abspath(folder)),
             "  quality %.1f (75: %s), without work %d%% (under 10: %s), last year %+d Dn (no loss: %s), tokens %d (100,000: %s)" % (
                 last["quality"], say(last["quality"] >= 75), last["out"], say(last["out"] < 10), last["net"], say(last["net"] >= 0), total, say(total <= 1e5)),
             "  quality by year: " + ", ".join("%.1f" % f["quality"] for f in end["facts"]) + "; people " + ", ".join(str(f["people"]) for f in end["facts"]),
             "  sold %s; treasury %s; new idle buildings %d" % (", ".join(str(f["sold"]) for f in end["facts"]), ", ".join(str(f["treasury"]) for f in end["facts"]), end["idle_new"])]
    if asked:
        turns = sum(x["what"] in ("year", "move") for x in log)
        lines.append("  %d turns, %d questions; a turn: %d tokens, %.0f s; cost $%.3f; looks %d, pictures %d, trials %d; answers that could not be used %d; the game took %d s" % (
            turns, len(asked), total / turns, sum(q["seconds"] for q in asked) / turns, sum(q["cost"] or 0 for q in asked), wanted("look"), wanted("picture"), wanted("try"),
            sum(bool(q["wrong"]) for q in asked), end["seconds"]))
    return "\n".join(lines)


def show(folder):
    for x in read_log(folder):
        if x["what"] == "question":
            out = "%s, %d tokens (%d out), %.0f s%s" % (x["answer"], tokens(x["usage"]), x["usage"].get("output_tokens", 0), x["seconds"], "; WRONG: " + x["wrong"] if x["wrong"] else "")
        elif x["what"] == "facts":
            f = x["facts"]
            out = "people %d, quality %.1f, without work %d%%, sold %d, net %+d, treasury %d%s" % (f["people"], f["quality"], f["out"], f["sold"], f["net"], f["treasury"],
                                                                                             "".join("\n    " + a for a in x["asks"]))
        elif x["what"] == "trial":
            f = x["facts"]
            out = "%s: people %d, quality %.1f, without work %d%%, net %+d%s" % ("; ".join(x["asks"]), f["people"], f["quality"], f["out"], f["net"], "".join("\n    " + a for a in x["said"]))
        elif x["what"] in ("year", "move"):
            continue
        else:
            out = "%s" % (x.get("text", x)[:300] if isinstance(x.get("text", x), str) else x)
        print("%s %s: %s" % (x["date"], x["what"], out))


def sheet(out, folders):
    with tempfile.TemporaryDirectory(prefix="c3-shots.") as d:
        tiles = []
        for i, folder in enumerate(folders):
            with open(os.path.join(folder, "end.json")) as f:
                end = json.load(f)
            png, last = os.path.join(d, "%d.png" % i), end["facts"][-1]
            if stages.shoot(png[:-4], os.path.join(os.path.abspath(folder), "city", "snap-end.svx"), png):
                tiles.append(dict(png=png, box=end["box"], text="%s: %d people, quality %.1f, %d%% without work, %+d Dn last year" % (
                    os.path.basename(os.path.abspath(folder)), last["people"], last["quality"], last["out"], last["net"])))
        subprocess.run([stages.CAIRO_PYTHON, "-I", os.path.join(HERE, "steward", "sheet.py"), out], input=json.dumps(tiles), text=True, check=True)
    print("%s (%d of %d cities)" % (out, len(tiles), len(folders)))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["play", "marks", "show", "sheet"])
    ap.add_argument("paths", nargs="+")
    ap.add_argument("--save", default=os.path.join(stages.FIXTURES, "6-grown.svx"))
    ap.add_argument("--years", type=int, default=5)
    ap.add_argument("--mind", choices=["claude", "fake", "none"], default="claude")
    ap.add_argument("--model", default=om.SETTINGS["model"])
    a = ap.parse_args()
    if a.what == "play":
        model = {"claude": om.Claude, "fake": Fake, "none": lambda s: None}[a.mind](dict(om.SETTINGS, model=a.model, **EFFORT))
        Course(a.paths[0], a.save, a.years, model).play()
    if a.what in ("play", "marks"):
        print("\n".join(map(marks, a.paths)))
    elif a.what == "show":
        show(a.paths[0])
    else:
        sheet(a.paths[0], a.paths[1:])


if __name__ == "__main__":
    main()
