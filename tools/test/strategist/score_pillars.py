import json, glob, sys
# The game's win conditions: population and the four ratings, each against the scenario's target
P = [("people", "goal_people"), ("culture", "goal_culture"), ("prosperity", "goal_prosperity"),
     ("peace", "goal_peace"), ("favour", "goal_favour")]
print(f"{'run':24} {'people':>11} {'culture':>7} {'prosp':>6} {'peace':>6} {'favour':>6} {'pillars':>8} |"
      f" {'mood':>4} {'health':>6} {'treas':>6} {'ruins':>5}  cost")
for f in sorted(glob.glob(sys.argv[1] + "/*.jsonl")):
    L = [json.loads(l) for l in open(f) if l.strip()]
    y = [l for l in L if "year" in l]
    if not y:
        print(f, "failed")
        continue
    e = y[-1]
    c = next((l["cost_usd"] for l in L if "cost_usd" in l), 0)
    # each pillar as a share of its target, capped at 100%; the score is their mean
    sc = [min(1, e[k] / e[g]) if e[g] else 1 for k, g in P]
    print(f"{f.split('/')[-1][:-6]:24} {e['people']:>6}/{e['goal_people']} {e['culture']:>4}/{e['goal_culture']}"
          f" {e['prosperity']:>3}/{e['goal_prosperity']} {e['peace']:>3}/{e['goal_peace']} {e['favour']:>3}/{e['goal_favour']}"
          f" {100 * sum(sc) / 5:>7.0f}% | {e['mood']:>4} {e['health']:>6} {e['treasury']:>6} {e['ruins']:>5}  ${c:.4f}")
