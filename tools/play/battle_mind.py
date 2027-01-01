#!/usr/bin/env python3
"""battle_mind.py [--fake | --answers FILE] FOLDER   leads red in a battle to play (battle.sh 2 llm). The game writes N.png, then N.json;
this answers with N.answer.json: {"he": "...", "orders": [{"group": 1, "do": "line|column|attack|back", "target": "archers"}], "why": "..."}.
Without an option Claude answers, through the claude program. --answers: a JSON list of texts, one a look, written as they are (a test).
battle.sh stops it with the game.
battle_mind.py --war [--fake | --answers FILE] VISIT   leads his soldiers in the war between the cities: every folder battle-N that the game makes
in VISIT from now on is a battle, with a look for each side of the war ("you" in N.json).
battle_mind.py --duel [--model M | --answers FILE] FOLDER   leads one side of a battle of two minds (field_duel.py); the game waits for it
battle_mind.py --report LOG FOLDER   what the mind saw and ordered, in plain lines, and what its calls would cost at list price."""
import argparse, base64, json, os, re, signal, subprocess, sys, tempfile, time

MAX_CALLS, SECONDS, DOLLARS = 14, 60, "0.15"
WAR_CALLS = 24  # as MAX_LOOKS in battlemind.c
DUEL_CALLS = 20  # as DUEL_LOOKS
SYSTEM = ("You command {side} in a battle of the city builder Caesar III (Augustus). You see only the screen, as a player does. "
          "Answer with one JSON object and nothing else.")
RULES = """You lead red; blue is the enemy, led by somebody who thinks and may change his plan. Win: drive the enemy off the field. A battle in which nobody attacks is not a win.
In the picture your men wear red and the enemy's blue, but the archers and javelins of both sides are pale: at_pixel tells which are yours. The red banners are yours; each stands among the men of its group. His men have no banners.
How to win:
- Many against few wins. Keep the whole army together: foot in front in column, archers and javelins "behind" it, horsemen last, when the enemy is busy with your foot.
- Who stands in column beats who walks in. If he comes to you, stand and let him come; if he doesn't, or a group of his is alone, send everybody at once.
- All or nobody: never send one group alone, and don't call a group out of a fight; men who turn away mostly die.
Rules:
- Legionaries (150 health, attack 10, defence 2) get +5 defence and +4 attack in a column, +2 defence and +4 attack in a line, but only while they stand still and face the enemy; less defence when hit from the side or back. In a column arrows hardly hurt them, in a line they do.
- Archers (90 health, attack 6) shoot up to 12 tiles, one arrow a day each, by themselves, while they stand and an enemy is within reach.
- Javelins (80 health, attack 4) throw up to 10 tiles, one javelin every two days each, as strong as an arrow.
- Infantry (110 health, attack 8, defence 1): standing still in a column +3 defence, in a line +1.
- Horsemen (120 health, attack 8, no defence): fast, good for throwers and for the back of men who fight.
- Tiles a day: legionaries and infantry 3, the others 4 or more. A tile is about {tile} pixels wide in the picture.
- Men in a fight ignore orders. A group flees for good when it has lost many men; morale shows how near that is.
Orders:
- line: the group takes a wide double line, where it stands (an attack is broken off).
- column: the same, in a closed column.
- attack, with a target ("legionaries", "infantry", "horsemen", "javelins", "archers" or "any"): it walks into the nearest enemy group of that kind (any, if there is none), fights it until it is beaten and goes on to the next, until it gets another order. It keeps its formation. Archers and javelins don't walk in: they stop within reach of that group and shoot.
- behind: it walks to 4 tiles behind your nearest foot group, follows it, and stands there; archers and javelins shoot from there.
- back: it walks 8 tiles back, away from the enemy's side, and stands there.
An order stands until you give another. The battle does not wait: a day takes about 4 seconds, so your orders arrive a few days after the picture. You get a new look every 4 days, every 2 once anybody fights, {left} more after this one.
A group whose last_order is "none" {unordered}"""
UNORDERED = "stands in a double line where it began; give it \"column\" before \"attack\"."
GO_FORM = ("line, column, attack, back or behind\", \"target\": \"only with attack\"", "line, column, attack, back, behind or go\", \"target\": \"only with attack\", \"to\": \"only with go\"")
FORM = """Answer: {"he": "one sentence: what the enemy does", "orders": [{"group": 1, "do": "line, column, attack, back or behind", "target": "only with attack"}], "why": "one sentence"}
orders holds only changes; [] if everything goes on as it is."""
WAR = {
    "defend your city": ("the red defenders", "You lead red, the legions of your city; blue is the enemy, who attacks it, led by somebody who thinks and may change his plan. Win: "
        "drive him out before he holds the middle of your city, and before he has wrecked it: every building he pulls down is lost to you. buildings_lost counts them.\nIn the picture your men wear red and the enemy's blue, but the archers and javelins of both sides are pale: "
        "at_pixel tells which are yours. The red banners are yours; each stands among the men of its group. His men have no banners."),
    "attack his city": ("the blue attackers", "You lead blue, inside the enemy's city; red are its legions, led by somebody who thinks and may change his plan. Win: drive his legions off, "
        "so that your men can hold the middle of his city.\nIn the picture your men wear blue and the enemy's red, but the archers and javelins of both sides are pale: "
        "at_pixel tells which are yours. The red banners are the enemy's; each stands among the men of its group. Your men have no banners."),
}
# a battle of two minds: the same words for both
FIELD_END = (" Win: drive the enemy off the field. On day 60 the battle ends, and the side with more men standing wins. "
             "Both sides began with the same five groups, on open ground.")
