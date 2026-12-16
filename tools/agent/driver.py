#!/usr/bin/env python3
"""driver.py: a lean governor loop for the c3 tool server (no Claude Code helper, no growing transcript).

  driver.py --save "Syracusae 03-12-26 21-40.svx" --dir RUNDIR --years 5 --model anthropic/claude-haiku-5.5 \
            --review-model anthropic/claude-sonnet-5.5 --playbook DIR [--max-dollars 0.10] [--reasoning low]

Tiered: --model (cheap, default Haiku) plays every quarter (at most 4 replies, each turn ends with `c3 advance 3`) and, at
each year end, makes a short review call (at most 2 replies) that writes "Lessons and plan for next year: ...". --review-model
(default Sonnet) is the strategist: one combined review-and-plan call (one reply, "Plan for next year: ...") at the end of
every --strategist-every years (default 3; 0 = never, Haiku alone). The latest plan heads every turn's message. Each call is a
fresh conversation: cached system prompt (driver-system.md + the game's controls sheet), then one user message. --max-dollars
(default 0.10) is checked against an estimate before every call.
--model scripted:FILE replays canned replies.
The API key is read from OPENROUTER_API_KEY only and is never printed or written."""
import argparse, json, os, re, shutil, subprocess, sys, time, urllib.error, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
C3 = os.path.join(HERE, "c3")
URL = "https://openrouter.ai/api/v1/chat/completions"
MAX_REPLIES = 4
LOOK_CHARS = 2500      # a look result is cut here: every later reply in the turn sends it again
REVIEW_REPLIES = 2
PLAN_REPLIES = 1      # the strategist puts all its tool calls in one reply
QUARTERS = 4          # turns per game year
PLAN_STARTS = ("plan for next year", "lessons and plan for next year")
NUDGE = "You have not acted this turn. Act on the plan, or explain why not."
LAST_REPLY = ("This is your last reply of this turn and you have only looked so far. Call act now with the order or orders "
              "your plan and the numbers call for (or journal_add and end_turn if you truly have nothing to change); "
              "looking again is not offered.")
LESSONS_NUDGE = ("This is the year's last turn. Before you end it, call journal_add with one entry starting 'Lessons and plan "
                 "for next year:' (what worked, what did not, two or three priorities). It heads every turn of next year.")
# $ per million tokens: input, output, cache read, cache write
PRICES = {"haiku": (0.10, 0.50, 0.01, 0.125), "sonnet": (2.0, 10.0, 0.10, 2.5)}
def price(model, kind=""):
    scripted = model.startswith("scripted")
    return PRICES["sonnet" if ("sonnet" in model or (scripted and kind == "plan")) else "haiku"]
MONTHS = 3

def fn(name, desc, props, req=()):
    return {"type": "function", "function": {"name": name, "description": desc,
            "parameters": {"type": "object", "properties": props, "required": list(req)}}}
S = lambda d: {"type": "string", "description": d}
JOURNAL = fn("journal_add", "Add a short journal entry (what you did, why, what to watch). It is shown to you next turn.",
             {"text": S("one or two lines")}, ["text"])
END = fn("end_turn", "Finish this turn.", {})
PLAY_TOOLS = [
    fn("look", "Read screens of the game, e.g. 'status; housing', 'building 60 60', 'sites market', 'supply', 'advisor trade'.",
       {"text": S("screens separated by ';'")}, ["text"]),
    fn("try", "Run the plan forward on a copy of the city and compare with doing nothing. Changes nothing.",
       {"months": {"type": "integer", "description": "1 to 24"},
        "plan": {"description": "a JSON orders list, or a recipe name"}}, ["months", "plan"]),
    fn("act", "Do it for real. Give orders (JSON list) or a recipe name.",
       {"orders": {"description": "a JSON list of order objects (see the controls sheet)"}, "recipe": S("recipe name")}),
    fn("memory_search", "Search playbook notes and recipes by words.", {"words": S("words")}, ["words"]),
    fn("predict", "Record a prediction to be checked later.", {"text": S("what you expect")}, ["text"]),
    JOURNAL, END]
STRATEGIST_TOOLS = [
    fn("memory_add_note", "Add a general playbook note (no coordinates; numbers as evidence).",
       {"id": S("short-id"), "topic": {"type": "array", "items": {"type": "string"}}, "note": S("the lesson"),
        "evidence": S("numbers"), "confidence": {"type": "string", "enum": ["low", "medium", "high"]}}, ["id", "topic", "note"]),
    fn("memory_edit_note", "Revise a note (note and confidence replace; evidence is appended).",
       {"id": S("note id"), "note": S("new text"), "evidence": S("more evidence"),
        "confidence": {"type": "string", "enum": ["low", "medium", "high"]}}, ["id"]),
    fn("memory_confidence", "Raise or lower a note's confidence.",
       {"id": S("note id"), "direction": {"type": "string", "enum": ["up", "down"]}}, ["id", "direction"]),
    fn("memory_merge", "Merge a duplicate note into another.", {"keep": S("id"), "drop": S("id")}, ["keep", "drop"]),
    fn("journal_add", "Add a journal entry. Required: one entry starting 'Plan for next year:' with two or three concrete "
       "priorities. It is shown to the player first, every turn of next year.", {"text": S("the entry")}, ["text"]),
    END]
# the yearly Haiku review may only change confidence, add one note and write its journal entry
REVIEW_TOOLS = [t for t in STRATEGIST_TOOLS if t["function"]["name"] in
                ("memory_add_note", "memory_confidence", "journal_add", "end_turn")]
