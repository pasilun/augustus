"""opponent_mind.py: the opponent decides for himself (FORK.md "11.6z k3"). Used by opponent.py follow --mind claude|fake.
A small question every quarter (one move against the player, or none), a big one in January (the year's plan for his own city) and
the small one at once when something happens. The game never waits for an answer; his own city does, and catches up.
In the visit folder the game writes `view` and this program `orders`; FORK.md has every field. Only the fields named here are
read from the view, so nothing else the game might put there can reach a question."""
import base64, contextlib, json, os, random, re, shutil, subprocess, tempfile, threading, time

# small_model and yearly_model: None is the same as model; so too small_effort and yearly_effort. limit_minutes: how long nothing is asked once the account's usage is out or
# nobody is signed in; 0: that is a wrong answer like any other (duel.py, which stops the game then)
SETTINGS = {"model": "claude-haiku-5-5", "small_model": None, "yearly_model": None, "limit_minutes": 15, "effort": "medium", "small_limit": 4.00, "yearly_limit": 4.50, "small_budget": 0.25,
            "yearly_budget": 0.50, "small_seconds": 120, "yearly_seconds": 300,
            "events": ["army_seen", "battle_over", "spy_caught", "trade_ended", "trade_hurt", "spy_report", "treasury_fell"]}
MONTHS = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"]
SCREENS = ("status", "military", "finance", "labour", "trade", "ratings", "stores", "housing")     # his own, read after a month
NOTE_WORDS = 150
NOT_SERVED = re.compile(r"hit your .*limit|usage limit|out of usage|not logged in|run /login|invalid api key|oauth token|authentication|"
                        r"credit balance|rate.?limit|program can't be started", re.I)      # as the claude program says it
NOT_FOR_IT = ("CLAUDECODE", "CLAUDE_CODE_ENTRYPOINT", "ANTHROPIC_API_KEY", "ANTHROPIC_AUTH_TOKEN")  # the last two would bill the API
LOST_AFTER = 2              # months without the game's answer after which an order counts as lost
ORDERS_ALLOWED = {"build", "drag", "clear_for", "replace_houses", "demolish", "aqueduct", "labour", "festival", "open_route",
                  "trade", "storage", "switch", "tax", "wages"}
MOVE_FIELDS = ("kind", "city", "good", "route", "resource", "price", "months")

SYSTEM = "You are the governor of a Roman city in a game, a proud trader, slow to trust. You decide as this governor would, from " \
    "what is in front of you and nothing else. You answer with one JSON object and no other text."
# The same words for both governors; duel.py uses them too.
RULES = """THE GOAL
Two governors, one province. Whoever takes the other's city wins: his men must hold the ground at its senate for 16 days with too few defenders there to stop them. The loser's governorship is over. Until then both cities live on.

HOW THINGS ARE
- A day counts when at least 8 attackers stand within 3 tiles of the senate and the soldiers of the city who are fit to fight within 12 tiles of it are fewer than a quarter of them. If the defenders there are at least as many as the attackers, the count starts anew. In a city without a senate it is the forum nearest the middle that still stands, else the middle of the houses.
- Towers don't count as defenders. Soldiers who are away, or stand in a fort far from the senate, don't defend it. Soldiers with low morale are not fit to fight.
- Beyond the border lies the rival's city. He can send legions and spies to you, as you can to him, and he is under the same rules.
- Legions are sent either to attack the city or to raid its warehouses. Raiders go to one warehouse with goods in it. When at least 8 of them have stood within 6 tiles of it for 8 days, they load one load for every two men standing there, the most valuable goods first, and go home at once. What comes home goes into their own warehouses as far as there is room; the rest is lost. Raiders don't count towards taking the city, and men sent to attack it take no goods.
- When raiders are in a city, all its soldiers who are fit to fight march against them, however few they are; they don't know which warehouse the raiders want. The way takes days, so stores far from the forts are open to raids. Men who are away don't defend at home.
- Legions you send arrive after some months and fight there; what is left of them comes home, which takes as long again. Unless they hold the senate, they turn back after a few months, when a raid is done, or when two thirds have fallen. They are missing at home meanwhile. The fallen are replaced by new recruits slowly, one at a time, over months.
- A trade city takes money to buy and sell only half of one good with the rival for 12 months (squeeze), or to stop all trade with him for 6 months (blockade). It begins two months later, and he is told. The price goes by what that trade is worth, at least 500 Dn, and doubles with each such move of yours in the last 36 months; only one can run at a time. He can do the same to you.
- A spy costs money and tells you what is really in the rival's city. One in four is caught, and then the rival knows who sent him.
- Your steward runs your city's daily business."""
ARMY = ("attack", "raid")     # the moves that name legions
SOLDIERS_SEEN = re.compile(r"stands? (not one|one|\d+) soldiers? ready to fight|stands (not one) soldier\.")   # fork/spy.c, for both sides