FIELD = {
    "red on the field": ("the red side", "You lead red; blue is the enemy, led by somebody who thinks and may change his plan. In the picture your men wear red and the enemy's blue, "
        "but the archers and javelins of both sides are pale: at_pixel tells which are yours. The red banners are yours; each stands among the men of its group. His men have no banners."),
    "blue on the field": ("the blue side", "You lead blue; red is the enemy, led by somebody who thinks and may change his plan. In the picture your men wear blue and the enemy's red, "
        "but the archers and javelins of both sides are pale: at_pixel tells which are yours. The red banners are the enemy's; each stands among the men of its group. Your men have no banners."),
}
WAR_UNORDERED = {
    "defend your city": "is led by your captain: he puts all such groups in one line of columns between the enemy and the middle of your city, throwers behind, and lets the enemy come.",
    "attack his city": "is led by your captain: it goes into the city and fights who is near, and where few of his soldiers are left it takes the middle; 16 days there win the city. "
        "A group with an order from you doesn't go there.",
}
# instead of the field's "How to win", which leaves a man free to wreck what nobody guards
WAR_HOW = {
    "defend your city": """
The map shows the whole city from above, with a line every 20 tiles; tile [0, 0] is its top left corner, x goes right and y down. Yellow: houses; brown: other buildings; light green: open ground; dark green: trees and rocks, no way through; blue: water; black: walls; grey: rubble; pale: roads. Red markers with a number are your groups, blue ones the enemy's, purple letters the places in the list "places": open ground on his way to your houses, outside them.
While the armies are far apart (armies_near false) there is only the map. Once they are near you also get a picture of the fight.
How to win:
- Fight outside the city. Between houses your men can't form up and fight one by one, and what stands there is wrecked. So as soon as he has come, send your men with "go" to one place on open ground that all of them reach before him; its days tell you. All to the same place: they line up side by side there in column, archers and javelins behind, and face him. They are ready before he comes, and he has to walk into them.
- Never let men stand or wait between the houses. They go in only to attack a group that is wrecking the city, and come out to the place again when it is beaten. A "go" to a tile among the houses is changed to the nearest place outside. His horsemen come long before his foot: a place is still good if you are there before his foot.
- He comes in group by group. While only a few of his men are near, attack them together before the rest has come.
- If a group goes past you to the houses, or is among them already, send a force that is clearly stronger than it after it at once, horsemen and the nearest foot first; the rest keeps the place. Don't wait for an enemy who stands still somewhere while others wreck the city.
- Standing in column beats walking in. Against a strong group that comes straight at you, stand and let it come.
- When you are much the weaker, keep everybody together, still outside the houses, and choose his smallest or most distant group. Don't call a group out of a fight; men who turn away mostly die.
- A group that has done its work gets a new order: the next enemy, or back to the place.
""",
}
child = None


def pace(folder, n):
    """What the battle's clock does to the orders, from the last two looks and the last answer; a pause counts as slow."""
    late = "Your answer reaches your men some days after the picture, so order what will still be right then. "
    try:
        with open(os.path.join(folder, f"{n - 1}.json")) as f:
            before = json.load(f)["day"]
        with open(os.path.join(folder, f"{n}.json")) as f:
            days = json.load(f)["day"] - before
        at = [os.path.getmtime(os.path.join(folder, name)) for name in (f"{n - 1}.json", f"{n}.json", f"{n - 1}.answer.json")]
        if days > 0 and at[1] > at[0]:
            day = (at[1] - at[0]) / days
            late = f"A day takes about {day:.1f} seconds, and your last answer reached your men about {max(1, round((at[2] - at[0]) / day))} days after its picture: order what will still be right then. "
    except (OSError, ValueError, KeyError):
        pass  # the first look, or no answer to the last
    return late + "You get a new look once your answer has arrived, "


