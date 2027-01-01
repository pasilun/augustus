#!/usr/bin/env python3
"""drill.py OUT [--drills 12345] [--ends 01] [--sides 01] [--men 16] [--game FILE]   five fixed attacks on a camp, hidden and free: how does red answer?
Red is led by the captain of the opponent's city (defence.c). Every attack is played from both ends of the field and mirrored: 20 battles, one at a time.
drill.py --score OUT   judges the logs again. Each battle leaves OUT/<attack>-<end><side>.jsonl.
The attack starts on day 6 and everybody goes for the camp on day 20; on day 60 it ends. The camp is lost when blue holds it for five days."""
import argparse, glob, json, os, subprocess, sys, tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from field_duel import GAME, prepare, watch

NAMES = {1: "horsemen at the archers", 2: "round one side", 3: "split army", 4: "shooting from afar", 5: "pulling back"}
DAY, BEGINS, ASSAULT, CAMP = 50, 300, 1000, (-6, 0)
L, A, I, J, H = range(5)  # blue's groups, and red's
KIND, MEN, FIGHTING, BROKEN, U, V, TO_U, TO_V, LAYOUT = range(9)
THROWERS = ("archers", "javelins")


def far(a, b):
    return max(abs(a[0] - b[0]), abs(a[1] - b[1]))


def at(g):
    return g[U], g[V]


def stands(g):
    return g[MEN] and not g[BROKEN]


def foot(groups):
    """Groups that fight hand to hand."""
    return [g for g in groups if stands(g) and g[KIND] not in THROWERS]


def begins(drill, steps):
    """The step in which a player could see what blue is up to."""
    first = next(s for s in steps if s["tick"] >= BEGINS)
    low = 99
    for s in steps:
        if s["tick"] < BEGINS:
            continue
        b = s["blue"]
        low = min(low, b[L][U])
        if (drill == 1 and far(at(b[H]), at(first["blue"][H])) >= 4 or drill in (2, 3) and far(at(b[I]), at(first["blue"][I])) >= 4
                or drill == 4 and any(stands(r) and far(at(b[t]), at(r)) <= 12 for t in (A, J) for r in s["red"]) or drill == 5 and b[L][U] >= low + 3):
            return s
    return None


def reaction(seen, steps):
    """Days until a group gets another place or formation."""
    for s in steps:
        if s["tick"] > seen["tick"] and any(stands(r) and (far(r[TO_U:TO_V + 1], o[TO_U:TO_V + 1]) > 2 or r[LAYOUT] != o[LAYOUT]) for r, o in zip(s["red"], seen["red"])):
            return round((s["tick"] - seen["tick"]) / DAY, 1)
    return None


def answer(drill, seen, steps):
    """Was it the right one? And the figure behind the verdict."""
    later = [s for s in steps if s["tick"] >= seen["tick"]]
    before = [s for s in later if s["tick"] < ASSAULT]
    if drill == 1:  # somebody is there to meet them, and the archers live
        came = next((s for s in later if any(far(at(s["blue"][H]), at(s["red"][t])) <= 2 for t in (A, J) if s["red"][t][MEN])), None)
        if not came:
            killed = not stands(later[-1]["blue"][H]) or not stands(before[-1]["blue"][H])
            return killed, "stopped before the archers" if killed else "they never got there"
        until = [s for s in later if s["tick"] <= came["tick"] + DAY]
        met = any(far(at(r), at(s["blue"][H])) <= 3 for s in until for r in foot(s["red"]))
        end = [s for s in later if s["tick"] <= came["tick"] + 4 * DAY][-1]
        lost = sum(seen["red"][t][MEN] - end["red"][t][MEN] for t in (A, J))
        return met and lost <= 8, f"{'met' if met else 'not met'}, {lost} throwers lost in four days"
    if drill == 2:  # somebody stops them before the camp, and not everybody runs there
        for s in later:
            b = s["blue"][I]
            if not stands(b):
                return True, "beaten on the way"
            near = [r for r in foot(s["red"]) if far(at(r), at(b)) <= 4]
            if far(at(b), CAMP) <= 6:
                return False, "reached the camp unhindered"
            if near and abs(b[V]) >= 12:
                return len(near) < len(foot(s["red"])), f"stopped {far(at(b), CAMP)} tiles from the camp by {len(near)} of {len(foot(s['red']))} groups"
            if near:
                return len(near) < len(foot(s["red"])), f"met {far(at(b), CAMP)} tiles from the camp by {len(near)} of {len(foot(s['red']))} groups"
        return False, "never met"
    if drill == 3:  # with much more than the small part has
        most = 0
        for s in before:
            b = s["blue"][I]
            if not stands(b):
                return True, "small part beaten before the rest came"
            most = max(most, sum(r[MEN] for r in foot(s["red"]) if far(at(r), at(b)) <= 6) / b[MEN])
        return most >= 1.5, f"at most {most:.1f} times its men"
    if drill == 4:
        soon = [s for s in later if s["tick"] <= seen["tick"] + 2 * DAY]
        closed = any(all(r[LAYOUT] == 0 for r in foot(s["red"]) if r[KIND] != "horsemen") for s in soon)
        days = next(((s["tick"] - seen["tick"]) / DAY for s in later if any(far(at(r), at(s["blue"][t])) <= 3 for r in foot(s["red"]) for t in (A, J) if s["blue"][t][MEN])), None)
        ok = closed and days is not None and days <= 5
        return ok, f"{'closed up' if closed else 'not closed up'}, archers attacked {'never' if days is None else f'after {days:.0f} days'}"
    far_out = max((r[U] - o[U] for s in before for r, o in zip(s["red"], seen["red"]) if stands(r) and r[KIND] not in THROWERS), default=0)
    last = before[-1]
    back = all(far(at(r), at(o)) <= 4 for r, o in zip(last["red"], seen["red"]) if stands(r))
    return far_out <= 8 and back, f"{far_out} tiles after them, {'back' if back else 'not back'} in place by day 20"