def clean(text, length=1500):
    return " ".join(str(text).split())[:length]


def number(x):
    return x if isinstance(x, int) and not isinstance(x, bool) else None


def parse_date(text):
    """'Jan 52 BC' -> months since year 0, so that later is more; None if it is no date."""
    m = re.fullmatch(r"(\w{3})\w* (\d+) (BC|AD)", str(text).strip())
    if not m or m[1] not in MONTHS:
        return None
    return (-int(m[2]) if m[3] == "BC" else int(m[2])) * 12 + MONTHS.index(m[1])


def event_text(e):
    """One event as he would hear of it, from its named fields only; None for an unknown kind."""
    n = lambda k: "an unknown number of" if number(e.get(k)) is None else str(e[k])
    kind = e.get("kind")
    if kind == "army_seen":
        return "The rival's army has been seen marching towards your city, about %s men." % n("men")
    if kind == "battle_over":
        where = "at your city" if e.get("where") == "home" else "at the rival's city"
        return "The battle %s is over: you %s. You lost %s men and have %s left of those who fought; the rival lost %s." % (
            where, "won" if e.get("won") is True else "were beaten", n("lost"), n("left"), n("rival_lost"))
    if kind == "spy_caught":
        return "Your spy was caught in the rival's city." if e.get("whose") == "own" else "A spy of the rival's was caught in your city."
    if kind in ("trade_begun", "trade_ended"):
        what = "blockade" if e.get("what") == "blockade" else "squeeze on " + clean(e.get("good", "a good"), 30)
        return "Your %s at %s has %s." % (what, clean(e.get("city", "a trade city"), 40), "begun" if kind == "trade_begun" else "ended")
    if kind in ("trade_hurt", "trade_free"):    # by the rival; the player gets the same as letters
        city, good = clean(e.get("city") or "a trade city", 40), clean(e.get("good", "a good"), 30)
        if kind == "trade_free":
            return "The rival's gold in %s is spent; its merchants trade with you as before%s." % (city, "" if e.get("what") == "blockade" else ", also in " + good)
        what = "stop all trade with you" if e.get("what") == "blockade" else "trade only half as much of one good with you, %s," % good
        return "The rival has bribed the merchants of %s. From %s they will %s for %s months." % (city, clean(e.get("from", "soon"), 20), what, n("months"))
    if kind in ("raided", "raid_took", "raid_stored", "raid_no_room"):
        goods = ", ".join("%d %s of %s" % (g["loads"], "load" if g["loads"] == 1 else "loads", clean(g.get("good", "goods"), 30).lower())
                          for g in e.get("goods", []) if number(g.get("loads"))) or "nothing"
        return {"raided": "The rival's men robbed your warehouses and carried off: %s.", "raid_took": "Your raiders are on their way home. They carry: %s.",
                "raid_stored": "Your raiders are home. In your warehouses from the raid: %s.",
                "raid_no_room": "There was no room in your warehouses for the rest of what they brought, and it is lost: %s."}[kind] % goods
    if kind == "spy_report":
        return "Your spy reports: " + clean(e.get("text", ""))
    if kind == "treasury_fell":         # not from the game: seen in his own books
        return "In one month your treasury fell from %s to %s Dn." % (n("before"), n("after"))
    return None


def read_view(folder, event_text=event_text, known_move=None):
    """The view with nothing but the fields the program knows, or None."""
    try:
        with open(os.path.join(folder, "view")) as f:
            v = json.load(f)
        date = parse_date(v["date"])
        if number(v["month"]) is None or date is None:
            return None
        events = [dict(e) for e in v.get("events", []) if number(e.get("n")) is not None and event_text(e)]
        moves = [m for m in map(known_move or globals()["known_move"], v.get("moves", [])) if m]
        a = v.get("answer")
        answer = {"order": a["order"], "ok": a.get("ok") is True, "text": clean(a.get("text", ""), 200)} if a else None
        return {"month": v["month"], "turn": v.get("turn"), "date": clean(v["date"], 20), "at": date, "neighbour": clean(v.get("neighbour", "")),
                "events": events, "moves": moves, "answer": answer}
    except (OSError, ValueError, KeyError, TypeError, AttributeError):
        return None


