#!/usr/bin/env python3
"""A table of battles in the real game, headless (FORK.md "11.6z p1").

  battles.py                      the whole table, 8 starts each (about 4 minutes; one line of moves 20 to 40 s)
  battles.py --starts 4 baseline line
  battles.py --case SB/B,B/B       cases: script of the legions / script of the attackers ('-' for none)
  battles.py --case B/B:8,SB/B:4  the number of starts for each case
  battles.py --trace 0 --case ..  start number 0, a line for every day
  battles.py formation kinds      the flat field tests F1 and F2: 16 against 16, 16 starts, a few seconds each
  battles.py break                F3: two groups of 16 against a standing line of two, about 200 battles
  battles.py react                the same, defenders who react (11.6z p9) against those who only stand, both cities, 8 starts
  battles.py tricks               can the captain be fooled (LAYERS-PLAN.md 3.2)? He stands, the attackers play a trick; both cities, 8 starts;
                                  tricks SWBHs SWBHsg: only these captains
  battles.py --twice              the same start twice must give the same result

A case is played on open ground in his city (Valentia, infantry) and in the player's (Mediolanum, legionaries), both armies
six full groups of the same kinds. The letters are explained in src/fork/battlebench.c.
"""
import argparse, collections, json, os, shutil, statistics as st, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DATA = os.environ.get("C3_DATA") or ("/home/claude/c3game" if os.path.isdir("/home/claude/c3game") else os.path.expanduser("~/c3game"))
SAVES = {"his": "Valentia 20-12-26 13-34.svx", "own": "Mediolanum 09-12-26 18-22.svx"}
HEAVY = {"his": 2, "own": 1}  # the attackers' heavy kind: the same as the legions there

# name: (what is compared, [(with the move, without it, whose move)]); legions first, then attackers
CASES = collections.OrderedDict([
    ("baseline", ("equal armies, no move compared", [("-", "-", 0), ("B", "B", 0), ("SB", "B", 0), ("B", "SB", 0), ("N", "N", 0), ("NL", "NL", 0),
                                                        ("SNL", "NL", 0), ("NL", "SNL", 0)])),
    ("line", ("1 standing line against walking in", [("SB/B", "B/B", 0), ("B/SB", "B/B", 1)])),
    ("behind", ("2 throwers behind the line against in it", [("SB/B", "S/B", 0), ("B/SB", "B/S", 1), ("SB/B", "SB/-", 1), ("B/SB", "-/SB", 0)])),
    ("front", ("2 throwers in front against behind", [("SF/B", "SB/B", 0), ("B/SF", "B/SB", 1)])),
    ("back", ("3 throwers step back", [("SBK/B", "SB/B", 0), ("B/SBK", "B/SB", 1), ("SB/BK", "SB/B", 1)])),
    ("round", ("4 and 10 horsemen round the back", [("SBH/B", "SB/B", 0), ("BH/SB", "B/SB", 0), ("B/SBH", "B/SB", 1), ("SB/BH", "SB/B", 1)])),
    ("oneend", ("5 one end first", [("BE/SB", "B/SB", 0), ("BE/B", "B/B", 0), ("SB/BE", "SB/B", 1), ("B/BE", "B/B", 1)])),
    ("home", ("6 home before it breaks", [("SBR/B", "SB/B", 0), ("BR/B", "B/B", 0), ("B/BR", "B/B", 1), ("B/SBR", "B/SB", 1), ("SB/BR", "SB/B", 1)])),
    ("bait", ("7 bait", [("SBT/B", "SB/B", 0), ("B/SBT", "B/SB", 1), ("SB/BT", "SB/B", 1)])),
    ("together", ("8 together against one at a time", [("B/SB", "BP/SB", 0), ("SB/B", "SB/BP", 1), ("B/SB", "BA/SB", 0), ("SB/B", "SB/BA", 1)])),
    ("charge", ("9 stand, then charge from 13 tiles", [("BC/B", "SB/B", 0), ("BC/B", "B/B", 0), ("B/BC", "B/SB", 1), ("B/BC", "B/B", 1)])),
])