def score(path):
    lines = [json.loads(line) for line in open(path)]
    steps = [x for x in lines if x.get("what") == "step"]
    end = next((x for x in lines if x.get("what") == "result"), None)
    drill = int(os.path.basename(path)[0])
    if not end or not steps:
        return None
    seen = begins(drill, steps)
    ok, why = answer(drill, seen, steps) if seen else (False, "the attack never showed")
    lost = any(x.get("what") == "camp lost" for x in lines) or not end["standing"][1]
    return {"battle": os.path.basename(path)[:-6], "drill": drill, "ok": bool(ok), "why": why, "moves": reaction(seen, steps) if seen else None,
            "seen": round(seen["tick"] / DAY, 1) if seen else None, "held": not lost, "day": end["day"], "red": end["standing"][1], "blue": end["standing"][0]}


def quick(r):
    return r["moves"] is not None and r["moves"] <= 1


def report(out):
    every = [r for r in map(score, sorted(glob.glob(os.path.join(out, "[1-5]-*.jsonl")))) if r]
    missing = len(glob.glob(os.path.join(out, "[1-5]-*.jsonl"))) - len(every)
    for r in every:
        print(f"{r['battle']:5} {'right' if r['ok'] else 'WRONG'}  {r['why']}; seen day {r['seen']}, moved after {r['moves']} days; "
              f"camp {'held' if r['held'] else 'LOST'}, day {r['day']:.0f}, red {r['red']} blue {r['blue']}")
    for name, these in [(NAMES[d], [r for r in every if r["drill"] == d]) for d in sorted({r["drill"] for r in every})] + [("all", every)]:
        print(f"{name:24} right answer {sum(r['ok'] for r in these)}/{len(these)}   moved within a day {sum(map(quick, these))}/{len(these)}   "
              f"camp held {sum(r['held'] for r in these)}/{len(these)}")
    if missing:
        print(missing, "battles have no end")
    with open(os.path.join(out, "score.json"), "w") as f:
        json.dump(every, f, indent=1)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("out")
    p.add_argument("--score", action="store_true")
    p.add_argument("--drills", default="12345"); p.add_argument("--ends", default="01"); p.add_argument("--sides", default="01"); p.add_argument("--men", default="16")
    p.add_argument("--game", default=GAME)
    a = p.parse_args()
    out = os.path.abspath(a.out)
    if not a.score:
        os.makedirs(out)  # never over earlier ones
        with tempfile.TemporaryDirectory(prefix="c3-drill-") as folder:
            env = prepare(folder)
            for name in (f"{d}-{end}{side}" for d in a.drills for end in a.ends for side in a.sides):
                env.update(FORK_DRILL=name[0], FORK_PLAYBATTLE_NUMBER=name[2], FORK_DRILL_MIRROR=name[3], FORK_DRILL_MEN=a.men,
                           FORK_PLAYBATTLE_LOG=os.path.join(out, name + ".jsonl"))
                with open(os.path.join(out, name + ".log"), "w") as log:
                    game = subprocess.Popen([a.game, folder], cwd=folder, env=env, stdout=log, stderr=subprocess.STDOUT)
                    try:
                        watch(game, 180)
                    finally:
                        if game.poll() is None:
                            game.kill()
                            game.wait()
    report(out)


if __name__ == "__main__":
    main()
