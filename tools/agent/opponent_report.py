#!/usr/bin/env python3
"""opponent_report.py PROGRAM_FOLDER: what the opponent wanted and did, for after the game (FORK.md "11.6z q1"). Reads what
opponent.py follow --mind left there: mind.json (its book), mind.jsonl, mind.log and costs.jsonl. Never called while a game runs."""
import collections, glob, json, os, re, sys

STEP = re.compile(r"- (built |no plot |road from )")      # on the way to an order's own line
FAILED = re.compile(r"\b0 of \d+ placed|nothing was placed|refused|not built|skipped|did not|\bno\b|can't|cannot|\bnot\b|unknown", re.I)


def carried_out(orders, reply):
    """How many of the orders the game carried out, by its own lines, one for each order."""
    own = [x for x in reply.split("\n") if x.startswith("- ") and not STEP.match(x)]
    return min(orders, sum(not FAILED.search(x) for x in own))


def rows(path):
    if not os.path.exists(path):
        return []
    with open(path) as f:
        return [json.loads(x) for x in f if x.endswith("\n")]


def report(folder):
    out = []
    paths = sorted(glob.glob(os.path.join(folder, "*", "mind.json")), key=os.path.getmtime)
    for i, path in enumerate(paths):
        if len(paths) > 1:              # "start" loaded once more is another game
            out.append("--- Game %d of %d in this folder%s" % (i + 1, len(paths), ", the last one played" if i == len(paths) - 1 else ""))
        own = os.path.dirname(path)
        with open(path) as f:
            book = json.load(f).get("book", [])
        out.append("What the other governor wanted and did:" if book else "The other governor decided nothing himself.")
        for b in book:
            if b["kind"] == "plan":
                out.append("%s, his plan: %s\n    Why: %s\n    %s" % (b["date"], b["aim"], b["reason"], "%d of %d orders carried out in his city." % (
                    carried_out(b["orders"], b["result"]), b["orders"]) if b["orders"] else "No orders."))
            elif b["kind"] == "year":       # the new governor, opponent_governor.py
                if b["came"]:
                    out.append("%s, what came of the asks he had:\n    %s" % (b["date"], "\n    ".join(b["came"])))
                out.append("%s, he asks his steward for the year: %s\n    Why: %s" % (b["date"], "; ".join(b["asks"]) or "nothing", b["reason"]))
            elif b["kind"] == "quarter":
                out.append("%s, %s\n    Why: %s" % (b["date"], b["what"], b["reason"]))
            else:
                out.append("%s, against you: %s. %s\n    Why: %s" % (b["date"], b["what"], b["result"], b["reason"]))
            if b.get("notes"):
                out.append("    His notebook now: " + b["notes"])
        asked = rows(os.path.join(own, "mind.jsonl"))
        models = collections.Counter(x["model"] for x in asked)
        wrong = collections.Counter(x["wrong"] for x in asked if x["wrong"])
        out.append("%d questions (%s), %.0f seconds of thought." % (len(asked), ", ".join("%s: %d" % x for x in models.items()), sum(x["seconds"] for x in asked)))
        if wrong:
            out.append("Without a usable answer: " + "; ".join("%d x %s" % (n, w) for w, n in wrong.items()))
        if os.path.exists(os.path.join(own, "mind.log")):
            with open(os.path.join(own, "mind.log")) as f:
                out += ["Note, " + x.strip() for x in f.readlines()[-5:]]
    costs = rows(os.path.join(folder, "costs.jsonl"))
    out.append("At list price all of it would have cost $%.3f%s; it goes on the account's usage." % (
        sum(x["cost"] for x in costs), " (with a guess for calls that broke off)" if any(x["kind"] and x["cost"] in (0.25, 0.5) for x in costs) else ""))
    return "\n".join(out)


if __name__ == "__main__":
    print(report(sys.argv[1]) if len(sys.argv) == 2 else __doc__)