def folder(base, ground):
    d = os.path.join(base, ground)
    if not os.path.isdir(d):
        os.makedirs(os.path.join(d, "home"))
        for name in os.listdir(DATA):
            if not name.endswith((".svx", ".sav", ".jsonl", ".ini", ".png", ".bmp")):
                os.symlink(os.path.join(DATA, name), os.path.join(d, name))
        shutil.copy(os.path.join(DATA, SAVES["own"]), os.path.join(d, "own.svx"))
        for g in SAVES:
            shutil.copy(os.path.join(DATA, SAVES[g]), os.path.join(d, f"{g}-ground.svx"))
        with open(os.path.join(d, "features.json"), "w") as f:
            json.dump({"opponent": True, "opponent_save": os.path.join(d, "his-ground.svx")}, f)
    return d


def play(ground, battles, base, at_once, trace=False, notes=None, again=True):
    """All battles on one ground: the game loads the city once and plays each battle in a process of its own."""
    d, results = folder(base, ground), {}
    env = dict(os.environ, HOME=d + "/home", XDG_CONFIG_HOME=d + "/home", XDG_DATA_HOME=d + "/home", SDL_VIDEODRIVER="dummy",
               SDL_RENDER_DRIVER="software", SDL_AUDIODRIVER="dummy", FORK_AI_PROVIDER="mock", FORK_PLAYLOG="0",
               FORK_ATTACKCHECK="own.svx", FORK_ATTACKCHECK_HIS=f"{ground}-ground.svx", FORK_ATTACKCHECK_SECONDS="600")
    env.pop("FORK_ATTACKCHECK_TRACE", None)
    if trace:
        env["FORK_ATTACKCHECK_TRACE"] = "1"
    for i in range(0, len(battles), 400):
        names = [f"{start} {legions} {attackers}" for legions, attackers, start in battles[i:i + 400]]
        env["FORK_ATTACKCHECK_FIELD"] = ";".join([f"{HEAVY[ground]} {at_once}"] + names)
        out = subprocess.run([os.path.join(ROOT, "build", "augustus"), d], env=env, cwd=d, capture_output=True, text=True, timeout=600).stdout
        for line in out.splitlines():
            if trace and line.startswith(('{"tick"', '{"places"')):
                print(line)
            if notes is not None and line.startswith('{"picture"'):
                notes.append(line)
            if line.startswith('{"field"'):
                try:
                    r = json.loads(line)
                except ValueError: # seldom two lines run into each other, cause not found: those battles are played again below
                    print(f"unreadable, played again: {line[:300]}", file=sys.stderr)
                    continue
                results.setdefault(r["field"], []).append(r)
        missing = [n for n in names if n not in results]
        if missing and again:
            for name, rs in play(ground, [b for b in battles if f"{b[2]} {b[0]} {b[1]}" in missing], base, at_once, trace, notes, False).items():
                results[name] = rs
        elif missing:
            raise RuntimeError(f"no result on {ground} for {missing[:5]}: {out[-600:]}")
    return results


def pictures(base, ground, legions, attackers, start, where):
    """The battle is played twice: once to learn its moments, then with a picture 40 ticks before contact, at contact, at the
    thickest of the fight and at the end."""
    battle = [(legions, attackers, start)]
    name = f"{start} {legions} {attackers}"
    r = play(ground, battle, base, 1)[name][0]
    moments = [("1-before", r["contact"] - 40), ("2-contact", r["contact"]), ("3-thickest", r["thickest"]), ("4-end", r["ticks"] - 1)]
    os.environ["FORK_ATTACKCHECK_PICTURES"] = ",".join(str(t) for _, t in moments)
    d, notes = folder(base, ground), []
    again = play(ground, battle, base, 1, notes=notes)[name][0]
    del os.environ["FORK_ATTACKCHECK_PICTURES"]
    print("the same battle with pictures:", again == r)
    files = sorted(os.path.join(at, f) for at, _, fs in os.walk(d) for f in fs if f.startswith("city 2") and f.endswith(".png"))
    if len(files) != 4 or len(notes) != 4:
        raise RuntimeError(f"{len(files)} pictures, {len(notes)} notes")
    os.makedirs(where, exist_ok=True)
    for (moment, _), file, note in zip(moments, files, notes):
        to = os.path.join(where, f"{legions}-{attackers}-{ground}-{start}-{moment}.png")
        shutil.move(file, to)
        print(to, note)


def side_of(r, side):  # men left of that side minus the other's: the measure that sees more than won or lost
    d = r["legions_left"] - r["attackers_left"]
    return -d if side else d


