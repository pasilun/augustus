"""standin_game.py FOLDER MONTHS SECONDS [FIRST_MONTH] [START_DATE_MONTH]: plays the game's part for opponent.py follow --mind: writes view and
clock every SECONDS, reads orders and answers them in the next view. Counts what it saw and prints one JSON line."""
import json, os, sys, time
MONTHS = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"]


def moves(m):
    out = [{"n": 1, "kind": "attack", "months": 3, "legions": [{"id": 1, "kind": "legionaries", "men": 16}, {"id": 2, "kind": "archers", "men": 9}]},
           {"n": 2, "kind": "squeeze", "city": "Capua", "good": "weapons", "route": 3, "resource": 13, "price": 700},
           {"n": 3, "kind": "blockade", "city": "Capua", "route": 3, "price": 1000}, {"n": 4, "kind": "spy", "price": 300}]
    return [x for x in out if (m // 6) % 2 or x["kind"] != "blockade"]      # the blockade comes and goes


def write(folder, name, data):
    with open(os.path.join(folder, name + ".new"), "w") as f:
        json.dump(data, f)
    os.rename(os.path.join(folder, name + ".new"), os.path.join(folder, name))


def main(folder, count, seconds, first=0, at=11):
    """Month m is month (at + m) after January 53 BC."""
    events, answer, seen, bad = [], None, 0, []
    for m in range(first, first + count):
        try:
            with open(os.path.join(folder, "orders")) as f:
                o = json.load(f)
        except FileNotFoundError:
            o = None
        if o and o["order"] != (answer or {}).get("order"):
            legal = next((x for x in moves(o["month"]) if x["n"] == o["move"] and x["kind"] == o["kind"]), None)
            if not legal or first == 0 and o["order"] != seen + 1:
                bad.append(o)
            seen += 1
            answer = {"order": o["order"], "ok": bool(legal), "text": "Paid." if legal else "Not possible."}
        if m % 12 == 5:
            events.append({"n": m + 1, "kind": "army_seen", "men": 60})
        if m % 12 == 7:
            events.append({"n": m + 1, "kind": "trade_begun", "what": "blockade", "city": "Capua"})     # asks nothing
        write(folder, "view", {"month": m, "date": "%s %d BC" % (MONTHS[(at + m) % 12], 53 - (at + m) // 12), "neighbour": "It has forts.",
                               "events": events[-20:], "moves": moves(m), "answer": answer, "secret": "HIDDEN"})
        write(folder, "clock", {"month": m, "save": "his-city.svx", "pid": os.getpid()})
        time.sleep(seconds)
    print(json.dumps({"months": count, "orders": seen, "bad": bad}))


if __name__ == "__main__":
    main(sys.argv[1], int(sys.argv[2]), float(sys.argv[3]), *map(int, sys.argv[4:]))
