#!/usr/bin/env python3
"""The governor's test bed (Empire mode step 2): each exam is a save with one thing broken (FORK_SIM_BREAK),
played by a governor and compared with the same city left alone. The simulation is deterministic, so the left-alone
run is the exact baseline, and two runs of the LLM governor differ only by its answers.

Usage:
  tools/test/governor_exams.py [--set tune|held|all] [--breaks a,b] [--govs none,able,map] [--months 24]
                               [--every 3] [--reasoning none] [--repeats 1] [--jobs 8] [--out DIR]

Needs the game built in build/ (macOS .app or Linux binary) and the saves in $C3_DATA (default ~/caesar3).
'map' calls the LLM (OpenRouter key in $C3_DATA/keys.json): with the defaults about $0.003 per exam run.
Prints one row per exam: people, mood, favour, treasury at the end, as the change against left alone.
"""
import argparse, concurrent.futures, json, os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SETS = {
    # Used while tuning the harness and the playbook
    "tune": ["Syracusae 03-12-26 21-25.svx", "Syracusae 03-12-26 21-30.svx", "Syracusae 03-12-26 21-43.svx"],
    # Held back: never looked at while tuning, only to check that a change generalises
    "held": ["Syracusae 03-12-26 21-40.svx", "Syracusae 06-12-26 09-11.svx", "Syracusae 06-12-26 12-59.svx"],
}
BREAKS = ["none", "granary", "food", "markets", "prefects", "engineers", "temples", "mars", "broke", "wages", "tax"]


def binary():
    mac = os.path.join(ROOT, "build/augustus.app/Contents/MacOS/augustus")
    return mac if os.path.exists(mac) else os.path.join(ROOT, "build/augustus")


def run_one(save, brk, gov, rep, a):
    data = os.path.expanduser(os.environ.get("C3_DATA", "~/caesar3"))
    tag = f"{save[-9:-4]}-{brk}-{gov}-{rep}"
    env = dict(os.environ, FORK_SIMULATE=save, FORK_SIM_MONTHS=str(a.months), FORK_SIM_GOVERNANCE=gov,
               FORK_LOGIC_ONLY="1", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", FORK_PLAYLOG="0",
               HOME=os.path.join(a.out, "home-" + tag), FORK_SIM_EVERY=str(a.every),
               FORK_SIM_MODEL=a.model, FORK_SIM_REASONING=a.reasoning, FORK_SIM_MAX_TOKENS="8000")
    if brk != "none":
        env["FORK_SIM_BREAK"] = brk
    os.makedirs(env["HOME"], exist_ok=True)
    out = subprocess.run([binary(), data], env=env, capture_output=True, text=True, timeout=1800).stdout
    lines = [json.loads(l) for l in out.splitlines() if l.startswith("{")]
    with open(os.path.join(a.out, tag + ".jsonl"), "w") as f:
        f.write("\n".join(json.dumps(l) for l in lines) + "\n")
    years = [l for l in lines if "year" in l]
    cost = next((l["cost_usd"] for l in lines if "cost_usd" in l), 0)
    orders = ok = 0
    for l in lines:
        for r in l.get("result", "").split("\n"):
            if r.startswith("- "):
                orders += 1
                ok += r.startswith(("- built", "- held", "- repaired", "- tax", "- wages", "- labour")) or "done for" in r
    return (save, brk, gov, rep), {"end": years[-1] if years else None, "cost": cost, "orders": orders, "ok": ok}


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--set", default="tune", choices=["tune", "held", "all"])
    p.add_argument("--breaks", default=",".join(BREAKS))
    p.add_argument("--govs", default="none,able,map")
    p.add_argument("--months", type=int, default=24)
    p.add_argument("--every", type=int, default=3)
    p.add_argument("--model", default="anthropic/claude-haiku-5.5")
    p.add_argument("--reasoning", default="none")
    p.add_argument("--repeats", type=int, default=1)
    p.add_argument("--jobs", type=int, default=8)
    p.add_argument("--out", default="/tmp/governor-exams")
    a = p.parse_args()
    os.makedirs(a.out, exist_ok=True)
    saves = SETS["tune"] + SETS["held"] if a.set == "all" else SETS[a.set]
    breaks, govs = a.breaks.split(","), a.govs.split(",")
    if "none" not in govs:
        govs = ["none"] + govs  # the baseline is always needed
    jobs = [(s, b, g, r) for s in saves for b in breaks for g in govs
            for r in range(a.repeats if g.startswith("map") or g.startswith("llm") else 1)]
    results = {}
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        for key, res in pool.map(lambda j: run_one(*j, a), jobs):
            results[key] = res
    total = sum(r["cost"] for r in results.values())
    print(f"{'save':6} {'break':10} {'governor':8} {'people':>14} {'mood':>9} {'favour':>9} {'treasury':>14} orders")
    summary = []
    for s in saves:
        for b in breaks:
            base = results[(s, b, "none", 0)]["end"]
            for g in govs:
                for r in range(a.repeats if g.startswith("map") or g.startswith("llm") else 1):
                    res = results[(s, b, g, r)]
                    e = res["end"]
                    if not e or not base:
                        print(f"{s[-9:-4]:6} {b:10} {g:8} failed")
                        continue
                    dp = (e["people"] / base["people"] - 1) * 100 if base["people"] >= 100 else None
                    row = {"save": s, "break": b, "gov": g, "rep": r, "people": e["people"], "people_vs_none": dp,
                           "mood": e["mood"], "favour": e.get("favour"), "treasury": e["treasury"],
                           "orders": res["orders"], "ok": res["ok"], "cost": res["cost"]}
                    summary.append(row)
                    rel = "" if g == "none" else (f" {dp:+4.0f}%" if base["people"] >= 100 else f" +{e['people'] - base['people']}")
                    print(f"{s[-9:-4]:6} {b:10} {g:8} {e['people']:>7}{rel:>7} {e['mood']:>4} {e['mood'] - base['mood']:+4}"
                          f" {e.get('favour', 0):>4} {e.get('favour', 0) - base.get('favour', 0):+4}"
                          f" {e['treasury']:>7} {e['treasury'] - base['treasury']:+6} {res['ok']}/{res['orders']}")
    with open(os.path.join(a.out, "summary.json"), "w") as f:
        json.dump(summary, f, indent=1)
    print(f"LLM cost ${total:.3f}; logs in {a.out}")


if __name__ == "__main__":
    sys.exit(main())
