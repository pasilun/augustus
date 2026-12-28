"""The new governor's asks and the new steward in the opponent's city beside the player's game (setting "governor": "new", LAYERS-PLAN.md 2.5).
opponent.py plays the months; here a month is a month of governor.py's Course, in the background game that is open just then.
What the governor's side uses, with `own` the folder of one of the player's games (Mind.own), between two plays:
  set_asks(own, lines, settings, add)   his decision; ValueError names the line that can't be read, and nothing is changed
  drop_ask(own, line)                   one ask less
  state(own)                            asks, settings, news and what was seen last, see NEW; no game is started
All of it lives in memory.pickle, which is kept with the player's saves and comes back with them."""
import copy, json, os, pickle, traceback
import governor
from ap import loop
from steward import results
from steward.city import City

ARGS = ["--no-districts", "--off", ",".join(loop.RESTING)]       # as City.start has them
NEW = {"asks": [], "settings": {}, "goods": {}, "last_goods": {}, "news": [], "seen": None,      # as in Course
       "januaries": [],         # (date, facts) of each January
       "january_sales": [],     # governor.sales() of the year that ended then
       "now": None}             # after the last month played: month, date, today (a column for governor.table), said (the answers), waits, sales


class LiveCity(City):
    """The city in the open background game; loop.c3_call leads there while opponent.py plays."""
    def __init__(self, run, game):
        super().__init__(run)
        self.game, self.stepped = game, False

    def start(self, *_, **__):
        raise RuntimeError("opponent.py starts and ends this game")
    stop = start

    def step(self, month):
        self.stepped = True
        self.said = self.game.call(self.env, "advance", "1", "quiet")


class Live(governor.Course):
    """One play of opponent.py: the months between the start and the end of a background game."""
    def __init__(self, run, memory):
        super().__init__(run, None, 0, None)
        self.month = memory["months"]
        vars(self).update(copy.deepcopy({**NEW, **(memory.get("governor") or {})}))

    def advance(self, game):
        """In place of the loop's own advance: the steward's round, then the month passes. A fault of his must not stop the player's game."""
        self.city, self.month_before = LiveCity(self.dir, game), self.month
        try:
            self.go()
            if self.city.history()[-1]["month"] == 0:
                self.januaries.append((self.date(), self.facts(self.city)))
                self.january_sales = self.sales(self.last_goods, 1, "last year")
        except (LookupError, TypeError, ValueError, AttributeError, ArithmeticError):
            self.fault()
            if not self.city.stepped:
                self.city.step(self.month_before + 1)
            self.month = self.month_before + 1
        return self.city.said

    def fault(self):
        with open(os.path.join(self.dir, "steward-faults.jsonl"), "a") as f:
            f.write(json.dumps({"month": self.month, "fault": traceback.format_exc()}) + "\n")

    def sales(self, goods, year, when):
        return governor.sales(goods, {g: results.made(self.city, g)[year] for g in goods}, when)

    def look_round(self):
        """What the governor may want to know when no game is open. The asks are copies: a figure read twice in a month would count twice."""
        try:
            self.now = {"month": self.month, "date": self.date(), "today": self.today(), "said": self.answers(self.city, copy.deepcopy(self.asks)),
                        "waits": governor.waits(self.city), "sales": self.sales(governor.goods_sold(self.city.look("routes")), 0, "so far this year")}
        except (LookupError, TypeError, ValueError, AttributeError, ArithmeticError):
            self.fault()

    def keep(self):
        return {k: getattr(self, k) for k in NEW}


# ---- from the governor
def state(own):
    import opponent
    return {**copy.deepcopy(NEW), **(opponent.load_memory(own, None).get("governor") or {})}


def change(own, **values):
    import opponent
    memory = opponent.load_memory(own, None)
    memory["governor"] = {**copy.deepcopy(NEW), **(memory.get("governor") or {}), **values}
    os.makedirs(own, exist_ok=True)
    opponent.write_whole(os.path.join(own, "memory.pickle"), pickle.dumps(memory))


def set_asks(own, lines, settings=None, add=False):
    """His asks from now on; add: beside those he has. "tax N" and "wages N" may stand among the lines or in `settings`."""
    asks, more = governor.read_asks(lines)
    was = state(own)
    change(own, asks=results.add(was["asks"], asks) if add else asks, settings={**was["settings"], **more, **(settings or {})})


def drop_ask(own, line):
    change(own, asks=[a for a in state(own)["asks"] if a.line != line])
