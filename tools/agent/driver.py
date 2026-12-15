#!/usr/bin/env python3
"""driver.py: a lean governor loop for the c3 tool server (no Claude Code helper, no growing transcript).

  driver.py --save "Syracusae 03-12-26 21-40.svx" --dir RUNDIR --years 5 --model anthropic/claude-sonnet-5.5 \
            --review-model anthropic/claude-sonnet-5.5 --playbook DIR [--max-dollars 3] [--reasoning low]

Half-year turns, each a fresh conversation: cached system prompt (driver-system.md + the game's controls sheet), then one
user message the driver builds. Every second turn a review turn follows. --model scripted:FILE replays canned replies.
The API key is read from OPENROUTER_API_KEY only and is never printed or written."""
import argparse, json, os, re, shutil, subprocess, sys, time, urllib.error, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
C3 = os.path.join(HERE, "c3")
URL = "https://openrouter.ai/api/v1/chat/completions"
MAX_REPLIES = 6
MONTHS = 6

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
REVIEW_TOOLS = [
    fn("memory_add_note", "Add a general playbook note (no coordinates; numbers as evidence).",
       {"id": S("short-id"), "topic": {"type": "array", "items": {"type": "string"}}, "note": S("the lesson"),
        "evidence": S("numbers"), "confidence": {"type": "string", "enum": ["low", "medium", "high"]}}, ["id", "topic", "note"]),
    fn("memory_edit_note", "Revise a note (note and confidence replace; evidence is appended).",
       {"id": S("note id"), "note": S("new text"), "evidence": S("more evidence"),
        "confidence": {"type": "string", "enum": ["low", "medium", "high"]}}, ["id"]),
    fn("memory_confidence", "Raise or lower a note's confidence.",
       {"id": S("note id"), "direction": {"type": "string", "enum": ["up", "down"]}}, ["id", "direction"]),
    fn("memory_merge", "Merge a duplicate note into another.", {"keep": S("id"), "drop": S("id")}, ["keep", "drop"]),
    JOURNAL, END]

class Spent(Exception):
    pass