def known_move(m):
    if number(m.get("n")) is None or m["n"] < 1 or m.get("kind") not in ("attack", "raid", "squeeze", "blockade", "spy"):
        return None
    out = {"n": m["n"], **{k: clean(m[k], 40) if isinstance(m[k], str) else m[k] for k in MOVE_FIELDS
                           if isinstance(m.get(k), (str, int))}}
    if m["kind"] in ARMY:
        out["legions"] = [{"id": l["id"], "kind": clean(l.get("kind", "soldiers"), 30), "men": l["men"]} for l in m.get("legions", [])
                          if number(l.get("id")) is not None and (number(l.get("men")) or 0) > 0]
        if not out["legions"]:
            return None
    return out


def move_text(m):
    if m["kind"] in ARMY:
        return "%d. %s; they arrive after %s months. Name the legions that go: %s." % (m["n"],
            "Attack the rival's city" if m["kind"] == "attack" else "Raid the rival's warehouses", m.get("months", 3),
            "; ".join("legion %d, %d fit %s" % (l["id"], l["men"], l["kind"]) for l in m["legions"]))
    what = {"squeeze": "Squeeze the rival's trade in %s with %s" % (m.get("good", "a good"), m.get("city", "a trade city")),
            "blockade": "Blockade all trade between the rival and %s" % m.get("city", "a trade city"), "spy": "Send a spy to the rival's city"}
    return "%d. %s: %s Dn." % (m["n"], what[m["kind"]], m.get("price", "?"))


def own_city(screens, date, small):
    """His own screens; the date is the game's, not his save's."""
    def screen(name, lines):
        rows = screens.get(name, "").strip().splitlines()
        if name == "status" and rows:
            rows[0] = re.sub(r"^Date: .*?\)\.", "Date: %s." % date, rows[0])
        return "\n".join(rows[:lines])
    if small:
        idle = re.search(r"\d+ employed, .*", screens.get("labour", ""))
        return "\n".join([screen("status", 4), screen("military", 3), screen("finance", 3), idle[0] if idle else ""]).strip()
    return "\n\n".join(screen(n, 45) for n in SCREENS)


def soldiers_seen(text):
    """How many soldiers a spy's report found at home, None if the text is no such report."""
    m = SOLDIERS_SEEN.search(clean(text))
    return {"not one": 0, "one": 1}.get(m[1] or m[2]) if m and not (m[1] or "").isdigit() else int(m[1]) if m else None


def spied_text(state, view):
    s = state.get("spied")
    if not s:
        return ""
    ago = view["at"] - s["at"]
    return "\nSoldiers at home in the rival's city, by your last spy's report: %d. That news is %s old." % (
        s["men"], "less than a month" if ago < 1 else "1 month" if ago == 1 else "%d months" % ago)


def past_text(past):
    return "\n".join("- %s: %s. %s" % (p["date"], p["what"], p["result"]) for p in past[-12:]) or "(none)"


def small_question(view, events, state, screens, rules=RULES, event_text=event_text, move_text=move_text):
    moves = "\n".join(move_text(m) for m in view["moves"])
    return """It is %s. You look at how things stand with the rival.

%s

YOUR CITY
%s

THE RIVAL, AS FAR AS YOU KNOW
%s

NEWS SINCE YOU LAST LOOKED
%s

YOUR NOTES
%s

YOUR MOVES SO FAR
%s

OPEN TO YOU NOW
0. No move. As good an answer as any other.
%s

Answer with {"move": number, "legions": [numbers, only for an attack or a raid], "reason": "one sentence", "notes": "your own notes for next time, at most %d words; they replace the old ones"}""" % (
        view["date"], rules, own_city(screens, view["date"], True), (view["neighbour"] or "(nothing)") + spied_text(state, view),
        "\n".join("- " + event_text(e) for e in events) or "(none)", state["notes"] or "(none yet)", past_text(state["past"]), moves,
        NOTE_WORDS)


def menu_for_him(menu):
    """The game's list of orders without what isn't his to give or has no meaning here."""
    rows = [r for r in menu.splitlines() if not re.match(r'ORDERS:|"notes"|Orders that clear|- \{"do":"(check|send_request)"', r)]
    return re.sub(r', \{"do":"(salary|donate|gift)"[^}]*\}( \([^)]*\))?', "", "\n".join(rows))