def words(look):
    """The system prompt and the rules: those of the field, or of the side he has in the war."""
    you = look.get("you")
    if you in FIELD:
        side, first = FIELD[you]
        rest = RULES[RULES.index("\nHow to win:"):].replace("{unordered}", UNORDERED)
        clock = rest.index("The battle does not wait:"), rest.index("You get a new look every")
        return SYSTEM.format(side=side), first + FIELD_END + rest[:clock[0]] + "The battle waits for your answer: your orders are followed at once. " + rest[clock[1]:]
    if you not in WAR:
        return SYSTEM.format(side="the red defenders"), RULES.replace("{unordered}", UNORDERED)
    side, first = WAR[you]
    rest = RULES[RULES.index("\nHow to win:"):]
    if you in WAR_HOW:
        rest = WAR_HOW[you] + rest[rest.index("Rules:\n"):]
    clock = rest.index("a day takes about 4 seconds"), rest.index("{left} more after")
    rest = rest[:clock[0]].rstrip().removesuffix("The battle does not wait:") + "The battle does not wait. {pace}" + rest[clock[1]:]
    if you == "defend your city":
        rest = rest.replace("\n- back: it walks", """\n- go, with "to": the letter of a place, or a tile [x, y]: it walks there, forms a closed column that faces the enemy, and stands. Groups sent to the same place stand side by side.\n- back: it walks""")
    return SYSTEM.format(side=side), first + rest.replace(
        "{unordered}", WAR_UNORDERED[you] + " A group without at_pixel is outside the picture.")


def fake(look, folder, history):
    """A mind: the look (dict), the folder with the pictures and its own earlier answers in, the answer out."""
    if look["look"] == 1:
        return {"orders": [{"group": 1, "do": "column"}, {"group": 2, "do": "attack", "target": "legionaries"}, {"group": 3, "do": "line"},
                           {"group": 4, "do": "attack", "target": "infantry"}, {"group": 5, "do": "attack", "target": "archers"}]}
    return {"orders": []}


model = "opus"


def tokens(result):
    usage = result.get("usage") or {}
    return {"in": sum(usage.get(k) or 0 for k in ("input_tokens", "cache_creation_input_tokens", "cache_read_input_tokens")), "out": usage.get("output_tokens") or 0}


def claude(look, folder, history):
    global child
    n = look["look"]
    system, rules = words(look)
    content = []
    for i in (n - 1, n):
        picture = os.path.join(folder, f"{i}.png")
        if i and os.path.exists(picture):
            content.append({"type": "text", "text": "Now:" if i == n else "The look before:"})
            with open(picture, "rb") as f:
                data = base64.b64encode(f.read()).decode()
            content.append({"type": "image", "source": {"type": "base64", "media_type": "image/png", "data": data}})
    city = os.path.join(folder, f"{n}.map.png")
    if os.path.exists(city):
        with open(city, "rb") as f:
            content += [{"type": "text", "text": "The map now:"},
                        {"type": "image", "source": {"type": "base64", "media_type": "image/png", "data": base64.b64encode(f.read()).decode()}}]
    before = "\n".join(f"day {h['day']}: he: {h.get('he', '')} | your orders: {json.dumps(h['orders'])}" for h in history) or "none, this is your first"
    text = (rules.replace("{left}", str(MAX_CALLS - n)).replace("{tile}", str(look["tile_pixels"])).replace("{pace}", pace(folder, n)) + "\n\nYour earlier looks:\n" + before +
            "\n\nNow, as your military panel shows it (at_pixel: the middle of your group in the picture \"Now\"):\n" + json.dumps(look) + "\n\n" + (FORM.replace(*GO_FORM) if look.get("you") == "defend your city" else FORM))
    content.append({"type": "text", "text": text})
    message = json.dumps({"type": "user", "message": {"role": "user", "content": content}}) + "\n"
    command = ["claude", "-p", "--model", model, "--effort", "low", "--setting-sources", "", "--strict-mcp-config", "--disable-slash-commands",
               "--tools", "", "--system-prompt", system, "--max-budget-usd", DOLLARS, "--input-format", "stream-json", "--output-format", "stream-json",
               "--verbose"]
    env = {k: v for k, v in os.environ.items() if k not in ("CLAUDECODE", "CLAUDE_CODE_ENTRYPOINT",
           "ANTHROPIC_API_KEY", "ANTHROPIC_AUTH_TOKEN")}  # the sign-in, never a key that would bill the API
    began, result, error = time.time(), {}, None
    with tempfile.TemporaryDirectory(prefix="mind-") as empty:
        child = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, env=env, cwd=empty)
        try:
            out, _ = child.communicate(message, timeout=SECONDS)
        except subprocess.TimeoutExpired:
            child.kill()
            out, _ = child.communicate()
            error = f"no answer in {SECONDS} s"
        child = None
    for line in out.splitlines():
        try:
            event = json.loads(line)
        except ValueError:
            continue
        if event.get("type") == "result":
            result = event
    with open(os.path.join(folder, "calls.jsonl"), "a") as f:
        f.write(json.dumps({"look": n, "seconds": round(time.time() - began, 1), "dollars": result.get("total_cost_usd", 0), "usage": tokens(result),
                            "models": list(result.get("modelUsage", {}))}) + "\n")
    found = re.search(r"\{.*\}", result.get("result") or "", re.S)
    if error or not found:
        raise ValueError(error or f"no JSON in the answer: {str(result.get('result'))[:200]}")
    answer = json.loads(found.group())
    if not isinstance(answer.get("orders"), list):
        raise ValueError("no orders in the answer")
    return answer


