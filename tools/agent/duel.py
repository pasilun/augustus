#!/usr/bin/env python3
"""duel.py: a long test game without a human, model against model (FORK.md "11.6z k7").
  duel.py PLAYER.svx OPPONENT.svx --years N --out DIR [--mind claude|fake] [--seed N] [--max-usd X]
  duel.py --again --years N --out DIR [--mind ...] [--max-usd X]     goes on from the last checkpoint (one every three months)
  --mind-player MODEL, --mind-opponent MODEL: the model in each chair. Exit code 3: a model didn't answer, the game is paused
  duel.py --sum DIR                                                 the summary
The player's city is played by the autopilot in the background game with FORK_DUEL set, a month at a time; his own model may send
legions, call them home, hurt the opponent's trade or send a spy. The opponent is opponent.py follow --mind, as in opponent.sh. After each month the player's
game waits until the opponent has done his. The given saves are copied and never changed. Everything goes to DIR, the lines to
DIR/duel.jsonl. C3_DATA: the Caesar III files (default ~/c3game), only read."""
import argparse, contextlib, hashlib, json, os, re, shutil, signal, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import opponent, opponent_mind as om
from ap import loop

UNANSWERED = 3                                 # questions in a row of one side without a usable answer: the game pauses
KEPT = ("game/visit", "program", "player")      # what a checkpoint holds
CHECKPOINT_MONTHS = 3
MINUTES_A_YEAR = 11                             # of a player's real time
QUIET = {"Your legions march", "Your legions have arrived", "While you were away", "Your legions return"}   # no question for these

SYSTEM = "You are the governor of a Roman city in a game. You decide as this governor would, from what is in front of you and " \
    "nothing else. You answer with one JSON object and no other text.\n" \
    "You are an arms dealer: more than half of what you sell abroad is weapons, often four fifths. You keep little grain in store, " \
    "for years. You let Rome's goodwill sink while you build and win it back in a rush when you need it. You spend down to the last " \
    "coin to finish what you have begun. You mostly take the safe way. You have never had a rival; how you treat one is up to you."
def event_text(e):
    if e.get("kind") in ("letter", "letter_now"):
        return "%s, a letter, \"%s\": %s" % (om.clean(e.get("date", ""), 20), om.clean(e.get("title", ""), 100), om.clean(e.get("text", "")))
    if e.get("kind") == "battle":
        return "Your men are fighting in the rival's city: %s of the %s who came still stand after %s months." % (
            e.get("standing"), e.get("came"), e.get("months"))
    return om.event_text(e) if e.get("kind") == "treasury_fell" else None


def known_move(m):
    if m.get("kind") == "home" and om.number(m.get("n")):
        return {"n": m["n"], "kind": "home"}
    return om.known_move(m) if m.get("kind") in ("attack", "raid", "squeeze", "blockade", "spy") else None


def move_text(m):
    return "%d. Call your men home. Without this they fight on." % m["n"] if m["kind"] == "home" else om.move_text(m)


class PlayerMind(om.Mind):
    system = SYSTEM             # the rules are the opponent's, word for word
    event_text, known_move, move_text = staticmethod(event_text), staticmethod(known_move), staticmethod(move_text)


class PlayerGame(opponent.Game):
    folder = None

    def environment(self, env):
        env.pop("FORK_OPPONENT_MEANS")          # that file is the opponent's
        home = os.path.join(self.folder, "home")
        return dict(env, C3_DATA=self.folder, HOME=home, XDG_CONFIG_HOME=home, XDG_DATA_HOME=home, FORK_DUEL=str(os.getpid()),
                    FORK_AI_PROVIDER="mock")


MODEL = "claude-opus-5-6"           # for test games; a player's own game has opponent_mind.SETTINGS


class Paused(Exception):
    """The model of one side doesn't answer any more."""


def at_of(r):
    return r["year"] * 12 + r["month"]