def happened(r, script, side):  # did the ordered move take place at all?
    marks = {"K": r["stepped_back"][side], "H": r["around"][side], "T": r["baited"][side],
             "R": sum(1 for u in r["attackers" if side else "legions"] if u["home"])}
    return all(marks[letter] for letter in script if letter in marks)


def spread(values):
    return f"{st.median(values):.0f} ({min(values)}-{max(values)})"


def line(name, rs):
    men = [sum(u["men"] for u in rs[0][k]) for k in ("legions", "attackers")]
    lost = [[men[i] - r[k] for r in rs] for i, k in enumerate(("legions_left", "attackers_left"))]
    broken = [sum(u["broken"] for r in rs for u in r[k]) / len(rs) for k in ("legions", "attackers")]
    wins = [sum(r["won"] == w for r in rs) for w in (1, -1, 0)]
    print(f"{name:16s} of {men[0]}:{men[1]}  won {wins[0]}/{wins[1]}/{wins[2]}  lost {spread(lost[0])} : {spread(lost[1])}  broken {broken[0]:.1f}:{broken[1]:.1f}"
          f"  in formation {st.mean(r['standing'][0] for r in rs):.0f}%:{st.mean(r['standing'][1] for r in rs):.0f}%"
          f"  against two {st.mean(r['doubled'][0] for r in rs):.0f}%:{st.mean(r['doubled'][1] for r in rs):.0f}%"
          + ("" if "duel" not in rs[0] else "  " + "  ".join(f"{k} {st.mean(r['duel'][k][0] for r in rs):.0f}:{st.mean(r['duel'][k][1] for r in rs):.0f}" for k in rs[0]["duel"]))
          + f"  days {spread([r['ticks'] // 50 for r in rs])}  buildings {sum(r['buildings_lost'] for r in rs)}")


KINDS = ["legionaries", "infantry", "javelins", "horsemen", "archers"]  # numbers 1 to 5 of fork_attack_kind
POSTURES = collections.OrderedDict([("column stands", "SD"), ("column walks", "D"), ("line stands", "SDW"), ("line walks", "DW")])


def wins(rs):  # home, abroad, undecided
    return [sum(r["won"] == w for r in rs) for w in (1, -1, 0)]


BREAK = collections.OrderedDict([("two legions in front", "Q"), ("legion in front, horsemen behind", "Qr"), ("archers first, then a legion", "Qb")])


def break_line(starts, jobs, out=None):
    """F3: two groups of 16 against two that only stand (FORK.md "11.6z p6")."""
    cases = [(p, how, abroad, *((d, a) if abroad else (a, d))) for p, d in (("column", "QS"), ("line", "QSW")) for how, a in BREAK.items() for abroad in (0, 1)]
    with tempfile.TemporaryDirectory(prefix="battles-") as base:
        got = play("own", [(H, A, n) for *_, H, A in cases for n in range(starts)], base, min(jobs, 6))
    print("attackers won/lost/undecided, middle men left attackers:defenders (range), days, defenders left when the horsemen strike or the legion walks in")
    for p, how, abroad, H, A in cases:
        rs = [got[f"{n} {H} {A}"][0] for n in range(starts)]
        if out:
            with open(out, "a") as f:
                f.writelines(json.dumps(r) + "\n" for r in rs)
        w, l, u = wins(rs) if not abroad else [wins(rs)[i] for i in (1, 0, 2)]
        mine, his = ("attackers_left", "legions_left") if abroad else ("legions_left", "attackers_left")
        struck = [r for r in rs if r["struck"]]
        extra = "" if A == "Q" or H == "Q" else (f"  took place {len(struck)}/{starts}, day {st.median(r['struck'] / 50 for r in struck):.0f}, defenders then {spread([r['met'] for r in struck])}"
            f", tiles behind {spread([r['behind'] for r in struck])}, days shooting {st.median(r['shooting'] / 50 for r in rs):.0f}") if struck else "  NEVER TOOK PLACE"
        print(f"| {p:6s} | {how:32s} | {'abroad' if abroad else 'home  '} | {w}/{l}/{u} | {spread([r[mine] for r in rs])} : {spread([r[his] for r in rs])}"
              f" | {st.median(r['ticks'] / 50 for r in rs):.0f} |{extra}")


REACT = collections.OrderedDict([("archers, then a legion", "Qb"), ("two heavies in front", "Q"), ("horsemen behind", "Qr"), ("archers alone", "Qbn"),
                                 ("as Patrik did", "QbpW"), ("bait: javelins", "Qy"), ("bait: horsemen", "Qz")])
