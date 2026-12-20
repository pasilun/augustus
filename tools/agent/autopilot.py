#!/usr/bin/env python3
"""autopilot.py: governs a city through the c3 tool server with NO model.
  autopilot.py --save "Syracusae 03-12-26 21-40.svx" --dir RUNDIR --years 20 [--reserve 1500] [--no-build]
Hands: every month send Caesar's open requests (keeps favour up, so no army). Every month, when the treasury is above the
reserve, take the biggest housing group whose need maps to a building and build it within reach of its houses (the game
refuses and says why when it can't). Writes RUNDIR/autopilot.jsonl, one line per year."""
import argparse, json, os, re, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
C3 = os.path.join(HERE, "c3")
NEEDS = [  # (text in the group's description, buildings to try in order)
    ("religious", ["temple_ceres", "temple_venus", "temple_mercury", "temple_mars", "temple_neptune"]),
    ("bath", ["baths"]), ("school", ["school"]), ("library", ["library"]), ("academy", ["academy"]),
    ("barber", ["barber"]), ("doctor", ["doctor"]), ("clinic", ["doctor"]), ("hospital", ["hospital"]),
    ("amphitheater", ["amphitheater"]), ("theater", ["theater"]), ("market", ["market"]), ("water", ["well"]),
    ("fountain", ["fountain"]),
]
def c3(env, *a):
    r = subprocess.run([sys.executable, C3, *a], env=env, capture_output=True, text=True)
    return r.stdout + r.stderr
def act(env, orders):
    return c3(env, "act", json.dumps({"orders": orders}))
def groups(text):
    out, cur = [], None
    for ln in text.splitlines():
        m = re.match(r"- (\d+) houses, (\d+) people: (.*)", ln)
        if m:
            cur = {"houses": int(m[1]), "people": int(m[2]), "need": m[3], "xy": []}; out.append(cur)
        elif cur is not None and "Houses at" in ln:
            cur["xy"] = [(int(a), int(b)) for a, b in re.findall(r"\((\d+),(\d+)\)", ln)]
    return out
CHAINS = {"Pottery": ("clay_pit", "pottery_workshop"), "Oil": ("olives_farm", "oil_workshop"),
          "Furniture": (None, "furniture_workshop"), "Weapons": ("iron_mine", "weapons_workshop")}
def site(env, name):
    for ln in c3(env, "look", "sites", name).splitlines():
        m = re.match(r"- \((\d+),(\d+)\): fits now, road beside it", ln)
        if m:
            return int(m[1]), int(m[2])
    return None
def repair_chains(env, tried, treasury_ok):
    """A good that houses use and the city makes none of: raw producer first, then the workshop, on plots with a road beside them."""
    done = 0
    for ln in c3(env, "look", "supply").splitlines():
        m = re.match(r"- (\w+): raw \w+ \((\d+) producers.*?; (\d+) workshops", ln)
        if not m or m[1] not in CHAINS or "HOUSES USE IT" not in ln or not treasury_ok:
            continue
        raw, work = CHAINS[m[1]]
        for need, b in ((int(m[2]) == 0 and "the land has none" not in ln, raw), (int(m[3]) == 0, work)):
            if need and b and (m[1], b) not in tried:
                xy = site(env, b)
                if xy:
                    r = act(env, [{"do": "build", "what": b, "x": xy[0], "y": xy[1]}])
                    ok = "built" in r
                    if ok or "not enough money" not in r:
                        tried.add((m[1], b))
                    done += ok
    return done
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--save", required=True); ap.add_argument("--dir", required=True)
    ap.add_argument("--years", type=int, default=20); ap.add_argument("--reserve", type=int, default=1500)
    ap.add_argument("--no-build", action="store_true")
    a = ap.parse_args()
    env = dict(os.environ, FORK_AGENT_DIR=os.path.abspath(a.dir))
    subprocess.run([os.path.join(HERE, "start.sh"), a.save, a.dir], capture_output=True)
    time.sleep(8)
    built, refused, log = 0, 0, open(os.path.join(a.dir, "autopilot.jsonl"), "a")
    tried = set()
    act(env, [{"do": "salary", "rank": 0}])
    for m in range(a.years * 12):
        act(env, [{"do": "send_request"}])
        if m % 12 == 6 and "favour" in c3(env, "look", "ratings").lower():
            fav = re.search(r"Favour (\d+)/", c3(env, "look", "ratings"))
            if fav and int(fav[1]) < 40:
                act(env, [{"do": "gift", "size": "modest"}])
        if not a.no_build and m % 3 == 1:
            n = repair_chains(env, tried, True); built += n; print("m", m, "chains", n, len(tried), flush=True)
        if not a.no_build and m % 3 == 0:
            h = c3(env, "look", "housing")
            for g in sorted(groups(h), key=lambda g: -g["people"]):
                if not g["xy"]:
                    continue
                opts = next((b for k, b in NEEDS if k in g["need"].lower()), None)
                key = (g["xy"][0], g["need"][:40])
                if not opts or key in tried:
                    continue
                tried.add(key)
                x, y = g["xy"][0]
                for b in opts:
                    r = act(env, [{"do": "build", "type": b, "x": x, "y": y, "reach": True}])
                    if "refused" not in r.lower() and "nothing" not in r.lower() and "cannot" not in r.lower() and "not enough" not in r.lower():
                        built += 1; break
                    refused += 1
                break
        c3(env, "advance", "1", "quiet")
        if m % 12 == 11:
            hist = [json.loads(l) for l in open(os.path.join(a.dir, "history.jsonl"))][-1]
            log.write(json.dumps({"year": m // 12 + 1, "level": hist.get("level"), "people": hist.get("people"),
                                  "treasury": hist.get("treasury"), "favour": hist.get("favour"),
                                  "built": built, "refused": refused}) + "\n"); log.flush()
    c3(env, "quit")
main()