class Run:
    def __init__(self, a):
        self.a = a
        self.dir = os.path.abspath(a.dir)
        os.makedirs(self.dir, exist_ok=True)
        self.env = dict(os.environ, FORK_AGENT_DIR=self.dir)
        self.dollars = self.calls = self.tin = self.tout = 0
        self.secs = 0.0
        self.t0 = time.time()
        self.script = None
        if a.model.startswith("scripted:"):
            self.script = json.load(open(a.model[9:]))
        self.key = os.environ.get("OPENROUTER_API_KEY", "")
        self.log = open(os.path.join(self.dir, "driver.jsonl"), "a")
        self.sp = os.path.join(self.dir, "driver_state.json")
        st = json.load(open(self.sp)) if os.path.exists(self.sp) else {}
        self.turns_done = st.get("turns", 0)
        self.dollars = st.get("dollars", 0)
        self.calls = st.get("calls", 0)
        self.tin, self.tout = st.get("tin", 0), st.get("tout", 0)
        self.secs = st.get("secs", 0.0)
        self.script_pos = st.get("script_pos", 0)

    def save_state(self):
        json.dump({"turns": self.turns_done, "dollars": self.dollars, "calls": self.calls, "tin": self.tin,
                   "tout": self.tout, "secs": self.secs, "script_pos": self.script_pos}, open(self.sp, "w"))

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
        if self.dollars >= self.a.max_dollars:
            raise Spent()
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
            body = {"model": model, "messages": [{"role": "system", "content": [
                        {"type": "text", "text": system, "cache_control": {"type": "ephemeral"}}]}] + messages,
                    "tools": tools, "tool_choice": "auto", "usage": {"include": True}, "max_tokens": 6000}
            if self.a.reasoning:
                body["reasoning"] = {"effort": self.a.reasoning}
            j = self.post(body)
            msg = j["choices"][0]["message"]
            usage = j.get("usage") or {}
        secs = time.time() - t
        cached = (usage.get("prompt_tokens_details") or {}).get("cached_tokens", 0)
        cost = usage.get("cost") or 0
        self.calls += 1
        self.tin += usage.get("prompt_tokens", 0)
        self.tout += usage.get("completion_tokens", 0)
        self.dollars += cost
        self.secs += secs
        names = [c["function"]["name"] for c in msg.get("tool_calls") or []]
        self.log.write(json.dumps({"turn": turn, "kind": kind, "model": model, "input": usage.get("prompt_tokens", 0),
                                   "output": usage.get("completion_tokens", 0), "cached": cached, "cost": round(cost, 5),
                                   "seconds": round(secs, 1), "tools": names}) + "\n")
        self.log.flush()
        keep = {k: msg[k] for k in ("role", "content", "tool_calls", "reasoning_details") if msg.get(k) is not None}
        keep.setdefault("role", "assistant")
        keep.setdefault("content", "")
        return keep

    # ---- tools
    def run_tool(self, name, a, review):
        g = lambda k, d="": a.get(k, d) if isinstance(a, dict) else d
        js = lambda v: v if isinstance(v, str) else json.dumps(v)
        if name == "look":
            return self.c3("look", str(g("text", "status")))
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
                return self.c3("act", json.dumps({"orders": o} if isinstance(o, list) else o))
            if r:
                return self.c3("act", "recipe " + str(r))
            return "ERROR: give orders or recipe"
        if name == "memory_search":
            return self.c3("memory", "search", str(g("words")))
        if name == "predict":
            return self.c3("predict", str(g("text")))
        if name == "journal_add":
            return self.c3("journal", "add", str(g("text")))
        if name == "memory_add_note":
            note = {k: g(k) for k in ("id", "topic", "note", "evidence", "confidence") if g(k) != ""}
            return self.c3("memory", "add-note", json.dumps(note))
        if name == "memory_edit_note":
            f = {k: g(k) for k in ("note", "evidence", "confidence") if g(k) != ""}
            return self.c3("memory", "edit-note", str(g("id")), json.dumps(f))
        if name == "memory_confidence":
            return self.c3("memory", "confidence", str(g("id")), str(g("direction")))
        if name == "memory_merge":
            return self.c3("memory", "merge", str(g("keep")), str(g("drop")))
        return "ERROR: unknown tool " + name

    def conversation(self, model, system, user, tools, turn, kind):
        """Several replies; tool calls run in order; ends on end_turn or after MAX_REPLIES."""
        messages = [{"role": "user", "content": user}]
        review = kind == "review"
        for n in range(MAX_REPLIES):
            msg = self.model_call(model, system, messages, tools, turn, kind)
            messages.append(msg)
            calls = msg.get("tool_calls") or []
            if not calls:
                break
            done = False
            for c in calls:
                name = c["function"]["name"]
                if name == "end_turn":
                    done = True
                    messages.append({"role": "tool", "tool_call_id": c["id"], "content": "Turn ends."})
                    continue
                if done:
                    messages.append({"role": "tool", "tool_call_id": c["id"], "content": "Not run: the turn had ended."})
                    continue
                try:
                    args = json.loads(c["function"].get("arguments") or "{}")
                    out = self.run_tool(name, args, review)
                except (ValueError, TypeError) as e:
                    out = "ERROR: bad arguments (%s)" % type(e).__name__
                messages.append({"role": "tool", "tool_call_id": c["id"], "content": out or "(no output)"})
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

    def notes_for(self, housing):
        seen, out = set(), []
        for w in self.keywords(housing):
            for line in self.c3("memory", "search", w).splitlines():
                if line.startswith("{") and line not in seen:
                    seen.add(line)
                    out.append(line[:400])
        return out[:10]

    def journal_tail(self, n=3):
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
        r = self.reports(1)
        j = self.journal_tail()
        notes = self.notes_for(housing)
        return ("Turn %d (half year %d of %d).\n\n%s\n\n== Last advance report\n%s\n\n== Your last journal entries\n%s\n\n"
                "== Playbook notes that match the housing problems\n%s\n") % (
            turn, turn, self.a.years * 2, look, r[0]["text"] if r else "(none yet)",
            "\n".join(j) if j else "(none yet)", "\n".join(notes) if notes else "(no match)")

    def review_message(self, turn):
        reps = "\n\n".join(r["text"] for r in self.reports(2)) or "(none)"
        return ("Year-end review (turn %d). Update the playbook: raise or lower the confidence of notes this year confirmed or "
                "contradicted, add a short general note for anything that surprised you (no coordinates; numbers as "
                "evidence), merge true duplicates, and journal_add a summary and two or three lessons for next year.\n\n"
                "== review (predictions)\n%s\n\n== memory list\n%s\n\n== memory tidy\n%s\n\n== The year's advance reports\n%s\n") % (
            turn, self.c3("review"), self.c3("memory", "list"), self.c3("memory", "tidy"), reps)

    # ---- the loop
    def main(self):
        resumed = self.start_game()
        try:
            system = open(os.path.join(HERE, "driver-system.md")).read() + "\n# Controls (from the game)\n" + self.c3("menu") + "\n"
            total = self.a.years * 2
            stopped = ""
            try:
                while self.turns_done < total:
                    turn = self.turns_done + 1
                    self.conversation(self.a.model, system, self.play_message(turn), PLAY_TOOLS, turn, "play")
                    rep = self.c3("advance", str(MONTHS))
                    open(os.path.join(self.dir, "reports.jsonl"), "a").write(json.dumps({"turn": turn, "text": rep}) + "\n")
                    print("turn %d: %s" % (turn, rep.splitlines()[0][:160] if rep else ""))
                    if rep.startswith("ERROR"):
                        stopped = "advance failed: " + rep[:100]
                        break
                    self.turns_done = turn
                    self.save_state()
                    if turn % 2 == 0:
                        self.conversation(self.a.review_model, system, self.review_message(turn), REVIEW_TOOLS, turn, "review")
                        self.save_state()
            except Spent:
                stopped = "stopped: spent $%.2f of the $%.2f allowed" % (self.dollars, self.a.max_dollars)
            self.save_state()
            self.finish(stopped)
        finally:
            self.c3("quit")
            self.log.close()

    def finish(self, stopped):
        rs = subprocess.run([sys.executable, os.path.join(HERE, "runsum.py"), self.dir], capture_output=True, text=True)
        mins = (time.time() - self.t0) / 60
        totals = "TOTALS: %d model calls, %d input + %d output tokens, $%.4f, %.1f minutes this session (%.1f in model calls)%s" % (
            self.calls, self.tin, self.tout, self.dollars, mins, self.secs / 60, "; " + stopped if stopped else "")
        text = (rs.stdout or rs.stderr).rstrip() + "\n" + totals + "\n"
        open(os.path.join(self.dir, "summary.txt"), "w").write(text)
        print(text, end="")

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--save", required=True)
    p.add_argument("--dir", required=True)
    p.add_argument("--years", type=int, default=5)
    p.add_argument("--model", default="anthropic/claude-sonnet-5.5")
    p.add_argument("--review-model", default=None)
    p.add_argument("--playbook", required=True)
    p.add_argument("--max-dollars", type=float, default=3.0)
    p.add_argument("--reasoning", default="")
    a = p.parse_args()
    a.review_model = a.review_model or a.model
    Run(a).main()

main()