REVIEW_TOOLS = [dict(t, function=dict(t["function"], description="Add a journal entry. Required: one entry starting "
                    "'Lessons and plan for next year:' (what worked, what did not, two or three priorities). It is shown to the "
                    "player first, every turn of next year.")) if t["function"]["name"] == "journal_add" else t
                for t in REVIEW_TOOLS]

class Spent(Exception):
    pass

class Run:
    def __init__(self, a):
        self.a = a
        self.dir = os.path.abspath(a.dir)
        os.makedirs(self.dir, exist_ok=True)
        self.env = dict(os.environ, FORK_AGENT_DIR=self.dir)
        self.dollars = 0
        self.stats = {}   # model -> calls, in, cached, cw (cache write), out, dollars
        self.warm = {}    # model -> its system prompt was sent before (so a cache read is expected)
        self.plan = ""
        self.secs = 0.0
        self.t0 = time.time()
        self.script = None
        if a.model.startswith("scripted:"):
            self.script = json.load(open(a.model[9:]))
            a.review_model = a.model
        self.key = os.environ.get("OPENROUTER_API_KEY", "")
        self.log = open(os.path.join(self.dir, "driver.jsonl"), "a")
        self.sp = os.path.join(self.dir, "driver_state.json")
        st = json.load(open(self.sp)) if os.path.exists(self.sp) else {}
        self.turns_done = st.get("turns", 0)
        self.dollars = st.get("dollars", 0)
        self.stats = st.get("stats", {})
        self.plan = st.get("plan", "")
        self.secs = st.get("secs", 0.0)
        self.script_pos = st.get("script_pos", 0)
        self.used = st.get("used", {})    # year -> number of strategist calls on request
        self.turn_now = self.turns_done + 1
        self.last_alarm = -99
        self.last_escalate = -99
        self.streak = {}
        self.manual_cache = None

    def save_state(self):
        json.dump({"turns": self.turns_done, "dollars": self.dollars, "stats": self.stats, "plan": self.plan,
                   "secs": self.secs, "script_pos": self.script_pos, "used": self.used}, open(self.sp, "w"))

    # ---- the game
    def c3(self, *args):
        try:
            p = subprocess.run([sys.executable, C3] + list(args), env=self.env, capture_output=True, text=True, timeout=700)
            return (p.stdout + p.stderr).strip()
        except subprocess.TimeoutExpired:
            return "ERROR: c3 timed out"

    def start_game(self):
        env = dict(self.env, FORK_AGENT_PLAYBOOK=os.path.abspath(self.a.playbook),
                   FORK_SIM_SAVE_OUT=os.path.join(self.dir, "run.svx"))
        resume = os.path.exists(os.path.join(self.dir, "state.json"))
        cmd = [os.path.join(HERE, "start.sh")] + (["--resume", self.dir] if resume else [self.a.save, self.dir])
        if not resume:
            os.makedirs(self.a.playbook, exist_ok=True)
            for f in ("notes.json", "recipes.json"):  # an empty playbook dir starts from the repo's playbook
                if not os.path.exists(os.path.join(self.a.playbook, f)) and os.path.exists(os.path.join(ROOT, "tools/plays", f)):
                    shutil.copy(os.path.join(ROOT, "tools/plays", f), self.a.playbook)
        p = subprocess.run(cmd, env=env, capture_output=True, text=True)
        out = (p.stdout + p.stderr).strip()
        print(out.splitlines()[-1] if out else "start.sh gave no output")
        if p.returncode != 0 or "ready" not in out:
            raise SystemExit("game did not start: " + out[-300:])
        return resume

    # ---- the model
    def post(self, body):
        data = json.dumps(body).encode()
        err = ""
        for attempt in range(4):
            req = urllib.request.Request(URL, data=data, headers={
                "Content-Type": "application/json", "Authorization": "Bearer " + self.key,
                "X-Title": "c3-governor-driver"})
            try:
                with urllib.request.urlopen(req, timeout=300) as r:
                    j = json.loads(r.read())
                if "choices" in j and j["choices"]:
                    return j
                err = "no choices: " + json.dumps(j.get("error", ""))[:200]
            except urllib.error.HTTPError as e:
                err = "HTTP %d %s" % (e.code, e.read()[:200].decode("utf8", "replace"))
                if e.code in (400, 401, 402, 403):
                    break
            except (urllib.error.URLError, TimeoutError, OSError, ValueError) as e:
                err = "%s" % type(e).__name__
            time.sleep(2 ** attempt * 2)
        raise SystemExit("model call failed: " + err)

    def model_call(self, model, system, messages, tools, turn, kind):
        est = self.estimate(model, system, messages, tools, kind)
        if self.dollars + est > self.a.max_dollars:
            raise Spent("next %s call would cost about $%.4f" % (kind, est))
        t = time.time()
        if self.script is not None:
            if self.script_pos < len(self.script):
                calls = self.script[self.script_pos]
            else:
                calls = [{"name": "end_turn", "arguments": {}}]
            self.script_pos += 1
            msg = {"role": "assistant", "content": None, "tool_calls": [
                {"id": "call_%d_%d" % (self.script_pos, i), "type": "function",
                 "function": {"name": c["name"], "arguments": json.dumps(c.get("arguments", {}))}} for i, c in enumerate(calls)]}
            usage = {"prompt_tokens": 0, "completion_tokens": 0, "cost": 0, "prompt_tokens_details": {"cached_tokens": 0}}
        else:
            if not self.key:
                raise SystemExit("OPENROUTER_API_KEY is not set")
            # the strategist runs years apart, so a cache mark on its prompt would only pay the write premium
            mark = {"cache_control": {"type": "ephemeral"}} if kind != "plan" else {}
            body = {"model": model, "messages": [{"role": "system", "content": [
                        dict({"type": "text", "text": system}, **mark)]}] + (self.cached(messages) if kind != "plan" else messages),
                    "tools": tools, "tool_choice": "auto", "usage": {"include": True},
                    "max_tokens": {"plan": self.a.review_max_tokens, "review": 1000}.get(kind, 1200)}
            effort = self.a.review_reasoning if kind == "plan" else self.a.reasoning   # one setting per model role
            if effort:
                body["reasoning"] = {"effort": effort}
            j = self.post(body)
            msg = j["choices"][0]["message"]
            usage = j.get("usage") or {}
        secs = time.time() - t
        det = usage.get("prompt_tokens_details") or {}
        cached, cw = det.get("cached_tokens", 0), det.get("cache_write_tokens", 0)
        pin, pout = usage.get("prompt_tokens", 0), usage.get("completion_tokens", 0)
        cost = usage.get("cost")
        if cost is None:
            p = price(model, kind)
            cost = ((pin - cached - cw) * p[0] + pout * p[1] + cached * p[2] + cw * p[3]) / 1e6
        self.warm[model] = True
        key = ("%s (scripted)" % ("sonnet" if kind == "plan" else "haiku")) if self.script is not None else model
        st = self.stats.setdefault(key, {"calls": 0, "in": 0, "cached": 0, "cw": 0, "out": 0, "dollars": 0})
        for k, v in (("calls", 1), ("in", pin), ("cached", cached), ("cw", cw), ("out", pout), ("dollars", cost)):
            st[k] += v
        self.dollars += cost
        self.secs += secs
        names = [c["function"]["name"] for c in msg.get("tool_calls") or []]
        self.log.write(json.dumps({"turn": turn, "kind": kind, "model": model, "input": pin,
                                   "output": pout, "cached": cached, "cache_write": cw, "cost": round(cost, 5),
                                   "seconds": round(secs, 1), "tools": names}) + "\n")
        self.log.flush()
        keep = {k: msg[k] for k in ("role", "content", "tool_calls", "reasoning_details") if msg.get(k) is not None}
        keep.setdefault("role", "assistant")
        keep.setdefault("content", "")
        return keep

    @staticmethod
    def cached(messages):
        """The turn so far with a cache mark on its last user or tool message, so the next reply reads it at the cache price."""
        out = list(messages)
        for i in range(len(out) - 1, -1, -1):
            m = out[i]
            if m.get("role") in ("user", "tool") and isinstance(m.get("content"), str) and m["content"]:
                out[i] = dict(m, content=[{"type": "text", "text": m["content"], "cache_control": {"type": "ephemeral"}}])
                break
        return out

    def estimate(self, model, system, messages, tools, kind):
        """Upper-ish estimate of one call's cost in dollars, from the size of what is sent."""
        p = price(model, kind)
        fixed = (len(system) + len(json.dumps(tools))) / 3.5   # cached after the first call to this model
        last = len(json.dumps(messages[-1:])) / 3.5            # only the newest message is new; the rest was cached
        var = last + (len(json.dumps(messages)) / 3.5 - last) * p[2] / p[0]
        out = {"plan": self.a.review_max_tokens, "review": 800}.get(kind, 500)
        return (fixed * (p[2] if self.warm.get(model) else p[3]) + var * p[0] + out * p[1]) / 1e6

    # ---- tools
    def run_tool(self, name, a, review):
        g = lambda k, d="": a.get(k, d) if isinstance(a, dict) else d
        js = lambda v: v if isinstance(v, str) else json.dumps(v)
        if name == "look":
            out = self.c3("look", str(g("text", "status")))
            return out if len(out) <= LOOK_CHARS else out[:LOOK_CHARS] + "\n(cut at %d characters: ask for fewer screens at a time)" % LOOK_CHARS
        if name == "try":
            plan = g("plan")
            plan = plan.strip() if isinstance(plan, str) else plan
            if isinstance(plan, list):
                plan = {"orders": plan}
            if isinstance(plan, str) and plan[:1] in "[{":
                plan = json.loads(plan)
                plan = {"orders": plan} if isinstance(plan, list) else plan
            return self.c3("try", str(g("months", 6)), plan if isinstance(plan, str) else json.dumps(plan))
        if name == "act":
            o, r = g("orders"), g("recipe")
            if o:
                if isinstance(o, str):
                    o = json.loads(o)
                out = self.c3("act", json.dumps({"orders": o} if isinstance(o, list) else o))
            elif r:
                out = self.c3("act", "recipe " + str(r))
            else:
                return "ERROR: give orders or recipe"
            self.ledger_add(o if isinstance(o, list) else (o.get("orders", []) if isinstance(o, dict) else []), r, out)
            return out
        if name == "memory_search":
            return self.c3("memory", "search", str(g("words")))
        if name == "predict":
            return self.c3("predict", str(g("text")))
        if name == "journal_add":
            if (review or self.turn_now % QUARTERS == 0) and str(g("text")).lstrip().lower().startswith(PLAN_STARTS):
                self.plan = str(g("text")).strip()
            return self.c3("journal", "add", str(g("text")))
        if name == "memory_add_note":
            note = {k: g(k) for k in ("id", "topic", "note", "evidence", "confidence") if g(k) != ""}
            return self.c3("memory", "add-note", json.dumps(note))
        fixed = lambda i: str(i).startswith("rule-")   # game-rule notes come from the source and stay as written
        if name == "memory_edit_note" and fixed(g("id")) or name == "memory_merge" and fixed(g("drop")) or \
                name == "memory_confidence" and fixed(g("id")) and g("direction") == "down":
            return "ERROR: rule- notes are the game's own rules and cannot be changed; add a separate note instead"
        if name == "memory_edit_note":
            f = {k: g(k) for k in ("note", "evidence", "confidence") if g(k) != ""}
            return self.c3("memory", "edit-note", str(g("id")), json.dumps(f))
        if name == "memory_confidence":
            return self.c3("memory", "confidence", str(g("id")), str(g("direction")))
        if name == "memory_merge":
            return self.c3("memory", "merge", str(g("keep")), str(g("drop")))
        return "ERROR: unknown tool " + name

    def conversation(self, model, system, user, tools, turn, kind):
        """Several replies; tool calls run in order; ends on end_turn or after the reply limit."""
        messages = [{"role": "user", "content": user}]
        review = kind in ("review", "plan")
        limit = PLAN_REPLIES if kind == "plan" else REVIEW_REPLIES if review else MAX_REPLIES
        tag = {"review": "r", "plan": "S"}.get(kind, "")
        acted = journaled = nudged = lessons = asked_lessons = False
        yearend = kind == "play" and turn % QUARTERS == 0
        short = model.split("/")[-1]
        month = turn * MONTHS
        for n in range(limit):
            use = tools
            if kind == "play" and n == limit - 1 and n > 0 and not acted:
                # the last reply of a turn that has only looked: only the tools that change something are offered
                messages.append({"role": "user", "content": LAST_REPLY})
                use = [t for t in tools if t["function"]["name"] in ("act", "try", "journal_add", "end_turn")]
            msg = self.model_call(model, system, messages, use, turn, kind)
            messages.append(msg)
            calls = msg.get("tool_calls") or []
            if not calls:
                print("[m%02d%s] %s: (no tool call)" % (month, tag, short))
                break
            done = False
            parts = []
            for c in calls:
                name = c["function"]["name"]
                raw = c["function"].get("arguments") or "{}"
                if name == "end_turn":
                    if not review and not acted and not journaled and not nudged:
                        nudged = True
                        out = NUDGE
                    elif yearend and not lessons and not asked_lessons:
                        asked_lessons = True
                        out = LESSONS_NUDGE
                    else:
                        done = True
                        out = "Turn ends."
                    messages.append({"role": "tool", "tool_call_id": c["id"], "content": out})
                    parts.append("end_turn() -> " + out[:80])
                    continue
                if done:
                    messages.append({"role": "tool", "tool_call_id": c["id"], "content": "Not run: the turn had ended."})
                    continue
                try:
                    args = json.loads(raw)
                    out = self.run_tool(name, args, review)
                except (ValueError, TypeError) as e:
                    out = "ERROR: bad arguments (%s)" % type(e).__name__
                if name in ("act", "try"):
                    acted = True
                if name == "journal_add":
                    journaled = True
                    lessons = lessons or str(args.get("text", "")).lstrip().lower().startswith(PLAN_STARTS) if isinstance(args, dict) else lessons
                messages.append({"role": "tool", "tool_call_id": c["id"], "content": out or "(no output)"})
                parts.append("%s(%s) -> %s" % (name, re.sub(r"\s+", " ", raw)[:70], re.sub(r"\s+", " ", out or "")[:80]))
            print("[m%02d%s] %s: %s" % (month, tag, short, " | ".join(parts)))
            if done:
                break
        with open(os.path.join(self.dir, "trace.jsonl"), "a") as f:  # what the model saw and did, for reading later
            f.write(json.dumps({"turn": turn, "kind": kind, "messages": messages}) + "\n")

    # ---- messages built by the driver
    def keywords(self, housing):
        words = []
        table = [("religio|temple", ["temple", "religion"]), ("food|market", ["food", "market"]), ("bath", ["bathhouse"]),
                 ("pottery", ["pottery"]), ("furniture", ["furniture"]), ("oil", ["oil"]), ("wine", ["wine"]),
                 ("desirab", ["desirability"]), ("water|well|fountain", ["water", "well"]),
                 ("entertain|theat|amphi|colosse", ["entertainment", "theater"]), ("school|academy|library", ["education"]),
                 ("doctor|hospital|barber|clinic", ["health"]), ("tax|money|treasur", ["money"]), ("tent|sunken|crowd", ["housing"])]
        for line in housing.splitlines():
            m = re.match(r"- \d+ houses, \d+ people: (.*)", line)
            if m:
                for pat, ws in table:
                    if re.search(pat, m.group(1).lower()):
                        words += [w for w in ws if w not in words]
        return words

    CORE_RULES = ("rule-evolve-check", "rule-money-first", "rule-unchanged-order", "rule-treasury", "rule-tax-income",
                  "rule-money-ladder", "rule-wages-cost", "rule-entertainment-points", "rule-market-supply", "rule-food")

    def rules_text(self, core_only=False):
        """The fixed game-rule notes (rule-...) from the repo, once in the cached system prompt instead of in every turn."""
        try:
            notes = json.load(open(os.path.join(ROOT, "tools/plays", "notes.json"))).get("notes", [])
        except (OSError, ValueError):
            return ""
        rules = [n for n in notes if str(n.get("id", "")).startswith("rule-") and (not core_only or n["id"] in self.CORE_RULES)]
        return ("\n# Game rules (from the game's code; fixed)\n" + "\n".join("- %s: %s" % (n["id"], n["note"]) for n in rules) + "\n") if rules else ""

    def manual_all(self):
        """The manual- notes from tools/plays/manual.json; none unless --manual on. A missing or unreadable file means none."""
        if self.a.manual != "on":
            return []
        if self.manual_cache is None:
            try:
                notes = json.load(open(os.path.join(ROOT, "tools/plays", "manual.json"))).get("notes", [])
                self.manual_cache = [n for n in notes if isinstance(n, dict) and str(n.get("id", "")).startswith("manual-")]
            except (OSError, ValueError, AttributeError, TypeError):
                self.manual_cache = []
        return self.manual_cache

    @staticmethod
    def manual_fit(notes, budget, cap, tier):
        """'- id: note' lines for the notes that fit the character budget and the cap; the rest are skipped with a warning."""
        lines, size = [], 0
        for i, n in enumerate(notes):
            line = "- %s: %s" % (n["id"], n.get("note", ""))
            if len(lines) == cap or size + len(line) + 1 > budget:
                if tier != "trigger":
                    print("manual: skipped %d %s note(s) past the budget or cap" % (len(notes) - i, tier))
                break
            lines.append(line)
            size += len(line) + 1
        return lines

    def manual_block(self, tier, budget, cap=None):
        """The manual notes of one tier under their heading for a system prompt, and how many were included."""
        lines = self.manual_fit([n for n in self.manual_all() if n.get("tier") == tier], budget, cap, tier)
        return ("\n# From the game's manual (advice; the game rules above win unless a note says it replaces one)\n" + "\n".join(lines) + "\n") if lines else "", len(lines)

    def manual_triggers(self, housing):
        """Up to two trigger notes whose topic shares a word with this turn's housing blocker."""
        words = set(self.keywords(housing))
        hits = [n for n in self.manual_all() if n.get("tier") == "trigger" and words & set(n.get("topic") or [])]
        return self.manual_fit(hits, 1200, 2, "trigger")

    ALWAYS = ()

    def notes_for(self, housing):
        """Three core game rules every turn, then the notes matching the housing groups, as 'id (confidence): note'."""
        seen, out = set(), []
        for w in list(self.ALWAYS) + self.keywords(housing):
            for line in self.c3("memory", "search", w).splitlines():
                if not line.startswith("{"):
                    continue
                try:
                    n = json.loads(line)
                except ValueError:
                    continue
                if "name" in n and "id" not in n:   # a recipe
                    if ("r", n["name"]) not in seen:
                        seen.add(("r", n["name"]))
                        out.append("recipe %s: %s" % (n["name"], str(n.get("why", ""))[:300]))
                    continue
                if not n.get("id") or str(n.get("id")).startswith(("rule-", "manual-")) or n.get("id") in seen or (w in self.ALWAYS and n.get("id") != "rule-" + w[5:].replace(" ", "-")):
                    continue
                seen.add(n.get("id"))
                out.append("%s (%s): %s" % (n.get("id"), n.get("confidence", "?"), n.get("note", "")[:600]))
        return out[:6]

    def journal_tail(self, n=4):
        entries = []
        for line in self.c3("journal").splitlines():
            if line.startswith("["):
                entries.append(line)
            elif entries:
                entries[-1] += "\n" + line
        return entries[-n:]

    def reports(self, n):
        p = os.path.join(self.dir, "reports.jsonl")
        if not os.path.exists(p):
            return []
        return [json.loads(l) for l in open(p) if l.strip()][-n:]

    def play_message(self, turn):
        look = self.c3("look", "status; housing; ratings; advisor finance")
        housing = look.split("== housing", 1)[-1].split("== ratings", 1)[0]
        j = self.journal_tail()
        notes = self.notes_for(housing)
        trig = self.manual_triggers(housing)
        mtxt = ("\n\n== From the game's manual (advice)\n%s" % "\n".join(trig)) if trig else ""
        yearend = turn % QUARTERS == 0
        extra = ("\n\n== Last turn of the year: also review it\nBesides acting, judge the year from the trends and your orders: "
                 "memory_confidence up or down on a learned note the year confirmed or contradicted, at most ONE new general "
                 "note (memory_add_note) for a real surprise, and journal_add one entry that starts 'Lessons and plan for "
                 "next year:' (what worked, what did not, two or three priorities). It heads every turn of next year.\n"
                 "Predictions to check:\n%s") % self.c3("review")[:1200] if yearend else ""
        return ("Turn %d (quarter %d of year %d; %d turns in all). Every turn ends with three months passing.\n\n"
                "== Plan (latest review)\n%s\n\n== Trends (end of each quarter)\n%s\n\n%s"
                "== Your orders and what followed (judge your own work: did it move the group it aimed at?)\n%s\n\n%s\n\n"
                "== Your last journal entries\n%s\n\n"
                "== Learned playbook notes that match the housing problems (the game rules are in your instructions)\n%s%s%s\n") % (
            turn, (turn - 1) % QUARTERS + 1, (turn - 1) // QUARTERS + 1, self.a.years * QUARTERS, self.plan or "(none yet: act on the biggest housing group, money and food)",
            self.trends_text(6), self.alerts_text(), self.ledger_text(4), look,
            "\n".join(j) if j else "(none yet)", "\n".join(notes) if notes else "(no match)", mtxt, extra)

    def review_message(self, turn):
        """Short year-end review for the cheap model."""
        reps = "\n\n".join(r["text"][:1000] for r in self.reports(4)) or "(none)"
        return ("Year-end review (turn %d). Look back at the year. If the review shows a note was confirmed or contradicted, "
                "memory_confidence it up or down; you may add ONE short general note (memory_add_note) for a real surprise. "
                "Then journal_add one entry that starts 'Lessons and plan for next year:' with what worked, what did not and "
                "two or three concrete priorities, then end_turn. Put all tool calls in the first reply.\n\n"
                "== Trends\n%s\n\n== Orders this year and what followed\n%s\n\n"
                "== review (predictions)\n%s\n\n== memory tidy\n%s\n\n== The year's advance reports\n%s\n") % (
            turn, self.trends_text(4), self.ledger_text(4), self.c3("review")[:2500], self.c3("memory", "tidy")[:1500], reps)

    def strategist_message(self, turn, why):
        learned = "\n".join(l for l in self.c3("memory", "list").splitlines() if "rule-" not in l and "manual-" not in l)[:1500]
        drill = ""
        if "alert lasted" in why:  # an alert that would not go away: show the screens the governor should have drilled into
            fin = self.c3("look", "advisor finance")
            drill = "\n== Finance (the Money and Trade lines)\n%s\n== Supply chains\n%s\n== Routes\n%s\n" % (
                "\n".join(l for l in fin.splitlines() if l.startswith(("Money:", "Trade:", "Finance advisor")))[:1500],
                self.c3("look", "supply")[:1800], self.c3("look", "routes")[:1200])
        return ("Strategist review and plan (turn %d; reason: %s). You have ONE reply: put every tool call in it. Make "
                "your FIRST call journal_add with one entry that starts 'Plan for next year:' and two or three concrete "
                "priorities that answer the reason. Then, if worthwhile, tidy the learned notes (confidence up or down from "
                "the evidence below, one short general note for a surprise, merge true duplicates; the rule- notes are fixed).\n\n== status\n%s\n\n"
                "== Trends\n%s\n\n== Orders and what followed (last 6 quarters)\n%s\n\n== Predictions\n%s\n\n"
                "== Learned notes\n%s\n\n== Plan so far\n%s\n%s") % (
            turn, why, self.c3("look", "status")[:800], self.trends_text(8), self.ledger_text(6), self.c3("review")[:1000],
            learned or "(none)", self.plan or "(none)", drill)

    # ---- feedback: what the governor did and what changed (facts from the game, no rules)
    def ledger_add(self, orders, recipe, out):
        h = self.history()
        rec = {"turn": self.turn_now, "month": h[-1].get("gm_month") if h else None, "recipe": recipe or "",
               "orders": [{k: v for k, v in o.items() if k in ("do", "what", "type", "x", "y", "value", "reach")}
                          for o in orders if isinstance(o, dict)],
               "result": [l.strip() for l in (out or "").splitlines() if l.strip().startswith("-")][:12]}
        with open(os.path.join(self.dir, "ledger.jsonl"), "a") as f:
            f.write(json.dumps(rec) + "\n")

    def ledger(self):
        p = os.path.join(self.dir, "ledger.jsonl")
        return [json.loads(l) for l in open(p)] if os.path.exists(p) else []

    @staticmethod
    def need_name(text):
        t = re.sub(r"\s+", " ", text).strip()
        t = re.sub(r"^This house cannot evolve[.,]?\s*(as it\s+|It\s+)?", "", t, flags=re.I)
        t = re.sub(r"^You need to improve the ", "improve the ", t)
        return t[:70]

    @classmethod
    def needs_map(cls, row):
        return {cls.need_name(g["text"]): g["houses"] for g in (row or {}).get("needs", [])}

    def trends_text(self, n=8):
        h = [r for r in self.history() if "level" in r][-(n + 1):]
        if not h:
            return "(no history yet)"
        lines = ["date | house level | people | treasury (change) | income/expenses this year | unemployed | biggest waiting group"]
        prev = None
        for r in h:
            d = "" if prev is None else " (%+d)" % (r["treasury"] - prev["treasury"])
            top = max(r.get("needs", []), key=lambda g: g["houses"], default=None)
            lines.append("%s | %.2f | %d | %d%s | %s/%s | %s%% | %s" % (
                r.get("date", "?"), r["level"], r.get("people", 0), r["treasury"], d, r.get("income", "?"),
                r.get("expenses", "?"), r.get("unemployment", "?"),
                ("%d houses: %s" % (top["houses"], self.need_name(top["text"])[:60])) if top else "-"))
            prev = r
        return "\n".join(lines)

    def ledger_text(self, quarters=8):
        """Each recent turn: the orders, where things landed (and how far from the aim), and what changed by the next quarter."""
        led = self.ledger()
        if not led:
            return "(no orders yet)"
        h = [r for r in self.history() if "level" in r]
        by_month = {r.get("gm_month"): i for i, r in enumerate(h)}
        first = max(1, self.turn_now - quarters)
        out, counts = [], {}
        for e in led:
            for o in e["orders"]:
                k = (o.get("do"), o.get("what") or o.get("type"), o.get("x"), o.get("y"))
                if k[1]:
                    counts[k] = counts.get(k, 0) + 1
        for t in range(first, self.turn_now):
            es = [e for e in led if e["turn"] == t]
            if not es:
                continue
            aims = [(o["x"], o["y"]) for e in es for o in e["orders"] if isinstance(o.get("x"), int) and isinstance(o.get("y"), int)]
            parts = []
            for e in es:
                if e["recipe"]:
                    parts.append("recipe " + e["recipe"])
                for o in e["orders"]:
                    what = o.get("what") or o.get("type") or o.get("value", "")
                    k = (o.get("do"), o.get("what") or o.get("type"), o.get("x"), o.get("y"))
                    rep = counts.get(k, 1)
                    parts.append("%s %s%s%s" % (o.get("do"), what, " aimed at (%s,%s)" % (o["x"], o["y"]) if "x" in o else "",
                                               " [ordered %d times in this run]" % rep if rep > 1 else ""))
                for l in e["result"]:
                    m = re.search(r"\bat \((\d+),(\d+)\)", l)
                    off = ""
                    if m and aims and re.search(r"built|cleared", l) and "not built" not in l and "tiles from" not in l:
                        x, y = int(m.group(1)), int(m.group(2))
                        dist = min(abs(x - a) + abs(y - b) for a, b in aims)
                        off = " [%d tiles from the aim%s]" % (dist, ", far" if dist > 8 else "")
                    parts.append("  " + l[:150] + off)
            # what changed over the quarter after the turn
            i = by_month.get(es[0]["month"])
            change = ""
            if i is not None and i + 1 < len(h):
                a, b = h[i], h[i + 1]
                na, nb = self.needs_map(a), self.needs_map(b)
                keys = sorted(set(na) | set(nb), key=lambda k: -max(na.get(k, 0), nb.get(k, 0)))
                moved = ["%s %d->%d" % (k[:55], na.get(k, 0), nb.get(k, 0)) for k in keys if na.get(k, 0) != nb.get(k, 0)][:4]
                if not moved and keys:
                    moved = ["none changed (biggest: %s %d)" % (keys[0][:55], na.get(keys[0], nb.get(keys[0], 0)))]
                change = "  => next quarter: house level %.2f->%.2f, treasury %+d; waiting groups: %s" % (
                    a["level"], b["level"], b["treasury"] - a["treasury"], "; ".join(moved) or "-")
            out.append("Turn %d:\n  " % t + "\n  ".join(parts) + ("\n" + change if change else ""))
        return "\n".join(out) or "(no orders in the last %d turns)" % quarters

    # ---- the strategist
    def history(self):
        p = os.path.join(self.dir, "history.jsonl")
        if not os.path.exists(p):
            return []
        out = []
        for l in open(p):
            try:
                out.append(json.loads(l))
            except ValueError:
                pass
        return out

    ALERT_DRILL = {
        "low_treasury": "look advisor finance; look supply; look routes",
        "treasury_falling": "look advisor finance; look supply; look routes",
        "exports_stopped": "look supply; look chain <the good set to export>; look routes",
        "people_falling": "look housing; look advisor labour; look advisor finance",
        "favour_low": "look ratings; the Caesar requests; salary",
    }

    def alerts_now(self):
        """Indicators the game computes each quarter, each with where to look. Raising tax is the last lever."""
        h = [r for r in self.history() if "level" in r and not r.get("start")]
        if len(h) < 2:
            return {}
        now, out = h[-1], {}
        tre = [r.get("treasury", 0) for r in h[-4:]]
        if now.get("treasury", 0) < 500:
            out["low_treasury"] = "treasury %d Dn, under 500" % now.get("treasury", 0)
        if len(tre) == 4 and tre[0] > tre[1] > tre[2] > tre[3] and tre[3] < 0.8 * tre[0]:
            out["treasury_falling"] = "treasury fell three quarters in a row: %s" % " > ".join(str(t) for t in tre)
        if now.get("last_exports", 0) > 300 and now.get("exports", 0) == 0 and now.get("month", 0) >= 3:
            out["exports_stopped"] = "exports earned %d Dn last year and nothing this year so far" % now["last_exports"]
        if len(h) >= 3 and h[-3].get("people", 0) > 300 and now.get("people", 0) < 0.95 * h[-3]["people"]:
            out["people_falling"] = "people fell from %d to %d in two quarters" % (h[-3]["people"], now["people"])
        if len(h) >= 3 and now.get("favour", 99) < 30 and now.get("favour", 99) < h[-3].get("favour", 0):
            out["favour_low"] = "favour %d and falling" % now["favour"]
        return out

    def alerts_text(self):
        a = self.alerts_now()
        if not a:
            return ""
        lines = ["- %s. Look: %s." % (txt, self.ALERT_DRILL[k]) for k, txt in a.items()]
        return ("== Alerts (computed by the game; drill into the screens named before acting; raising tax is the last lever, "
                "after coverage, the export chain, imports and wages)\n" + "\n".join(lines) + "\n\n")

    def strategist(self, turn, system, why):
        # the strategist only plans and tidies notes: no controls sheet in its prompt (it never gives orders)
        short = open(os.path.join(HERE, "driver-system.md")).read() + "\n" + self.rules_text(core_only=True)
        short += self.manual_block("strategist", 10000)[0]
        if self.a.dump_briefs:
            print("BRIEF-BEGIN turn %d\n%s\n== BRIEF-SYSTEM-CHARS %d\nBRIEF-END" % (turn, self.strategist_message(turn, why), len(short)))
        self.conversation(self.a.review_model, short, self.strategist_message(turn, why), STRATEGIST_TOOLS, turn, "plan")
        self.save_state()

    def quarter_end(self, turn, system):
        year = (turn - 1) // QUARTERS + 1
        yearend = turn % QUARTERS == 0
        # the year-end review is part of the year's last play turn (fewer calls)
        why = []
        if yearend and self.a.strategist_every > 0 and year % self.a.strategist_every == 0:
            why.append("scheduled, every %d years" % self.a.strategist_every)
        # an alert that has lasted two quarters (the governor acted and it did not clear) goes to the strategist
        now = self.alerts_now()
        self.streak = {k: self.streak.get(k, 0) + 1 for k in now}
        stuck = [k for k, n in self.streak.items() if n >= 2]
        if stuck and self.a.strategist_every > 0 and turn - self.last_escalate >= 4:
            self.last_escalate = turn
            why.append("alert lasted %d quarters, the governor's orders did not clear it: %s" % (
                max(self.streak[k] for k in stuck), "; ".join(now[k] for k in stuck)))
        if not why:
            return
        why = "; ".join(why)
        print("[m%02d] strategist called: %s" % (turn * MONTHS, why[:200]))
        self.strategist(turn, system, why)

    # ---- the loop
    def main(self):
        self.start_game()
        stopped = ""
        try:
            mtext, nman = self.manual_block("turn", 4000, 5)
            system = (open(os.path.join(HERE, "driver-system.md")).read() + "\n# Controls (from the game)\n" + self.c3("menu") +
                      "\n" + self.rules_text() + mtext)
            print("system prompt: %d characters, %d game rules, %d manual notes (cached)" % (len(system), system.count("\n- rule-"), nman))
            total = self.a.years * QUARTERS
            try:
                while self.turns_done < total:
                    turn = self.turns_done + 1
                    self.turn_now = turn
                    tools = PLAY_TOOLS if turn % QUARTERS else PLAY_TOOLS[:-1] + [t for t in REVIEW_TOOLS if t["function"]["name"] in ("memory_add_note", "memory_confidence")] + PLAY_TOOLS[-1:]
                    self.conversation(self.a.model, system, self.play_message(turn), tools, turn, "play")
                    rep = self.c3("advance", str(MONTHS))
                    open(os.path.join(self.dir, "reports.jsonl"), "a").write(json.dumps({"turn": turn, "text": rep}) + "\n")
                    if "ALARM:" in rep:
                        # people are leaving fast: strategist at once, an extra play reply, then the rest of the quarter
                        alarm = [l for l in rep.splitlines() if l.startswith("ALARM:")][0]
                        left = int(alarm.split("; ")[-1].split()[0]) if "months are still" in alarm else 0
                        if turn - self.last_alarm >= 4:
                            self.last_alarm = turn
                            print("[m%02d] %s" % (turn * MONTHS, alarm[:200]))
                            if self.a.strategist_every > 0:
                                self.strategist(turn, system, alarm)
                            self.conversation(self.a.model, system, alarm + "\n\n" + self.play_message(turn), PLAY_TOOLS, turn, "play")
                        if left > 0:
                            rep2 = self.c3("advance", "%d quiet" % left)
                            open(os.path.join(self.dir, "reports.jsonl"), "a").write(json.dumps({"turn": turn, "text": rep2}) + "\n")
                    if rep.startswith("ERROR"):
                        stopped = "advance failed: " + rep[:100]
                        break
                    self.turns_done = turn
                    self.turn_now = turn + 1
                    self.save_state()
                    if turn % 20 == 0:  # every 5 years: a copy of the city, for pictures after the run
                        self.c3("snapshot", "year%02d" % (turn // 4))
                    status = [l for l in self.c3("look", "status").splitlines() if l.strip() and not l.startswith("==")]
                    print("turn %d done: %s" % (turn, " / ".join(status[:2])[:220] if status else rep.splitlines()[0][:160]))
                    self.quarter_end(turn, system)
            except Spent as e:
                stopped = "stopped before the limit of $%.4f (spent $%.4f; %s)" % (self.a.max_dollars, self.dollars, e)
            self.save_state()
            self.finish(stopped)
        finally:
            self.c3("quit")
            self.log.close()

    def finish(self, stopped):
        rs = subprocess.run([sys.executable, os.path.join(HERE, "runsum.py"), self.dir], capture_output=True, text=True)
        mins = (time.time() - self.t0) / 60
        tot = {k: sum(v[k] for v in self.stats.values()) for k in ("calls", "in", "cached", "cw", "out")}
        by = ", ".join("%s %d calls $%.4f" % (m.split("/")[-1], v["calls"], v["dollars"]) for m, v in self.stats.items())
        totals = ("TOTALS: %d model calls (%s), input %d (cached %d, cache write %d), output %d tokens, $%.4f, "
                  "%.1f minutes this session (%.1f in model calls)%s") % (
            tot["calls"], by, tot["in"], tot["cached"], tot["cw"], tot["out"], self.dollars, mins, self.secs / 60,
            "; " + stopped if stopped else "")
        last = self.journal_tail(1)
        text = (rs.stdout or rs.stderr).rstrip() + "\n" + totals + "\nLast journal entry: " + (last[0] if last else "(none)") + "\n"
        open(os.path.join(self.dir, "summary.txt"), "w").write(text)
        print(text, end="")

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--save", required=True)
    p.add_argument("--dir", required=True)
    p.add_argument("--years", type=int, default=5)
    p.add_argument("--model", default="anthropic/claude-haiku-5.5", help="plays every quarter and writes the yearly review")
    p.add_argument("--review-model", default="anthropic/claude-sonnet-5.5", help="strategist: review-and-plan every --strategist-every years")
    p.add_argument("--strategist-every", type=int, default=3, help="years between scheduled strategist calls (0 = never: the turn model plays alone)")
    p.add_argument("--playbook", required=True)
    p.add_argument("--max-dollars", type=float, default=0.10, help="for the whole run")
    p.add_argument("--reasoning", default="", help="turn model: low|medium|high|minimal|none; default: not sent")
    p.add_argument("--review-reasoning", default="", help="strategist: reasoning effort; default: not sent")
    p.add_argument("--review-max-tokens", type=int, default=900, help="strategist output limit (raise it for a model that must reason)")
    p.add_argument("--dump-briefs", action="store_true", help="print each strategist brief to the log (to replay it through other models)")
    p.add_argument("--manual", choices=("off", "on"), default="off", help="add the notes from tools/plays/manual.json by tier")
    a = p.parse_args()
    a.review_model = a.review_model or a.model
    Run(a).main()

main()