def yearly_question(view, events, state, screens, rules=RULES, event_text=event_text):
    return """It is %s, the day of your yearly decision. You look at your city, decide where it is heading for the year, and give the orders. Your steward then runs the daily business (food, water, taxes, repairs) for twelve months and builds what the daily life of the city asks for. What the city should aim for is your choice: trade, growth, culture, defence, savings, or something else.

%s

YOUR CITY
%s

THE RIVAL, AS FAR AS YOU KNOW
%s

NEWS SINCE YOU LAST LOOKED
%s

YOUR NOTES
%s

YOUR MOVES AGAINST HIM SO FAR
%s

LAST YEAR'S PLAN AND WHAT BECAME OF ITS ORDERS
%s

THE STEWARD'S SETTINGS, NOW %s
- reserve_dn 0-20000: money he keeps for problems. tax_max 4-20: the highest tax rate. festival_months 1-48: months between festivals for a god. export_floor_months 0-24: months of the city's own use kept in store before a good is exported.
- class_order: what he pays for first, all four, "survival" first: "survival", "safety", "gating" (services for better houses), "growth" (farms, workshops, culture).

ORDERS, carried out once, in this order, from the treasury
%s
You see no map; use "reach":true near a place you know from the screens above.

Answer with {"aim": "one sentence", "settings": {only those you change}, "orders": [at most 12], "reason": "one sentence", "notes": "your own notes, at most %d words; they replace the old ones"}""" % (
        view["date"], rules, own_city(screens, view["date"], False), view["neighbour"] or "(nothing)",
        "\n".join("- " + event_text(e) for e in events) or "(none)", state["notes"] or "(none yet)", past_text(state["past"]),
        state["plan_result"] or "(none)", json.dumps(state["settings"] or "as he sees fit"), menu_for_him(screens.get("menu", "")), NOTE_WORDS)


def first_object(text):
    start = text.find("{")
    if start < 0:
        raise ValueError("there was no JSON object")
    try:
        d, _ = json.JSONDecoder().raw_decode(text[start:])
    except ValueError as e:
        raise ValueError("the JSON was broken: %s" % e) from None
    return d


def notes_and_reason(d):
    if not isinstance(d.get("reason"), str) or not isinstance(d.get("notes"), str):
        raise ValueError('"reason" and "notes" must be there, as text')
    return {"reason": clean(d["reason"], 400), "notes": " ".join(d["notes"].split()[:NOTE_WORDS])}


def over_total(settings):
    """A limit for the whole of a test game (duel.py), over both sides' cost files."""
    if "total_limit" not in settings:
        return False
    total = 0
    for path in settings["total_files"]:
        with contextlib.suppress(FileNotFoundError), open(path) as f:
            total += sum(json.loads(x)["cost"] for x in f if x.endswith("\n"))
    return total + settings.get("total_margin", 0.10) > settings["total_limit"]


def check_small(text, moves):
    """The answer if it is legal; ValueError with the reason if not."""
    d = first_object(text)
    out = notes_and_reason(d)
    if number(d.get("move")) is None:
        raise ValueError('"move" must be a whole number')
    if d["move"] == 0:
        return {**out, "move": None}
    move = next((m for m in moves if m["n"] == d["move"]), None)
    if not move:
        raise ValueError("move %d is not open to you" % d["move"])
    move = dict(move)
    if move["kind"] in ARMY:
        ids, his = d.get("legions"), {l["id"]: l for l in move["legions"]}
        if not isinstance(ids, list) or not ids or any(number(i) not in his for i in ids) or len(set(ids)) != len(ids):
            raise ValueError('"legions" must name one or more of the legions listed, each once')
        move["legions"] = [his[i] for i in ids]
    return {**out, "move": move}


def check_yearly(text):
    d = first_object(text)
    out = notes_and_reason(d)
    settings, orders = d.get("settings", {}), d.get("orders", [])
    if not isinstance(settings, dict) or not isinstance(orders, list) or len(orders) > 12:
        raise ValueError('"settings" must be an object and "orders" a list of at most 12')
    ranges = {"reserve_dn": (0, 20000), "tax_max": (4, 20), "festival_months": (1, 48), "export_floor_months": (0, 24)}
    for k, v in settings.items():
        if k == "class_order":
            if not isinstance(v, list) or v[:1] != ["survival"] or sorted(map(str, v)) != ["gating", "growth", "safety", "survival"]:
                raise ValueError("class_order must list all four, survival first")
        elif k not in ranges:
            raise ValueError("there is no setting %s" % clean(k, 40))
        elif number(v) is None or not ranges[k][0] <= v <= ranges[k][1]:
            raise ValueError("%s must be a whole number from %d to %d" % (k, *ranges[k]))
    for o in orders:
        if not isinstance(o, dict) or o.get("do") not in ORDERS_ALLOWED:
            raise ValueError("this is not an order you can give: " + clean(json.dumps(o), 120))
    return {**out, "aim": clean(d.get("aim", ""), 300), "settings": settings, "orders": orders}