def date_of(year, month):
    return "%s %d %s" % (om.MONTHS[month], abs(year), "BC" if year < 0 else "AD")


def lay_out(data, folder, features=None):
    """The game's files as links, what it may write as copies; no saves, settings or keys (as opponent.sh)."""
    os.makedirs(os.path.join(folder, "home"))
    for n in os.listdir(data):
        f, low = os.path.join(data, n), n.lower()
        if low.endswith((".svx", ".sav", ".jsonl", ".exe", ".dll", ".dylib", ".app", ".lock")) or low in (
                "visit", "config", "savegames", "screenshots", "features.json", "keys.json", "app"):
            continue
        if os.path.isdir(f) or low.endswith((".555", ".sg2", ".smk", ".eng", ".map", ".mapx")):
            os.symlink(f, os.path.join(folder, n))
        elif os.path.getsize(f) < 5000000:
            shutil.copyfile(f, os.path.join(folder, n))
    if features:
        os.makedirs(os.path.join(folder, "visit"))
        with open(os.path.join(folder, "features.json"), "w") as f:
            json.dump(features, f)


class Duel:
    def __init__(self, a):
        self.a, self.dir = a, os.path.abspath(a.out)
        p = lambda *x: os.path.join(self.dir, *x)
        self.game, self.visit, self.program, self.player = p("game"), p("game", "visit"), p("program"), p("player")
        self.city, self.own, self.log = p("player", "city.svx"), p("player", "city"), p("duel.jsonl")
        self.st, self.follow, self.mind = None, None, None
        self.unanswered = {"player": 0, "opponent": 0}

    # --- files
    def begin(self):
        if os.path.exists(self.dir) and os.listdir(self.dir):
            sys.exit("duel.py: %s is not empty; --again goes on with it" % self.dir)
        data = os.path.realpath(os.environ.get("C3_DATA") or os.path.expanduser("~/c3game"))
        os.makedirs(self.program); os.makedirs(self.player)
        start = os.path.join(self.dir, "opponent-start.svx")
        shutil.copyfile(self.a.saves[1], start); shutil.copyfile(self.a.saves[0], self.city)
        lay_out(data, self.game, {"opponent": True, "opponent_decides": True, "opponent_save": start})
        lay_out(data, os.path.join(self.dir, "data"))
        self.st = {"months": 0, "at": None, "at0": None, "letters": [], "event": 0, "read": {}, "lines": 0, "seconds": 0.0, "last": {}, "trip": None}
        self.checkpoint()

    def again(self):
        c = os.path.join(self.dir, "checkpoint")
        if not os.path.isdir(c):
            sys.exit("duel.py: no checkpoint in " + self.dir)
        for n in KEPT:
            to = os.path.join(self.dir, n)
            costs = os.path.join(to, "costs.jsonl")         # money spent stays spent
            spent = open(costs).read() if os.path.exists(costs) else None
            shutil.rmtree(to, ignore_errors=True)
            shutil.copytree(os.path.join(c, n), to)
            if spent is not None:
                with open(costs, "w") as f:
                    f.write(spent)
        with open(os.path.join(self.player, "duel.json")) as f:
            self.st = json.load(f)
        if os.path.exists(self.log):
            os.truncate(self.log, self.st["lines"])

    def checkpoint(self):
        """Only between two months, when both sides rest."""
        self.st["lines"] = os.path.getsize(self.log) if os.path.exists(self.log) else 0
        with open(os.path.join(self.player, "duel.json"), "w") as f:
            json.dump(self.st, f)
        c = os.path.join(self.dir, "checkpoint")
        shutil.rmtree(c + ".new", ignore_errors=True)
        for n in KEPT:
            shutil.copytree(os.path.join(self.dir, n), os.path.join(c + ".new", n), ignore=shutil.ignore_patterns("game.pid", "*.lock", "busy", "*.new"))
        shutil.rmtree(c, ignore_errors=True)
        os.rename(c + ".new", c)

    def line(self, what, /, **more):
        with open(self.log, "a") as f:
            f.write(json.dumps({"type": what, "date": self.st["date"], "at": self.st["at"], **more}) + "\n")

    # --- the game
    def tool(self, game, arg):
        text = game.call(None, "duel", arg)
        try:
            r = json.loads(text)
        except ValueError:
            raise opponent.GameGone("duel %s: %s" % (arg, text[:200])) from None
        if not r["battle"]:
            if self.st["at0"] is None:          # the letters of the time before are no news
                self.st["at0"] = at_of(r)
                self.st["letters"] = [[l["id"], l["year"], l["month"], l["title"]] for l in r["letters"]]
            self.st["at"], self.st["date"] = at_of(r), date_of(r["year"], r["month"])
            self.letters(r)
        return r

    def letters(self, r):
        """New ones only. A letter's number is given once in a game; the save keeps it."""
        for l in sorted(r["letters"], key=lambda l: l["id"]):
            key = [l["id"], l["year"], l["month"], l["title"]]
            if key in self.st["letters"]:
                continue
            self.st["letters"].append(key)
            self.st["event"] += 1
            kind = "letter" if l["title"] in QUIET else "letter_now"
            self.news.append({"n": self.st["event"], "kind": kind, "date": date_of(l["year"], l["month"]), "title": l["title"],
                              "text": l["text"].replace("@P", " ")})
            self.line("letter", title=l["title"], text=l["text"])
            back = re.search(r"Of the \d+ soldiers you sent .* (\d+) have come home", l["text"])
            if back and self.st["trip"] is not None:
                self.line("return", side="player", men=self.st["trip"], letter=int(back[1]), adds_up=int(back[1]) == self.st["trip"])

    def his_means(self, r):
        try:
            with open(os.path.join(self.visit, r["his"]["file"] + ".legions")) as f:
                d = json.load(f)
            return d["treasury"], sum(l["men"] for l in d["legions"])
        except (OSError, ValueError, KeyError):
            return None, None

    def frame(self, game):
        """What a player's game does between two months, with the battle in the opponent's city if one is due."""
        before = self.st.get("his") or {}
        waiting_home = self.his_means({"his": before})[1] if before else None      # before his legions are back in their forts
        r = self.tool(game, "frame")
        for _ in range(8):
            if not r["battle"]:
                break
            came = r["came"]
            while r["battle"]:
                months = r["fought_months"]
                if months and self.ask_player(game, None, r):
                    survivors = self.tool(game, "home")
                    why = "called home"
                else:
                    survivors, why = self.tool(game, "battle"), "rule"
                r = survivors
            e = r["expedition"]
            self.line("battle", side="player", sent=self.st["trip"], came=came, left=e["men"], ended=why,
                      adds_up=came <= self.st["trip"] and e["men"] <= came)     # some may fall at home on their way out
            self.st["trip"] = e["men"]          # for the letter when they are back
            r = self.tool(game, "frame")
        his, (money, men) = r["his"], self.his_means(r)
        if before.get("phase") == 2 and his["phase"] != 2:
            self.line("battle", side="opponent", sent=before["sent"], left=his["men"], ended="over")
        if before.get("phase") == 4 or (before.get("phase") == 3 and his["phase"] in (0, 4)):
            if his["phase"] == 0 and waiting_home is not None and men is not None:
                self.line("return", side="opponent", men=before["men"], home_before=waiting_home, home_after=men,
                          adds_up=men == waiting_home + before["men"])
        self.st["his"] = {**his, "home": men, "treasury": money}
        for side, now in r["raids"].items():    # loads, all raids together
            if now != self.st.get("raids", {}).get(side, dict.fromkeys(now, 0)):
                self.line("raid", side=side, **now, adds_up=now["home"] + now["carried"] <= now["taken"] and now["stored"] <= now["home"])
        self.st["raids"] = r["raids"]
        return r

    # --- the opponent's program
    def start_follow(self):
        for n in ("clock", "view", "orders", "idle"):
            with contextlib.suppress(FileNotFoundError):
                os.remove(os.path.join(self.visit, n))
        env = dict(os.environ, C3_DATA=os.path.join(self.dir, "data"))
        out = open(os.path.join(self.dir, "program.log"), "a")
        self.follow = subprocess.Popen([sys.executable, os.path.join(HERE, "opponent.py"), "follow", self.visit, self.program, "--idle",
                                        "--mind", self.a.mind, "--mind-settings", os.path.join(self.dir, "his-settings.json")],
                                       env=env, stdout=out, stderr=out, stdin=subprocess.DEVNULL)

    def wait_for_him(self, game, r):
        """Until he has played up to the clock and answered all that is due; an order of his is carried out at once."""
        for _ in range(12):
            start = time.monotonic()
            while True:
                if self.follow.poll() is not None:
                    raise opponent.GameGone("the opponent's program ended, see program.log")
                with contextlib.suppress(OSError, ValueError, KeyError):
                    with open(os.path.join(self.visit, "idle")) as f:
                        idle = json.load(f)
                    if idle["month"] >= r["his"]["clock"] and idle["view"] == opponent.digest(os.path.join(self.visit, "view")):
                        break
                if time.monotonic() - start > 900:
                    raise opponent.GameGone("the opponent's program did not finish a month in 15 minutes")
                time.sleep(0.005)
            self.questions("opponent", idle["own"])
            if not idle["order"]:
                return r
            money, men = self.his_means(r)
            r = self.frame(game)
            with open(os.path.join(self.visit, "orders")) as f:
                order = json.load(f)
            with open(os.path.join(self.visit, "view")) as f:
                answer = json.load(f)["answer"]
            if not answer or answer["order"] != order["order"]:
                return r                        # his city could not be opened: the game tries again next month
            money2, men2 = self.his_means(r)
            paid, went = order.get("price", 0) if answer["ok"] else 0, r["his"]["sent"] if order["kind"] in om.ARMY and answer["ok"] else 0
            self.line("move", side="opponent", kind=order["kind"], ok=answer["ok"], text=answer["text"], paid=paid, men=went,
                      adds_up=money is not None and money - paid == money2 and men - went == men2)
        return r

    # --- the player's model
    def write_view(self, r, moves, answer=None):
        self.view = {"month": self.months, "turn": "duel", "date": self.st["date"], "neighbour": self.neighbour, "events": self.news[-20:],
                     "moves": moves, "answer": answer}
        om.Mind.write(os.path.join(self.player, "view"), self.view)

    def moves_now(self, r):
        moves = []
        if r["legions"] and not r["expedition"]["phase"]:
            moves += [{"kind": k, "months": 3, "legions": r["legions"]} for k in om.ARMY]
        moves += r["trade_moves"]
        if r["spy_open"]:
            moves.append({"kind": "spy", "price": 300})
        return [{"n": i + 1, **m} for i, m in enumerate(moves)]

    def ask_player(self, game, r, battle=None):
        """All that is due for him now. During a battle only: go on, or home (returns True)."""
        if battle:
            self.st["event"] += 1
            self.news.append({"n": self.st["event"], "kind": "battle", "standing": battle["standing"], "came": battle["came"],
                              "months": battle["fought_months"]})
            moves = [{"n": 1, "kind": "home"}]
        else:
            e = r["expedition"]
            self.neighbour = "On the empire map: %s, governed by your rival.%s%s" % (r["rival_city"],
                {1: " %d of your soldiers are on the march there, %d months to go." % (e["men"], e["months_left"]),
                 3: " %d of your soldiers are coming home from there, %d months to go." % (e["men"], e["months_left"])}.get(e["phase"], ""),
                " Your spy reports in %d months." % r["spy_months"] if r["spy_months"] > 0 else "")
            moves = self.moves_now(r)
        self.write_view(r, moves)
        home = False
        for _ in range(8):
            while self.mind.holds(self.own):
                time.sleep(0.005)
            self.questions("player", self.own)
            waiting = self.mind.state["waiting"]
            if not waiting:
                if not self.mind.state["queue"]:
                    break
                continue
            with open(os.path.join(self.player, "orders")) as f:
                order = json.load(f)
            ok, text, more = True, "", {}
            if battle:
                home, text, moves = True, "They are called home.", []
            else:
                money = r["treasury"]
                if order["kind"] in om.ARMY:
                    asked = sum(l["men"] for l in r["legions"] if l["id"] in order["legions"])
                    r = self.tool(game, ("send " if order["kind"] == "attack" else "raid ") + " ".join(map(str, order["legions"])))
                    ok, text = r["result"] > 0, "%d men are on the march." % r["result"]
                    more = {"men": r["result"], "adds_up": r["result"] == asked}
                    self.st["trip"] = r["result"]
                elif order["kind"] in ("squeeze", "blockade"):
                    r = self.tool(game, "trade %s %d %d" % (order["kind"], order["route"], order.get("resource", 0)))
                    ok, text = r["result"] > 0, "%d Dn paid. It begins in 2 months." % r["result"] if r["result"] > 0 else "The merchants refuse."
                    more = {"paid": r["result"], "adds_up": money - r["treasury"] == r["result"]}
                else:
                    r = self.tool(game, "spy")
                    ok, text = r["result"] > 0, "300 Dn paid. He reports in 3 months."
                    more = {"paid": 300, "adds_up": money - r["treasury"] == 300}
                moves = self.moves_now(r)
            self.line("move", side="player", kind=order["kind"], ok=ok, text=text, **more)
            self.write_view(r, moves, {"order": order["order"], "ok": ok, "text": text})
        return home

    def questions(self, side, own):
        """What was asked and answered since the last look, from the side's own book."""
        path = os.path.join(own, "mind.jsonl")
        if not os.path.exists(path):
            return
        with open(path, "rb") as f:
            f.seek(self.st["read"].get(side, 0))
            data = f.read()
        self.st["read"][side] = self.st["read"].get(side, 0) + len(data)
        for x in data.splitlines():
            q = json.loads(x)
            self.unanswered[side] = 0 if not q["wrong"] else self.unanswered[side] + bool(q["second"])
            if self.unanswered[side] >= UNANSWERED:
                raise Paused("the %s's model gave no usable answer to %d questions in a row: %s" % (side, UNANSWERED, q["wrong"]))
            u = q["used"] or {}
            m = u.get("move")
            answer = u.get("aim") if q["kind"] == "yearly" else (m["kind"] if m else "none")
            self.line("question", side=side, kind=q["kind"], answer=answer, reason=u.get("reason"), notes=u.get("notes"),
                      orders=len(u.get("orders", [])), cost=q["cost"], seconds=q["seconds"], wrong=q["wrong"])

    # --- a month
    def between(self, game, screens):
        if loop.ACTLOG[0]:
            loop.ACTLOG[0].flush()
        self.mind.played({"months": self.months, "treasury": loop.hist_last(os.path.join(self.own, "run")).get("treasury")}, screens)
        r = self.frame(game)
        if not r.get("taken"):
            r = self.wait_for_him(game, r)
        if not r.get("taken"):
            self.ask_player(game, r)
            r = self.tool(game, "state")
        self.taken = r.get("taken")
        mine = loop.hist_last(os.path.join(self.own, "run"))
        his = loop.hist_last(os.path.join(self.program, r["his"]["file"], "run"))
        money, home = self.his_means(r)
        self.people = mine.get("people")
        quality = lambda h: round(h["people"] * h["level"] / 1000, 1) if h else None
        row = {"player": {"people": mine.get("people"), "quality": quality(mine), "treasury": r["treasury"], "home": r["men_home"], "away": r["men_away"],
                          "mission": r["mission"], "favour": mine.get("favour")},
               "opponent": {"people": his.get("people"), "quality": quality(his), "treasury": money, "home": home,
                            "away": r["his"]["men"] if r["his"]["phase"] else 0}}
        self.line("month", months=self.months, clock=r["his"]["clock"], lived=r["his"]["months"], real=round(time.monotonic() - self.started, 2), **row)

    def run(self):
        a = self.a
        self.again() if a.again else self.begin()
        models = self.st.setdefault("models", {})           # --again keeps them
        for side, model in (("player", a.mind_player), ("opponent", a.mind_opponent)):
            models[side] = model or models.get(side) or MODEL
        settings = {"limit_minutes": 0, "small_limit": 1e9, "yearly_limit": 1e9, "total_limit": a.max_usd,
                    "total_files": [os.path.join(self.program, "costs.jsonl"), os.path.join(self.player, "costs.jsonl")]}
        if a.mind == "fake":
            settings.update(fake_cost=a.fake_cost, fake_quiet=a.fake_quiet, fake_never=list(om.ARMY) if a.fake_peace else [],
                            **({"fake_limit": a.fake_limit} if a.fake_limit else {}))
        his = {**settings, "model": models["opponent"], "fake_seed": a.seed, "fake_order": ["attack", "squeeze", "spy", "blockade"]}
        if a.fake_order:
            his["fake_order"] = a.fake_order.split(",")
        with open(os.path.join(self.dir, "his-settings.json"), "w") as f:
            json.dump(his, f)
        mine = {**settings, "model": models["player"], "fake_seed": a.seed + 1000, "fake_order": ["spy", "squeeze", "attack", "blockade"], "events": ["letter_now", "battle", "treasury_fell"]}
        if a.fake_order:
            mine["fake_order"] = a.fake_order.split(",")
        self.mind = PlayerMind(a.mind, self.player, mine)
        PlayerGame.folder = self.game
        self.start_follow()
        end, code = "all years played", 0
        try:
            while self.st["at"] is None or self.st["at"] - self.st["at0"] < a.years * 12:
                self.started, self.news = time.monotonic(), []
                self.months = self.st["months"] + 1
                self.mind.turn_is(self.own, "duel", contextlib.nullcontext)
                self.mind.use(self.own)
                directive, _ = self.mind.how(self.st["months"])
                opponent.play(self.city, self.own, 1, directive, screens=om.SCREENS + ("menu",), make=PlayerGame, after=self.between)
                self.st["months"] = self.months
                self.st["seconds"] += time.monotonic() - self.started
                if self.months % CHECKPOINT_MONTHS == 0 and not any(self.unanswered.values()):     # none with empty answers in it
                    self.checkpoint()
                if self.taken:
                    end = "the player has taken the opponent's city" if self.taken == 1 else "the opponent has taken the player's city"
                    self.line("taken", side="player" if self.taken == 1 else "opponent")
                    break
                if not self.people:
                    end = "nobody lives in the player's city any more"
                    break
                if om.over_total(settings):
                    end = "the limit of $%.2f is reached" % a.max_usd
                    break
        except Paused as e:
            with open(os.path.join(self.dir, "checkpoint", "player", "duel.json")) as f:
                kept = json.load(f)["months"]
            end, code = "PAUSED, %s; --again goes on from the last checkpoint, month %d" % (e, kept), 3
        except KeyboardInterrupt:
            end = "stopped; --again goes on from the last checkpoint"
        else:
            self.checkpoint()
        finally:
            self.mind.stop()
            self.follow.terminate()
            with contextlib.suppress(subprocess.TimeoutExpired):
                self.follow.wait(20)
        print("End: %s, after %d months." % (end, self.st["months"]))
        summary(self.dir)
        return code