def stop(*_):
    if child:
        child.kill()
    os._exit(0)


def twice(mind):
    """For a game that waits: a second try, and then an answer that the game logs as one it can't read."""
    def ask(*a):
        for _ in range(2):
            try:
                return mind(*a)
            except Exception as e:
                print(f"look {a[0]['look']}: {e!r}", flush=True)
        return "no answer"
    return ask


def lead(mind, folder, parent, over=lambda: False):
    done, calls, history = 0, 0, []
    while os.getppid() == parent and os.path.isdir(folder) and calls < MAX_CALLS and not over():
        n = done + 1
        while os.path.exists(os.path.join(folder, f"{n + 1}.json")):
            n += 1  # only the newest look counts
        path = os.path.join(folder, f"{n}.json")
        if not os.path.exists(path):
            time.sleep(0.1)
            continue
        done, calls, began = n, calls + 1, time.time()
        try:
            with open(path) as f:
                look = json.load(f)
            answer = mind(look, folder, history)
        except Exception as e:  # no answer: red goes on as it was told
            print(f"look {n}: {e!r}", flush=True)
            continue
        if isinstance(answer, dict):
            history.append(dict(answer, day=look["day"]))
            answer = json.dumps(answer)
        path = os.path.join(folder, f"{n}.answer.json")
        with open(path + ".tmp", "w") as f:
            f.write(answer)
        os.replace(path + ".tmp", path)
        print(f"look {n}: {answer} after {time.time() - began:.1f} s", flush=True)


def war(mind, visit, parent):
    def battle(n):
        return os.path.join(visit, f"battle-{n}")
    n = 1
    while os.path.isdir(battle(n)):
        n += 1  # of an earlier evening
    while os.getppid() == parent:
        if os.path.isdir(battle(n)):
            print(f"battle {n}", flush=True)
            lead(mind, battle(n), parent, lambda: os.path.isdir(battle(n + 1)))
            n += 1
        time.sleep(0.5)


def lines(path):
    if not os.path.exists(path):
        return []
    with open(path) as f:
        return [json.loads(line) for line in f if line.strip()]


def report(log, folder):
    calls = {c["look"]: c for c in lines(os.path.join(folder, "calls.jsonl"))}
    looks, entries = {}, lines(log)
    for e in entries:
        if e.get("what") == "his look":
            looks[e["look"]] = e["day"]
    print("What red's mind saw and ordered:" if any(e.get("what") in ("his reading", "his order") for e in entries) else "Red's mind gave no answer.")
    for e in entries:
        if e.get("what") == "his reading":
            took = f", {calls[e['look']]['seconds']:.0f} s to think" if e["look"] in calls else ""
            print(f"  Day {e['day']:.0f} (he looked on day {looks.get(e['look'], 0):.0f}{took}): \"{e['he']}\"\n      Why: \"{e['why']}\"")
        elif e.get("what") == "his order":
            who = f"group {e['group']}: " if e["group"] else ""
            print(f"      {who}{e['order']}{' - ' if e['order'] else ''}{e['result']} (day {e['day']:.0f})")
    if calls:
        print(f"{len(calls)} calls; at list price they would have cost ${sum(c['dollars'] for c in calls.values()):.2f}"
              " (one broken off at the end is not counted).")


def main():
    global model, MAX_CALLS
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--fake", action="store_true")
    p.add_argument("--answers")
    p.add_argument("--model", default=model, help="what leads red, e.g. sonnet")
    p.add_argument("--report", metavar="LOG")
    p.add_argument("--war", action="store_true")
    p.add_argument("--duel", action="store_true")
    p.add_argument("folder")
    a = p.parse_args()
    model = a.model
    if a.war:
        MAX_CALLS = WAR_CALLS
    if a.duel:
        MAX_CALLS = DUEL_CALLS
    if a.report:
        return report(a.report, a.folder)
    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    mind = fake if a.fake else claude
    if a.answers:
        with open(a.answers) as f:
            texts = json.load(f)
        mind = lambda look, *_: texts[look["look"] - 1] if look["look"] <= len(texts) else '{"orders": []}'
    if a.duel:
        mind = twice(mind)
    (war if a.war else lead)(mind, a.folder, os.getppid())


main()
