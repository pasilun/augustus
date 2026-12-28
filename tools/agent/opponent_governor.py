"""The governor of governor.py beside the player's game (setting "governor": "new", LAYERS-PLAN.md 2.5b), in place of opponent_mind's two questions.
Each January he sets the year (no move against the rival then); each quarter, or when something happens, he makes one move or none, in his city or against
the rival. A turn runs in a thread of its own: only his city waits. What he sees of his city was read when its last month was played; a second game, on a copy
of his save, is started only when he asks to see something, and ended with the turn. His notebook and what he may still look at are in mind.json, his asks in
memory.pickle; both come back with the player's saves. In the folder of his game: mind.jsonl (every question) and governor/ (log.jsonl for governor.py show)."""
import contextlib, json, os, re, shutil, subprocess, threading, time
import governor, opponent_steward
import opponent_mind as om
from steward.city import City

LEFT = dict(zip(("look", "picture", "try"), (governor.LOOKS, governor.PICTURES, governor.TRIALS)))
KEPT = ("steward.json", "failed.json")      # what the steward remembers


# With a rival who is really there: the rules both governors play by, without the line on the steward, which the page has.
SYSTEM = governor.SYSTEM + "\n# The war\n\nThe rival is there, and the rules are the same for both of you. Both things count: the game is won by taking the other's city, " \
    "and a strong city, as the page describes it, is what carries that.\n\n" + om.RULES.replace("\n- Your steward runs your city's daily business.", "")


def ago(months):
    return "this month" if months < 1 else "1 month ago" if months == 1 else "%d months ago" % months


def armies_text(state, view):
    """How it stands now with the armies, from the events he was told of and his own military screen: his notebook may be older."""
    e = state.get("army")
    if not e:
        say = ["No army of the rival's has been seen on its way to you."]
    elif e["kind"] == "army_seen":
        say = ["The rival's army, about %s men, was seen marching towards you %s. No battle with it has been reported since." % (e["men"], ago(view["at"] - e["at"]))]
    else:
        say = ["The rival's army that came has left: the battle at your city was over %s, and none of its men are in your city. No other has been seen since." % ago(view["at"] - e["at"])]
    m = re.search(r"(\d+) soldiers \((\d+) in the city\)", state.get("military", ""))
    if m:
        out = int(m[1]) - int(m[2])
        say.append("Your own soldiers: %s, " % m[1] + ("all of them home." if not out else "%s of them home and %d away, in the Emperor's service or sent against the rival." % (m[2], out)))
    return "How the armies stand today: " + " ".join(say)


class Gone(Exception):
    """The turn ends without a decision: the player loaded a game, the program ends, a limit is reached or the account doesn't answer."""


class LookCity(City):
    """The second game. It is never killed under a call, which would wait for minutes: each call first asks whether the turn still counts."""
    def __init__(self, folder, over):
        super().__init__(folder)
        self.over = over

    def check(self):
        if self.over.is_set():
            raise Gone("stopped")

    def look(self, *a):
        self.check()
        return super().look(*a)

    def order(self, orders):
        self.check()
        return super().order(orders)

    def wait_for(self, month, seconds=200):
        end = time.time() + seconds
        while True:
            self.check()
            try:
                return super().wait_for(month, .2)
            except RuntimeError:
                if time.time() > end:
                    raise