def cut(text, n):
    text = om.clean(text or "", 1000)
    return text if len(text) <= n else text[:n - 3] + "..."


def summary(folder):
    with open(os.path.join(folder, "duel.jsonl")) as f:
        rows = [json.loads(x) for x in f if x.endswith("\n")]
    months = [r for r in rows if r["type"] == "month"]
    if not months:
        return print("No month was played.")
    at0 = months[0]["at"] - 1
    total = months[-1]["at"] - at0
    of = lambda kind, side=None: [r for r in rows if r["type"] == kind and (side is None or r["side"] == side)]
    hours = total / 12 * MINUTES_A_YEAR / 60
    out = ["%d months (%s to %s) = %.0f real minutes for a player; run in %.1f minutes" % (total, months[0]["date"], months[-1]["date"],
                                                                                          hours * 60, sum(r["real"] for r in months) / 60)]
    for side in ("player", "opponent"):
        a, b = next((m[side] for m in months if m[side]["people"]), months[0][side]), months[-1][side]
        out.append("%-8s start -> end: people %s -> %s, quality %s -> %s, treasury %s -> %s, men %s+%s -> %s+%s (home+away)" % (
            side, a["people"], b["people"], a["quality"], b["quality"], a["treasury"], b["treasury"], a["home"], a["away"], b["home"], b["away"]))
    ended = next((m for m in months if m["player"].get("mission")), None)
    if of("taken"):
        out.append("In %s the %s has taken the other's city: he has won" % (of("taken")[0]["date"], of("taken")[0]["side"]))
    if ended:
        out.append("The game would have ended for the player in %s: mission %s (the test goes on)" % (
            ended["date"], {1: "won", -1: "lost"}.get(ended["player"]["mission"], ended["player"]["mission"])))
    letters, moves = of("letter"), of("move")
    years = range((total + 11) // 12)
    year_of = lambda r: max(0, r["at"] - at0 - 1) // 12
    count = lambda rows_: " ".join("%2d" % sum(year_of(r) == y for r in rows_) for y in years)
    out.append("Per year: letters to the player      " + count(letters))
    out.append("          his attacks arriving       " + count([l for l in letters if l["title"].endswith(" attacks")]))
    out.append("          player's battles there     " + count(of("battle", "player")))
    out.append("          his trade moves            " + count([m for m in moves if m["side"] == "opponent" and m["kind"] in ("squeeze", "blockade") and m["ok"]]))
    heard = [at0] + sorted({r["at"] for r in letters + of("battle", "player")}) + [months[-1]["at"]]
    gap = max(range(1, len(heard)), key=lambda i: heard[i] - heard[i - 1])
    quiet = heard[gap] - heard[gap - 1]
    out.append("Longest quiet stretch: %d months = %.0f real minutes, from %s" % (quiet, quiet * MINUTES_A_YEAR / 12,
                                                                               date_of(*divmod(heard[gap - 1], 12))))
    for side in ("player", "opponent"):
        sent = [m for m in moves if m["side"] == side and m["kind"] in om.ARMY and m["ok"]]
        between = [b["at"] - a["at"] for a, b in zip(sent, sent[1:])]
        fights = of("battle", side)
        raids = (of("raid", side) or [{"taken": 0, "stored": 0}])[-1]
        out.append("Attacks and raids of the %s: %d (raids %d: %d loads taken, %d stored), months between: %s; sent/left: %s" % (side, len(sent),
            sum(m["kind"] == "raid" for m in sent), raids["taken"], raids["stored"], between or "-",
            ", ".join("%s/%s" % (b["sent"], b["left"]) for b in fights) or "-"))
        reasons = [q for q in of("question", side) if q["answer"] in om.ARMY]
        out += ["  %s: %s" % (q["date"], cut(q["reason"], 150)) for q in reasons[:3]]
    for side in ("player", "opponent"):
        out.append("Trade moves of the %s: %s" % (side, ", ".join("%s %s" % (m["date"], m["kind"]) for m in moves
            if m["side"] == side and m["kind"] in ("squeeze", "blockade") and m["ok"])[:200] or "none"))
    caught = lambda t: sum(l["title"] == t for l in letters)
    out.append("Spies: player %d (caught %d), opponent %d (caught %d)" % (
        sum(m["side"] == "player" and m["kind"] == "spy" and m["ok"] for m in moves), caught("Your spy is caught"),
        sum(m["side"] == "opponent" and m["kind"] == "spy" and m["ok"] for m in moves), caught("A spy is caught in your city")))
    out[-1] += "; the player called his men home %d times" % sum(m["kind"] == "home" for m in moves)
    refused = [m for m in moves if not m["ok"]]
    wrong = [r for r in rows if r.get("adds_up") is False]
    out.append("Refused moves: %d. Books: %d checks of men and money, %d don't add up%s" % (len(refused), sum("adds_up" in r for r in rows),
        len(wrong), ": " + ", ".join("%s %s %s" % (r["date"], r["side"], r.get("kind", r["type"])) for r in wrong[:5]) if wrong else ""))
    cost = {}
    for side, d in (("player", "player"), ("opponent", "program")):
        with contextlib.suppress(FileNotFoundError), open(os.path.join(folder, d, "costs.jsonl")) as f:
            cost[side] = sum(json.loads(x)["cost"] for x in f if x.endswith("\n"))
        qs = of("question", side)
        out.append("%-8s %d questions (%d yearly, %d unusable), $%.2f, %.0f s" % (side, len(qs), sum(q["kind"] == "yearly" for q in qs),
            sum(bool(q["wrong"]) for q in qs), cost.get(side, 0), sum(q["seconds"] for q in qs)))
    out.append("Cost per real hour: $%.2f, of it the opponent's $%.2f" % (sum(cost.values()) / hours, cost.get("opponent", 0) / hours))
    name = r"\bhe\b|\bhis\b|\bhim\b|rival|%s|enem|attack|legion|spy|spies|raid|blockade|squeeze" % re.escape(
        next((l["title"][:-8] for l in letters if l["title"].endswith(" attacks")), "rival"))
    named = [q for q in of("question", "player") if re.search(name, "%s %s" % (q["reason"], q["answer"] if q["kind"] == "yearly" else ""), re.I)]
    out.append("The player's reason names the opponent in %d of %d answers:" % (len(named), len(of("question", "player"))))
    room = max(0, 30 - len(out))
    first = [q for q in named if q["kind"] == "yearly"] + [q for q in named if q["kind"] != "yearly"]
    out += ["  %s %s: %s" % (q["date"], q["kind"], cut(q["reason"], 150)) for q in sorted(first[:room], key=lambda q: q["at"])]
    print("\n".join(out[:30]))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("saves", nargs="*"); p.add_argument("--years", type=float, default=12); p.add_argument("--out")
    p.add_argument("--mind", choices=("claude", "fake"), default="claude"); p.add_argument("--seed", type=int, default=1)
    p.add_argument("--max-usd", type=float, default=5.0); p.add_argument("--fake-cost", type=float, default=0.0)
    p.add_argument("--fake-quiet", type=float, default=0.6, help="share of the fake answers without a move")
    p.add_argument("--fake-limit", type=int, default=0, help="each side's fake model fails after so many answers")
    p.add_argument("--fake-order", help="the first moves of both fake models, e.g. raid,attack")
    p.add_argument("--fake-peace", action="store_true", help="the fake models never attack or raid")
    p.add_argument("--mind-player", metavar="MODEL", help="default claude-opus-5-6"); p.add_argument("--mind-opponent", metavar="MODEL")
    p.add_argument("--again", action="store_true"); p.add_argument("--sum", metavar="DIR")
    a = p.parse_args()
    if a.sum:
        return summary(a.sum)
    if not a.out or len(a.saves) != (0 if a.again else 2):
        p.error("two saves and --out, or --again and --out")
    signal.signal(signal.SIGTERM, signal.default_int_handler)
    return Duel(a).run()


if __name__ == "__main__":
    sys.exit(main())