def child_env():
    """For the claude program: it has to use the account it is signed in to."""
    return {k: v for k, v in os.environ.items() if k not in NOT_FOR_IT}


def model_for(settings, kind):
    return settings.get(kind + "_model") or settings["model"]


def picture_part(path):
    with open(path, "rb") as f:
        return {"type": "image", "source": {"type": "base64", "media_type": "image/png", "data": base64.b64encode(f.read()).decode()}}


class Claude:
    """One question through the claude command line, as in 11.6t. The question goes in on stdin, from an empty folder."""
    name = "claude"

    def __init__(self, settings):
        self.s, self.process, self.stopped = settings, None, False

    def ask(self, kind, system, text, moves, pictures=()):
        """pictures: png files, shown before the text."""
        limit = self.s[kind + "_budget"]
        cmd = ["claude", "-p", "--model", model_for(self.s, kind), "--effort", self.s.get(kind + "_effort") or self.s["effort"], "--setting-sources", "", "--strict-mcp-config",
               "--disable-slash-commands", "--tools", "", "--system-prompt", system, "--max-budget-usd", str(limit),
               "--output-format", "stream-json" if pictures else "json"]
        if pictures:
            cmd += ["--input-format", "stream-json", "--verbose"]
            text = json.dumps({"type": "user", "message": {"role": "user", "content": [picture_part(p) for p in pictures] + [{"type": "text", "text": text}]}}) + "\n"
        empty = tempfile.mkdtemp(prefix="governor-", dir="/tmp")
        try:
            if self.stopped:
                return {"error": "stopped", "cost": 0}
            self.process = subprocess.Popen(cmd, cwd=empty, env=child_env(), stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                            stderr=subprocess.DEVNULL, text=True)
            try:
                out = self.process.communicate(text, timeout=self.s[kind + "_seconds"])[0]
            except subprocess.TimeoutExpired:
                self.process.kill(); self.process.communicate()
                return {"error": "no answer in %d seconds" % self.s[kind + "_seconds"], "cost": limit, "guessed": True}
            try:
                d = json.loads(out.strip().splitlines()[-1] if pictures else out)
                cost = float(d["total_cost_usd"])
            except (ValueError, KeyError, TypeError):
                return {"error": "the claude program gave no result (%s)" % self.process.returncode, "cost": limit, "guessed": True}
            if d.get("is_error") or not isinstance(d.get("result"), str):
                return {"error": clean(d.get("result") or d.get("subtype"), 200), "cost": cost}
            used = d.get("modelUsage") or {}        # what really answered
            return {"text": d["result"], "cost": cost, "answered_by": max(used, key=lambda k: used[k].get("outputTokens", 0), default=None), "usage": {k: v for k, v in d.get("usage", {}).items() if isinstance(v, int)}}
        except OSError as e:
            return {"error": "the claude program can't be started: %s" % e.strerror, "cost": 0}
        finally:
            shutil.rmtree(empty, ignore_errors=True)

    def stop(self):
        self.stopped = True
        if self.process and self.process.poll() is None:
            self.process.kill()


class Fake:
    """For tests: moves drawn by a seeded random, after one of each kind in the setting fake_order. The settings fake_seed, fake_cost, fake_late (seconds), fake_broken and fake_dead
    (shares of the calls) and fake_limit (no answer after so many calls) make trouble."""
    name = "fake"

    def __init__(self, settings):
        self.s, self.r = settings, random.Random(settings.get("fake_seed", 1))

    def ask(self, kind, system, text, moves):
        time.sleep(self.s.get("fake_late", 0))
        cost = self.s.get("fake_cost", 0)
        x = self.r.random()
        self.calls = getattr(self, "calls", 0) + 1
        if self.calls > self.s.get("fake_limit", 1e9):
            return {"error": "usage limit reached (fake)", "cost": 0}
        if x < self.s.get("fake_dead", 0):
            return {"error": "not reachable (fake)", "cost": 0}
        if x < self.s.get("fake_dead", 0) + self.s.get("fake_broken", 0):
            return {"text": self.r.choice(['{"move": 1,', "I attack!", '{"move": 99, "reason": "x", "notes": "x"}']), "cost": cost}
        d = {"reason": "drawn by lot", "notes": "note %d" % self.r.randrange(1000)}
        if kind == "yearly":
            d.update(aim="drawn by lot", settings={"reserve_dn": self.r.randrange(1000, 5000)},
                     orders=[{"do": "labour", "sector": "Military", "priority": self.r.randrange(1, 4)}])
        else:
            moves = [m for m in moves if m["kind"] not in self.s.get("fake_never", [])]
            m = self.r.choice([None] + moves)
            if self.s.get("fake_quiet") and self.r.random() < self.s["fake_quiet"]:     # share of the questions without a move
                m = None
            for kind in self.s.get("fake_order", []):        # the first of these kinds that is open, each once
                if (first := next((x for x in moves if x["kind"] == kind), None)):
                    self.s["fake_order"].remove(kind)
                    m = first
                    break
            d["move"] = m["n"] if m else 0
            if m and m["kind"] in ARMY:
                d["legions"] = [l["id"] for l in m["legions"]]
        return {"text": json.dumps(d), "cost": cost}

    def stop(self):
        pass