class Seat(governor.Course):
    """One turn of his."""
    system = SYSTEM

    def __init__(self, mind, view, save):
        own = mind.own
        super().__init__(os.path.join(own, "governor"), save, 0, self)
        os.makedirs(self.dir, exist_ok=True)
        self.mind, self.real, self.own, self.when, self.over = mind, mind.model, own, view["date"], threading.Event()
        his = opponent_steward.state(own)
        self.now, self.asks, self.settings, self.januaries, self.january_sales = (his[k] for k in ("now", "asks", "settings", "januaries", "january_sales"))
        self.month, self.notes, self.left, self.city, self.kind = self.now["month"], mind.state["notes"], dict(mind.state["left"]), None, None
        self.news = [om.event_text(e) for e in mind.state["news"]] + his["news"]
        self.rival = "\n".join([view["neighbour"] or "Nothing is heard of him.", armies_text(mind.state, view)] + [s for s in [om.spied_text(mind.state, view).strip()] if s] +
                               (["Your moves against him so far:", om.past_text(mind.state["past"])] if mind.state["past"] else []))
        self.counts = len(mind.state["news"]), len(his["news"])      # what this turn has read
        self.cities = []

    def date(self):
        return self.when

    def figures(self, january):
        rows = [(d, f, {}) for d, f in self.januaries[-3 if january else -1:]]
        if january and rows:
            return rows, self.now["waits"] + self.january_sales
        return rows + [self.now["today"]], self.now["waits"] + self.now["sales"]

    def came(self):
        return self.now["said"]

    # ---- the model
    def ask(self, kind, system, text, moves, pictures=()):
        m, began = self.mind, time.monotonic()
        if self.over.is_set():
            raise Gone("stopped")
        if m.spent() >= m.s[kind + "_limit"] or om.over_total(m.s):
            raise Gone("the limit was reached in the middle of a turn")
        try:
            a = self.real.ask(kind, system, text, moves, pictures)
        except Exception as e:              # whatever goes wrong there, his city goes on
            a = {"error": "%s: %s" % (type(e).__name__, e), "cost": m.s[kind + "_budget"], "guessed": True}
        with open(os.path.join(os.path.dirname(self.own), "costs.jsonl"), "a") as f:
            f.write(json.dumps({"time": time.time(), "kind": kind, "cost": a["cost"]}) + "\n")
        self.answered_by = a.get("answered_by") or om.model_for(m.s, kind) if self.real.name == "claude" else self.real.name
        if self.over.is_set():
            raise Gone("stopped")
        if a.get("error") and m.s["limit_minutes"] and om.NOT_SERVED.search(a["error"]):
            self.log("question", kind=kind, question=text, answer=None, wrong=a["error"], seconds=round(time.monotonic() - began, 1), cost=a["cost"], usage={}, wants={})
            raise Gone("closed: " + a["error"])
        return a

    def log(self, what, **more):
        super().log(what, **more)
        if what == "question":              # as opponent_mind.py keeps them, for the report
            with open(os.path.join(self.own, "mind.jsonl"), "a") as f:
                f.write(json.dumps(dict(more, time=time.strftime("%F %T"), date=self.date(), month=self.month, model=self.answered_by)) + "\n")

    # ---- the second game
    def another(self, name):
        city = LookCity(os.path.join(self.dir, name), self.over)
        self.cities.append(city)
        return city

    def see(self, want):
        try:
            if not self.city:
                city = self.another("look")
                city.start(self.save)
                for name in KEPT:
                    with contextlib.suppress(FileNotFoundError):
                        shutil.copyfile(os.path.join(self.own, "run", name), city.path(name))
                self.city = city
            if want.get("try") and not self.januaries:
                self.januaries = [self.now["today"][:2]]
            return super().see(want)
        except (RuntimeError, OSError, LookupError, subprocess.SubprocessError) as e:
            self.log("not seen", error="%s: %s" % (type(e).__name__, e))
            return "What you asked to see could not be shown.", []

    def close(self):
        for city in self.cities:
            city.stop()
            shutil.rmtree(city.dir, ignore_errors=True)
        with contextlib.suppress(FileNotFoundError):
            os.remove(self.save)


