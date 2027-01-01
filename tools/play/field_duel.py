#!/usr/bin/env python3
"""field_duel.py RED BLUE OUT [--number N] [--game FILE]   two minds lead a battle on an open field, hidden: five groups of 16 each, the same kinds.
RED, BLUE: a model (sonnet, haiku, claude-...) or a JSON file with written answers, one a look (free). The game waits for both answers.
OUT gets red/ and blue/ (pictures, looks, answers, log.jsonl, calls.jsonl), battle.jsonl and game.log. --number: odd swaps the ends of the field.
C3_DATA: the Caesar III files (default ~/caesar3 or ~/c3game), only read."""
import argparse, json, os, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
GAME = os.path.join(ROOT, "build/augustus.app/Contents/MacOS/augustus" if sys.platform == "darwin" else "build/augustus")
SKIP = (".svx", ".sav", ".ini", ".jsonl", ".json", ".exe", ".dll", ".dylib", ".app")
SAVE, MEMORY, SECONDS = "Mediolanum 09-12-26 18-22.svx", 1000000, 2400  # KB; the longest battle


def field_save():
    data = os.environ.get("C3_DATA") or next((d for d in map(os.path.expanduser, ("~/caesar3", "~/c3game")) if os.path.isdir(d)), "")
    if not os.path.isdir(data):
        sys.exit("no Caesar III files: say where they are with C3_DATA")
    field = next((f for f in (os.path.join(data, SAVE), os.path.expanduser("~/.local/share/c3-gov/battlefield.svx")) if os.path.exists(f)), None)
    if not field:
        sys.exit("the save with the field is missing")
    return data, field


def prepare(folder):
    """Links to the game's files, the field and a home of its own. Returns the environment of a hidden game."""
    data, field = field_save()
    for name in os.listdir(data):
        f = os.path.join(data, name)
        if not name.startswith(".") and name not in ("visit", "config", "savegames", "screenshots") and not name.lower().endswith(SKIP):
            os.symlink(f, os.path.join(folder, name))
    shutil.copyfile(field, os.path.join(folder, "field.svx"))
    home = os.path.join(folder, "home")
    os.makedirs(os.path.join(home, "Library/Application Support"))
    with open(os.path.join(folder, "features.json"), "w") as f:
        f.write('{"opponent": true}')
    return dict(os.environ, HOME=home, CFFIXED_USER_HOME=home, XDG_CONFIG_HOME=home, XDG_DATA_HOME=home, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
                FORK_AI_PROVIDER="mock", FORK_PLAYLOG="0", FORK_PLAYBATTLE="2", FORK_PLAYBATTLE_SAVE="field.svx")


def watch(game, seconds=SECONDS):
    """Until the game ends; it is stopped when it takes too much memory or time."""
    began = time.time()
    while game.poll() is None:
        size = subprocess.run(["ps", "-o", "rss=", "-p", str(game.pid)], capture_output=True, text=True).stdout.strip()
        if int(size or 0) > MEMORY or time.time() - began > seconds:
            print("stopped:", size, "KB,", round(time.time() - began), "s")
            game.kill()
        time.sleep(0.2)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("red"); p.add_argument("blue"); p.add_argument("out")
    p.add_argument("--number", default="0")
    p.add_argument("--game", default=GAME)
    a = p.parse_args()
    field_save()
    out = os.path.abspath(a.out)
    os.makedirs(out)  # never over an earlier battle
    for side in ("red", "blue"):
        os.mkdir(os.path.join(out, side))
    with tempfile.TemporaryDirectory(prefix="c3-duel-") as folder:
        env = prepare(folder)
        running = []
        try:
            for side, mind in (("red", a.red), ("blue", a.blue)):
                how = ["--answers", os.path.abspath(mind)] if mind.endswith(".json") else ["--model", mind]
                running.append(subprocess.Popen([sys.executable, os.path.join(ROOT, "tools/play/battle_mind.py"), "--duel", *how, os.path.join(out, side)],
                                                stdout=open(os.path.join(out, side, "mind.log"), "w"), stderr=subprocess.STDOUT))
            env.update(FORK_PLAYBATTLE_NUMBER=a.number, FORK_PLAYBATTLE_LOG=os.path.join(out, "battle.jsonl"),
                       FORK_PLAYBATTLE_MIND=os.path.join(out, "red"), FORK_PLAYBATTLE_MIND2=os.path.join(out, "blue"))
            began = time.time()
            game = subprocess.Popen([a.game, folder], cwd=folder, env=env, stdout=open(os.path.join(out, "game.log"), "w"), stderr=subprocess.STDOUT)
            running.append(game)
            watch(game)
        finally:
            for r in running:
                if r.poll() is None:
                    r.terminate()
                r.wait()
    result = [json.loads(line) for line in open(os.path.join(out, "battle.jsonl")) if '"result"' in line]
    if not result:
        sys.exit(f"no end; the game's code was {game.returncode}")
    r, cost = result[0], {}
    for side in ("red", "blue"):
        path = os.path.join(out, side, "calls.jsonl")
        cost[side] = round(sum(json.loads(line)["dollars"] or 0 for line in open(path)), 2) if os.path.exists(path) else 0
    summary = {"red": a.red, "blue": a.blue, "number": a.number, "won": {"you": "blue", "he": "red"}.get(r["won"], "nobody"), "day": r["day"],
               "standing": {"red": r["standing"][1], "blue": r["standing"][0]}, "alive": {"red": r["his"], "blue": r["yours"]}, "dollars": cost, "seconds": round(time.time() - began)}
    with open(os.path.join(out, "summary.json"), "w") as f:
        json.dump(summary, f)
    print(json.dumps(summary))


if __name__ == "__main__":
    main()