NEW_STATE = {"notes": "", "past": [], "quarter": None, "year": None, "event_month": None, "event_seen": 0, "news": [], "order": 0,
             "waiting": None, "settings": {}, "plan": None, "plan_result": "", "treasury": None, "screens": {}, "played": 0, "queue": [], "spied": None,
             "book": []}      # book: every plan and move with its reason, for the report after the game; no question has it


class Mind:
    """What opponent.py follow asks: holds() before a month is played, how() to play it, played() afterwards."""
    system, rules = SYSTEM, RULES       # another side has its own (duel.py)
    event_text, known_move, move_text = staticmethod(event_text), staticmethod(known_move), staticmethod(move_text)

    def __init__(self, who, folder, settings=None, model=None):
        self.s = {**SETTINGS, **(settings or {})}
        self.model = model or {"claude": Claude, "fake": Fake}[who](self.s)
        self.folder, self.own, self.state, self.view, self.call = folder, None, None, None, None
        self.turn, self.lock = None, contextlib.nullcontext
        self.closed_until = 0               # real time; a new start asks once more

    # --- files in the state dir
    def use(self, own):
        """Each of the player's games has its own folder, and its own memory of him."""
        if own == self.own:
            return
        self.own, self.view = own, None
        os.makedirs(own, exist_ok=True)
        try:
            with open(os.path.join(own, "mind.json")) as f:
                self.state = {**json.loads(json.dumps(NEW_STATE)), **json.load(f)}
        except FileNotFoundError:
            self.state = json.loads(json.dumps(NEW_STATE))

    def save(self):
        self.write(os.path.join(self.own, "mind.json"), self.state)

    @staticmethod
    def write(path, data):
        tmp = "%s.%d.new" % (path, os.getpid())
        with open(tmp, "w") as f:
            json.dump(data, f); f.flush(); os.fsync(f.fileno())
        os.rename(tmp, path)

    def note(self, text):
        with open(os.path.join(self.own, "mind.log"), "a") as f:
            f.write("%s %s: %s\n" % (time.strftime("%F %T"), self.view["date"] if self.view else "-", text))

    def spent(self):
        """Dollars in the last real hour. One file for all his cities, from the calls' own figures."""
        try:
            with open(os.path.join(os.path.dirname(self.own), "costs.jsonl")) as f:
                rows = [json.loads(x) for x in f if x.endswith("\n")]
        except FileNotFoundError:
            return 0.0
        return sum(r["cost"] for r in rows if r["time"] > time.time() - 3600)

    # --- called by follow
    def turn_is(self, own, turn, lock):
        """Before holds(). Another turn: the player loaded a game, and mind.json is the one kept with it. An answer that is still out
        belongs to what is no more. The lock is held for each decision, so that a copy of his memory has all of it or nothing."""
        self.lock = lock
        if turn != self.turn or own != self.own:
            self.turn, self.own, self.call = turn, None, None

    def holds(self, own):
        """Looks at the view, asks what is due; True while his city has to wait for an answer."""
        if self.call:                       # an answer belongs to the city it was asked for, even if another game was opened
            if self.call["thread"].is_alive():
                return True
            call, self.call = self.call, None
            if own == self.own:
                with self.lock():
                    self.answered(call)
        self.use(own)
        self.look()
        if not self.call and self.view and self.state["queue"] and self.state["screens"] and self.state["played"] >= self.view["month"]:
            self.ask(self.state["queue"][0])
        return self.call is not None

    def how(self, months):
        """(directive file or None, months at most) for the next play. The plan's orders are given in its first month only; if the
        save is further on than this memory, the program was killed after that month, and they are not given again."""
        if self.state["plan"] and months > self.state["played"]:
            self.plan_done()
        if not self.state["settings"] and not self.state["plan"]:
            return None, 3
        d = dict(self.state["settings"])
        if self.state["plan"]:
            d["standing_orders"] = self.state["plan"]
        path = os.path.join(self.own, "directive-mind.json")
        self.write(path, d)
        return path, 1 if self.state["plan"] else 3

    def played(self, result, screens):
        st, before = self.state, self.state["treasury"]
        st["screens"], st["played"], st["treasury"] = screens, result["months"], result["treasury"]
        if st["plan"]:
            self.plan_done()
        elif before and result["treasury"] is not None and before >= 1000 and result["treasury"] < before * 2 / 3:
            self.happened({"kind": "treasury_fell", "before": before, "after": result["treasury"]})
        self.save()

    def plan_done(self):
        st = self.state
        text = self.replies(st["plan"])
        st["plan_result"] += "\n" + text
        entry = next((b for b in reversed(st["book"]) if b["kind"] == "plan"), None)
        if entry:
            entry["result"] = text
        st["plan"] = None

    def replies(self, plan):
        """What the game answered to the plan's orders, from the autopilot's own log."""
        try:
            with open(os.path.join(self.own, "run", "actions.jsonl")) as f:
                rows = [json.loads(x) for x in f]
        except (OSError, ValueError):
            return "(what became of them is not known)"
        parts = [plan[i:i + 10] for i in range(0, len(plan), 10)]
        texts = [next((r["reply"] for r in reversed(rows) if r["orders"] == p), "") for p in parts]
        return "\n".join(t[:2500] for t in texts if t)

    # --- the view
    def read(self):
        return read_view(self.folder, self.event_text, self.known_move)

    def look(self):
        view, st = self.read(), self.state
        if not view or view == self.view or view["turn"] != self.turn:
            return
        self.view = view
        if st["quarter"] is None:           # his first month: the next quarter's first question comes in its time
            st["quarter"] = view["at"] // 3 - (view["at"] % 3 == 0)
            st["year"] = view["at"] // 12 - (view["at"] % 12 == 0)
        w, a = st["waiting"], view["answer"]
        if w and a and a["order"] == w["order"]:
            self.result(("Done. " if a["ok"] else "It could not be done. ") + a["text"])
        elif w and view["month"] > w["month"] + LOST_AFTER:
            self.result("Nothing was heard of it.")
        for e in view["events"]:
            if e["n"] > st["event_seen"]:
                st["event_seen"] = e["n"]
                self.happened(e)
        if view["at"] // 12 > st["year"] and "yearly" not in self.state["queue"]:
            self.state["queue"].insert(0, "yearly")
        if view["at"] // 3 > st["quarter"] and "small" not in self.state["queue"]:
            self.state["queue"].append("small")
        self.save()

    def happened(self, e):
        st = self.state
        st["news"] = (st["news"] + [e])[-12:]
        men = soldiers_seen(e.get("text", ""))
        if men is not None and self.view:
            st["spied"] = {"men": men, "at": self.view["at"]}
        if e["kind"] in self.s["events"] and self.view and st["event_month"] != self.view["at"] and "small" not in self.state["queue"]:
            st["event_month"] = self.view["at"]
            self.state["queue"].append("small")

    def result(self, text):
        self.state["waiting"] = None
        if self.state["past"]:
            self.state["past"][-1]["result"] = text.strip()
        entry = next((b for b in reversed(self.state["book"]) if b["kind"] == "move"), None)
        if entry:
            entry["result"] = text.strip()

    # --- questions and answers
    def may_ask(self, kind):
        if kind == "small" and self.state["waiting"]:
            return False                    # one order at a time: the game's answer comes with the next view
        if time.time() < self.closed_until:
            return False                    # it stays due; the autopilot goes on alone
        spent = self.spent()
        if spent >= self.s[kind + "_limit"]:
            self.note("no %s question: $%.2f spent in the last hour" % (kind, spent))
            self.done(kind)
            return False
        if over_total(self.s):
            self.note("no %s question: the limit for the whole game" % kind)
            self.done(kind)
            return False
        return True

    def ask(self, kind, wrong=None):
        if not self.may_ask(kind):
            return
        st, view = self.state, self.view
        news = list(st["news"])
        text = small_question(view, news, st, st["screens"], self.rules, self.event_text, self.move_text) if kind == "small" else \
            yearly_question(view, news, st, st["screens"], self.rules, self.event_text)
        if wrong:
            text += "\n\nYour last answer could not be used: %s. Answer again." % wrong
        call = {"kind": kind, "text": text, "moves": view["moves"], "date": view["date"], "month": view["month"], "news": len(news),
                "second": bool(wrong), "own": self.own}

        def run():
            start = time.monotonic()
            try:
                call["answer"] = self.model.ask(kind, self.system, text, call["moves"])
            except Exception as e:          # whatever goes wrong there, his city goes on
                call["answer"] = {"error": "%s: %s" % (type(e).__name__, e), "cost": self.s[kind + "_budget"], "guessed": True}
            call["seconds"] = round(time.monotonic() - start, 1)
            with open(os.path.join(os.path.dirname(call["own"]), "costs.jsonl"), "a") as f:
                f.write(json.dumps({"time": time.time(), "kind": kind, "cost": call["answer"]["cost"]}) + "\n")
        call["thread"] = threading.Thread(target=run, daemon=True)
        self.call = call
        call["thread"].start()

    def done(self, kind):
        self.state["queue"].remove(kind)
        if self.view:
            if kind == "yearly":
                self.state["year"] = self.view["at"] // 12
            else:
                self.state["quarter"] = max(self.state["quarter"], self.view["at"] // 3)
        self.save()

    def answered(self, call):
        kind, a, st = call["kind"], call["answer"], self.state
        d, wrong = None, a.get("error")
        if not wrong:
            try:
                d = check_small(a["text"], call["moves"]) if kind == "small" else check_yearly(a["text"])
            except (ValueError, TypeError, AttributeError) as e:
                wrong = str(e)
        with open(os.path.join(self.own, "mind.jsonl"), "a") as f:
            f.write(json.dumps({"time": time.strftime("%F %T"), "date": call["date"], "month": call["month"], "kind": kind,
                                "second": call["second"], "model": a.get("answered_by") or model_for(self.s, kind) if self.model.name == "claude" else self.model.name, "seconds": call["seconds"], **a, "wrong": wrong,
                                "used": d, "question": call["text"]}) + "\n")
        self.look()                         # months may have passed meanwhile
        if a.get("error") and self.s["limit_minutes"] and NOT_SERVED.search(a["error"]):
            return self.close(a["error"])
        if wrong:
            if not call["second"]:
                return self.ask(kind, wrong)
            self.note("%s question without a usable answer, the autopilot goes on alone: %s" % (kind, wrong))
            return self.done(kind)
        st["notes"], st["news"] = d["notes"], st["news"][call["news"]:] if kind == "small" else st["news"]
        if kind == "yearly":
            st["settings"].update(d["settings"])
            st["plan"] = d["orders"] or None
            st["plan_result"] = "%s: %s" % (call["date"], d["aim"])
            st["book"].append({"kind": "plan", "date": call["date"], "aim": d["aim"], "reason": d["reason"], "orders": len(d["orders"]), "result": ""})
        elif d["move"]:
            self.order(d, call)
        self.done(kind)

    def close(self, error):
        self.closed_until = time.time() + self.s["limit_minutes"] * 60
        self.note("the account doesn't answer (%s): the autopilot goes on alone, nothing is asked before %s" % (
            error, time.strftime("%H:%M", time.localtime(self.closed_until))))

    def order(self, d, call):
        """The move goes to the game if it is still open in the newest view; its number may be another one there."""
        st, m = self.state, d["move"]
        same = lambda x: all(x.get(k) == m.get(k) for k in ("kind", "city", "good", "route", "resource"))
        now = next((x for x in self.view["moves"] if same(x)), None)
        ids = [l["id"] for l in m.get("legions", [])]
        if now and m["kind"] in ARMY and not set(ids) <= {l["id"] for l in now["legions"]}:
            now = None
        what = {"attack": "attack with legions " + ", ".join(map(str, ids)), "raid": "raid with legions " + ", ".join(map(str, ids)), "squeeze": "squeeze on %s at %s" % (m.get("good"), m.get("city")),
                "blockade": "blockade at %s" % m.get("city"), "spy": "a spy", "home": "call the men home"}[m["kind"]]
        st["past"] = (st["past"] + [{"date": call["date"], "what": what, "result": "Under way." if now else "It was too late for it."}])[-30:]
        st["book"].append({"kind": "move", "date": call["date"], "what": what, "reason": d["reason"], "result": st["past"][-1]["result"]})
        if now:
            st["order"] += 1
            st["waiting"] = {"order": st["order"], "month": self.view["month"]}
            self.save()                     # first here, so that a number is never used twice
            self.write(os.path.join(self.folder, "orders"), {"order": st["order"], "turn": self.turn, "save": os.path.basename(self.own),
                       "month": self.view["month"], "move": now["n"],
                       **{k: now[k] for k in MOVE_FIELDS if k in now}, **({"legions": ids} if ids else {})})

    def stop(self):
        """A question that was out is asked again at the next start; what it may have cost is written down."""
        self.model.stop()
        if self.call:
            self.call["thread"].join(5)