REACT_COUNTS = ["shields", "charges", "reached", "returned", "rests", "away", "broke", "relieved", "helps"]


def react(starts, jobs, out=None):
    """Defenders at home in a line: passive, with reaction 1, with both, with 1 and help for a threatened group."""
    ways = [("passive", "QSW"), ("with 1", "QSWs"), ("with both", "QSWsx"), ("1 and help", "QSWsg")]
    battles = [(d, a, n) for a in REACT.values() for _, d in ways for n in range(starts)]
    print("defenders won/lost/undecided, middle men left defenders:attackers, day; reactions in all battles; tiles drawn out of the line")
    with tempfile.TemporaryDirectory(prefix="battles-") as base, ThreadPoolExecutor(2) as pool:
        played = dict(zip(SAVES, pool.map(lambda g: play(g, battles, base, max(1, min(jobs, 6) // 2)), SAVES)))
    for g, ground in (("own", "legionaries"), ("his", "infantry")):
        for how, a in REACT.items():
            for way, d in ways:
                rs = [played[g][f"{n} {d} {a}"][0] for n in range(starts)]
                if out:
                    with open(out, "a") as f:
                        f.writelines(json.dumps(dict(r, city=g)) + "\n" for r in rs)
                counts = " ".join(f"{k} {sum(r[k] for r in rs)}" for k in REACT_COUNTS if any(r.get(k) for r in rs))
                print(f"| {ground:11s} | {how:22s} | {way:9s} | {'/'.join(map(str, wins(rs)))} | {st.median(r['legions_left'] for r in rs):.0f}:{st.median(r['attackers_left'] for r in rs):.0f}"
                      f" | {st.median(r['ticks'] / 50 for r in rs):.0f} | {counts}{'  drawn ' + spread([r['drawn'] for r in rs]) if 'bait' in how else ''}")


TRICKS = collections.OrderedDict([("plain attack", "Bl"), ("bait: archers, infantry beside", "BlI"), ("bait: infantry 8 tiles behind", "BlId"), ("his own archers left alone", "BlU"),
                                  ("horsemen at his throwers", "BlV"), ("feint: horsemen", "BlY"), ("feint: javelins", "BlYy")])
CAPTAINS = collections.OrderedDict([("shot at (today)", "SWBHs"), ("no reaction", "SWBH"), ("about to break", "SWBHx"), ("both", "SWBHsx"), ("shot at, helps", "SWBHsg")])


def tricks(starts, jobs, out=None, names=None):
    """The captain of battle 2 to play stands with six groups; the attackers, the same six, play a trick or simply attack."""
    captains = {k: v for k, v in CAPTAINS.items() if not names or v in names}
    battles = [(c, t, n) for c in captains.values() for t in TRICKS.values() for n in range(starts)]
    with tempfile.TemporaryDirectory(prefix="battles-") as base, ThreadPoolExecutor(2) as pool:
        played = dict(zip(SAVES, pool.map(lambda g: play(g, battles, base, max(1, min(jobs, 6) // 2)), SAVES)))
    print("the trick's side won/lost/undecided; men left more than the captain's, and that against the plain attack, same starts; reactions of the captain in all battles")
    for g, ground in (("own", "legionaries"), ("his", "infantry")):
        for captain, c in captains.items():
            for name, t in TRICKS.items():
                rs, plain = ([played[g][f"{n} {c} {x}"][0] for n in range(starts)] for x in (t, "Bl"))
                if out:
                    with open(out, "a") as f:
                        f.writelines(json.dumps(dict(r, city=g)) + "\n" for r in rs)
                w, l, u = wins(rs)
                gain = [side_of(r, 1) - side_of(p, 1) for r, p in zip(rs, plain)]
                came = [r["came"] // 50 for r in rs if r.get("came")]
                counts = " ".join(f"{k} {sum(r[k] for r in rs)}" for k in REACT_COUNTS if any(r.get(k) for r in rs))
                print(f"| {ground:11s} | {captain:15s} | {name:33s} | {l}/{w}/{u} | {st.mean(side_of(r, 1) for r in rs):+4.0f} | " + (f"{st.mean(gain):+4.0f} +-{st.stdev(gain) / len(gain) ** 0.5:2.0f}"
                      if t != "Bl" and starts > 1 else "        ") + f" | {counts}" + (f"; came to it in {len(came)}, day {spread(came)}, of them left {spread([r['lured_left'] for r in rs if r['came']])}" if came else ""))


def flat(test, starts, jobs, out=None):
    """One group of 16 against one on the open field of map M (FORK.md "11.6z p5")."""
    if test == "formation":
        pairs = [(h, a, H, A) for h, H in POSTURES.items() for a, A in POSTURES.items() if "S" not in H or "S" not in A]
        scripts = [(H, A + o) for o in ("", "O") for _, _, H, A in pairs]
    else:
        scripts = [(f"D{h}", f"D{a}") for h in range(1, 6) for a in range(1, 6)]
    battles = [(H, A, n) for H, A in scripts for n in range(starts)]
    with tempfile.TemporaryDirectory(prefix="battles-") as base:
        got = play("own", battles, base, min(jobs, 6))
    by = {s: [got[f"{n} {s[0]} {s[1]}"][0] for n in range(starts)] for s in scripts}
    if out:
        with open(out, "w") as f:
            f.writelines(json.dumps(r) + "\n" for rs in by.values() for r in rs)
    med = lambda rs, k: f"{st.median(r[k] for r in rs):.0f}"
    if test == "formation":
        print("won by home/abroad/undecided, middle men left home:abroad, middle days")
        for h, a, H, A in pairs:
            cells = []
            for o in ("", "O"):
                rs = by[(H, A + o)]
                cells.append("/".join(map(str, wins(rs))) + f"  {med(rs, 'legions_left')}:{med(rs, 'attackers_left')}  {st.median(r['ticks'] / 50 for r in rs):.0f} d")
            print(f"| {h} | {a} | {cells[0]} | {cells[1]} |")
        for o in ("", "O"):
            print("\nthe last tick before the first blow or missile, all starts" + (", without the line rule" if o else "") + ": [deep, wide, halted, tiles walked in a day, morale]: starts")
            for name, X in POSTURES.items():
                for side in (0, 1):
                    seen = collections.Counter(str(r["posture"][side]) for (H, A), rs in by.items() if A.endswith("O") == bool(o) and (H, A)[side].rstrip("O") == X for r in rs)
                    print(f"  {name:14s} {'abroad' if side else 'home  '} {dict(seen.most_common(5))}")
        return
    print(f"wins of the row in {2 * starts}, both ways added (its wins, the other's, undecided)")
    for i, row in enumerate(KINDS, 1):
        cells = []
        for j in range(1, 6):
            h, a = wins(by[(f"D{i}", f"D{j}")]), wins(by[(f"D{j}", f"D{i}")])
            cells.append(f"{h[0]}-{h[1]}-{h[2]} home:abroad" if i == j else f"{h[0] + a[1]}-{h[1] + a[0]}-{h[2] + a[2]}")
        print(f"| {row} | " + " | ".join(cells) + " |")
    print("\nhome against abroad: wins home/abroad/undecided, men left, days, morale before; ! where the row does differently at home and abroad by 6 or more")
    for i, h in enumerate(KINDS, 1):
        for j, a in enumerate(KINDS, 1):
            rs, other = by[(f"D{i}", f"D{j}")], by[(f"D{j}", f"D{i}")]
            mark = "!" if abs(wins(rs)[0] - wins(other)[1]) >= 6 or abs(wins(rs)[1] - wins(other)[0]) >= 6 else " "
            print(f"{mark} {h:11s} {a:11s} {'/'.join(map(str, wins(rs))):8s} {med(rs, 'legions_left')}:{med(rs, 'attackers_left')}  {st.median(r['ticks'] / 50 for r in rs):.0f} d"
                  f"  morale {rs[0]['posture'][0][4]}:{rs[0]['posture'][1][4]}  in formation {st.mean(r['standing'][0] for r in rs):.0f}%:{st.mean(r['standing'][1] for r in rs):.0f}%")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cases", nargs="*")
    ap.add_argument("--starts", type=int, default=8)
    ap.add_argument("--case")
    ap.add_argument("--trace", type=int)
    ap.add_argument("--twice", action="store_true")
    ap.add_argument("--jobs", type=int, default=6)
    ap.add_argument("--out", help="write every battle here as JSON lines")
    ap.add_argument("--pictures", metavar="DIR", help="with one --case and --trace N as its start: four pictures (--ground own or his)")
    ap.add_argument("--ground", default="own", choices=list(SAVES))
    a = ap.parse_args()
    if a.pictures:
        with tempfile.TemporaryDirectory(prefix="battles-") as base:
            pictures(base, a.ground, *a.case.split("/"), a.trace or 0, os.path.expanduser(a.pictures))
        return
    os.environ.setdefault("MALLOC_MMAP_THRESHOLD_", "100000000")  # the ways are looked for in big buffers: a third less time
    os.environ.setdefault("MALLOC_TRIM_THRESHOLD_", "1000000000")
    if a.cases and a.cases[0] == "break":
        break_line(16, a.jobs, a.out)
        return
    if a.cases and a.cases[0] == "react":
        react(a.starts, a.jobs, a.out)
        return
    if a.cases and a.cases[0] == "tricks":
        tricks(a.starts, a.jobs, a.out, a.cases[1:])
        return
    if a.cases and a.cases[0] in ("formation", "kinds"):
        for test in a.cases:
            flat(test, 16, a.jobs, a.out and f"{a.out}.{test}")
        return
    names = a.cases or list(CASES)
    pairs = []
    for name in names:
        for move, without, side in CASES[name][1]:
            if name == "baseline":
                pairs.append((name, (move, without), None, side))
            else:
                pairs.append((name, tuple(move.split("/")), tuple(without.split("/")), side))
    if a.case:
        pairs = [("case", tuple(c.split(":")[0].split("/")), None, 0) for c in a.case.split(",")]
    own_starts = {tuple(c.split(":")[0].split("/")): range(int(c.split(":")[1])) for c in (a.case or "").split(",") if ":" in c}
    starts = [a.trace] if a.trace is not None else list(range(a.starts))
    scripts = list(dict.fromkeys(s for _, m, w, _ in pairs for s in (m, w) if s))
    battles = [(*s, n) for s in scripts for n in own_starts.get(s, starts)] * (2 if a.twice else 1)
    with tempfile.TemporaryDirectory(prefix="battles-") as base, ThreadPoolExecutor(2) as pool:
        played = dict(zip(SAVES, pool.map(lambda g: play(g, battles, base, max(1, min(a.jobs, 6) // 2), a.trace is not None), SAVES)))
    if a.out:
        with open(a.out, "w") as f:
            for g in SAVES:
                for rs in played[g].values():
                    f.writelines(json.dumps(dict(r, city=g)) + "\n" for r in rs)
    if a.twice:
        both = [rs for g in SAVES for rs in played[g].values()]
        print(f"the same start twice: {sum(rs[0] == rs[1] for rs in both)} of {len(both)} the same")
        return
    by = {(g, l, t, n): played[g][f"{n} {l} {t}"][0] for g in SAVES for l, t, n in battles}
    print("won: legions/attackers/undecided; lost: legions : attackers, middle (range) men")
    for s in scripts:
        for g in SAVES:
            line(f"{g} {s[0]}/{s[1]}", [by[(g, *s, n)] for n in own_starts.get(s, starts)])
    print("\nthe side with the move, men left more than the other: with it against without, same starts")
    for name, move, without, side in pairs:
        if not without:
            continue
        for g in SAVES:
            diffs = [side_of(by[(g, *move, n)], side) - side_of(by[(g, *without, n)], side) for n in starts]
            wins = [sum(by[(g, *s, n)]["won"] == (-1 if side else 1) for n in starts) for s in (move, without)]
            mean, error = st.mean(diffs), st.stdev(diffs) / len(diffs) ** 0.5 if len(diffs) > 1 else 0
            same = lambda a, b: all(a[k] == b[k] for k in ("ticks", "legions_left", "attackers_left"))  # an order that changed nothing
            done = sum(happened(by[(g, *move, n)], move[side], side) and not same(by[(g, *move, n)], by[(g, *without, n)]) for n in starts)
            word = "NOT SHOWN, it hardly ever came to it" if done * 2 < len(starts) else "GAIN" if mean > 2.5 * error and mean >= 5 else "LOSS" if -mean > 2.5 * error and mean <= -5 else "no difference shown"
            print(f"{name:9s} {'attack' if side else 'defend'} {g} {'/'.join(move):10s} against {'/'.join(without):8s} "
                  f"{mean:+6.1f} men +-{error:4.1f}  wins {wins[0]} against {wins[1]} of {len(starts)}  took place in {done}  {word}")


if __name__ == "__main__":
    main()