def date_text(at):
    return "%s %d %s" % (om.MONTHS[at % 12], abs(at // 12), "BC" if at < 0 else "AD")


def end_leftovers(folder):
    """A program that was killed outright left its second game behind."""
    for name in os.listdir(folder) if os.path.isdir(folder) else []:
        if os.path.isdir(os.path.join(folder, name)) and name.startswith(("look", "try-")):
            City(os.path.join(folder, name)).stop()
            shutil.rmtree(os.path.join(folder, name), ignore_errors=True)


class Governor(om.Mind):
    def __init__(self, who, folder, settings=None, model=None):
        s = {**om.SETTINGS, **governor.EFFORT, **(settings or {})}
        self.make = lambda: model or {"claude": om.Claude, "fake": governor.Fake}[who](s)
        super().__init__(who, folder, s, self.make())
        self.leaving = None                 # the thread of a turn that no longer counts

    def use(self, own):
        if own != self.own:
            super().use(own)
            for k, v in {"left": LEFT, "home_news": 0}.items():
                self.state.setdefault(k, v if isinstance(v, int) else dict(v))
            self.state["plan"], self.shift = None, None     # (a plan is of the old governor)
            end_leftovers(os.path.join(own, "governor"))

    # ---- called by follow
    def turn_is(self, own, turn, lock):
        if self.call and (turn != self.turn or own != self.own):
            self.leave()
        super().turn_is(own, turn, lock)

    def leave(self):
        self.call["seat"].over.set()
        self.model.stop()
        self.leaving, self.model = self.call["thread"], self.make()

    def holds(self, own):
        if self.leaving:                    # it may still speak with its game, over what his city's months use too
            if self.leaving.is_alive():
                return True
            self.leaving = None
        return super().holds(own)

    def happened(self, e):
        if e["kind"] == "army_seen" or e["kind"] == "battle_over" and e.get("where") == "home":
            self.state["army"] = {"kind": e["kind"], "men": e.get("men", "an unknown number of"), "at": self.view["at"]}
        super().happened(e)

    def how(self, months):
        return None, 3

    def played(self, result, screens):
        st, news = self.state, len(opponent_steward.state(self.own)["news"])
        st["screens"], st["played"], st["treasury"] = {"status": screens.get("status") or "-"}, result["months"], result["treasury"]
        st["military"] = " ".join(screens.get("military", "").split())[:300]
        if news > st["home_news"] and "small" not in st["queue"] and self.view and st["event_month"] != self.view["at"]:
            st["event_month"] = self.view["at"]
            st["queue"].append("small")
        st["home_news"] = news
        self.save()

    def read(self):
        """The view in his own calendar: his city is in another year and month than the player's, and his years are counted there. Nothing before his first month."""
        view, now = super().read(), opponent_steward.state(self.own)["now"] if self.shift is None else None
        if not view or self.shift is None and not now:
            return None
        if self.shift is None:
            self.shift = om.parse_date(now["date"]) + view["month"] - now["month"] - view["at"]
        for e in view["events"]:
            at = om.parse_date(e.get("from"))
            if at is not None:
                e["from"] = date_text(at + self.shift)
        at = view["at"] + self.shift
        return dict(view, at=at, date=date_text(at))

    # ---- questions and answers
    def ask(self, kind, wrong=None):
        if not self.may_ask(kind):
            return
        if not opponent_steward.state(self.own)["now"]:
            self.note("no %s question: his city could not be read" % kind)
            return self.done(kind)
        save = os.path.join(self.own, "look.svx")
        with self.lock():
            shutil.copyfile(os.path.join(self.folder, os.path.basename(self.own)), save)
        seat = Seat(self, self.view, save)
        january = kind == "yearly"
        if january:
            seat.left = dict(LEFT)
        else:
            seat.moves = self.view["moves"]
        call = {"kind": kind, "seat": seat, "date": self.view["date"], "own": self.own, "out": None, "gone": None}

        def run():
            try:
                call["out"] = seat.turn(january)
            except Exception as e:
                call["gone"] = str(e) if isinstance(e, Gone) else "%s: %s" % (type(e).__name__, e)
            finally:
                seat.close()
        call["thread"] = threading.Thread(target=run, daemon=True)
        self.call = call
        call["thread"].start()

    def done(self, kind):
        """January's decision is the quarter's too, and all the news stood in it."""
        if kind == "yearly":
            self.state["queue"] = [k for k in self.state["queue"] if k != "small"]
            self.state["quarter"] = max(self.state["quarter"], self.view["at"] // 3)
        super().done(kind)

    def answered(self, call):
        kind, seat, d, st = call["kind"], call["seat"], call["out"], self.state
        self.look()                         # months may have passed meanwhile
        if call["gone"]:
            if call["gone"].startswith("closed: "):
                return self.close(call["gone"][8:])
            self.note("%s question without an answer, his steward goes on with the asks he has: %s" % (kind, call["gone"]))
            return self.done(kind)
        st["left"] = seat.left
        if d.get("failed"):
            self.note("%s question without a usable answer, his steward goes on with %s" % (kind, "what could be read of it" if d.get("asks") else "the asks he has"))
            if not d.get("asks"):
                return self.done(kind)
        events, home = seat.counts
        his = opponent_steward.state(self.own)
        st["news"], news = st["news"][events:], his["news"][home:]
        st["home_news"] = len(news)
        entry = {"date": call["date"], "reason": d["reason"] or "(no usable answer)", "notes": d["notes"] if d["notes"] != st["notes"] else ""}
        st["notes"] = d["notes"]
        if kind == "yearly":
            st["book"].append(dict(entry, kind="year", asks=[om.clean(x, 120) for x in d["asks"]], came=seat.came() if his["asks"] else []))
            opponent_steward.set_asks(self.own, d["asks"])
        else:
            what, line = d["move"] or (None, None)
            if what == "rival":
                self.order(dict(d, move=line), call)
                st["book"][-1]["notes"] = entry["notes"]
            else:
                if what == "ask":
                    opponent_steward.set_asks(self.own, [line], add=True)
                elif what == "drop":
                    opponent_steward.drop_ask(self.own, line)
                st["book"].append(dict(entry, kind="quarter", what={"ask": "he asks his steward for one thing more: %s", "drop": "he drops an ask: %s"}[what] % line if what else "he changes nothing"))
        seat.log("decided", entry=st["book"][-1])
        lines = [a.line for a in opponent_steward.state(self.own)["asks"]]
        said = [next((s for s in his["now"]["said"] if s.startswith(x + ":") and kind == "small"), x + ": not begun") for x in lines]
        opponent_steward.change(self.own, news=news, seen=his["now"]["today"][1]["people"], now=dict(his["now"], said=said))
        self.done(kind)

    def stop(self):
        if self.call:
            self.leave()
        self.model.stop()
        if self.leaving:
            self.leaving.join(10)
            if self.leaving.is_alive() and self.own:
                end_leftovers(os.path.join(self.own, "governor"))
