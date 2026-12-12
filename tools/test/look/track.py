#!/usr/bin/env python3
"""Progress tracking for the governor (FORK.md "The fixed test"). One row per run in tools/test/look/progress.csv:
the scenario's win conditions and the scorecard at the end of the run, plus the commit, so results can be compared
over time. Usage: track.py <run.jsonl> <save> <exam> <arm> [picture]   (prints the history for that save and exam)
Progress = the mean of the five win conditions, each as a share of its target (capped at 100%), 0 if no people."""
import csv, json, os, subprocess, sys, datetime
HERE = os.path.dirname(os.path.abspath(__file__)); CSV = os.path.join(HERE, 'progress.csv')
COLS = ['date', 'commit', 'save', 'exam', 'arm', 'months', 'progress', 'people', 'culture', 'prosperity', 'peace',
        'favour', 'house_level', 'ruins', 'fire_watch', 'religion', 'school', 'theater', 'food_months', 'treasury',
        'requests', 'chars', 'picture']
run, save, exam, arm = sys.argv[1:5]; picture = sys.argv[5] if len(sys.argv) > 5 else ''
lines = [json.loads(l) for l in open(run) if l.startswith('{')]
years = [d for d in lines if 'year' in d and 'people' in d]; cards = [d for d in lines if 'card' in d]
y, c = years[-1], cards[-1]
turns = [d for d in lines if 'quarter' in d]
goals = [('people', 'goal_people'), ('culture', 'goal_culture'), ('prosperity', 'goal_prosperity'),
         ('peace', 'goal_peace'), ('favour', 'goal_favour')]
shares = [min(1.0, y[k] / y[g]) for k, g in goals if y.get(g)]
progress = 0 if y['people'] <= 0 or not shares else round(100 * sum(shares) / len(shares), 1)
months = next((d['final_month'] for d in lines if 'final_month' in d), 12 * max(d['year'] for d in years))
commit = subprocess.run(['git', '-C', HERE, 'rev-parse', '--short', 'HEAD'], capture_output=True, text=True).stdout.strip()
row = dict(date=datetime.date.today().isoformat(), commit=commit, save=save, exam=exam, arm=arm, months=months,
           progress=progress, people=y['people'], culture=y['culture'], prosperity=y['prosperity'], peace=y['peace'],
           favour=y['favour'], house_level=c['house_level'], ruins=y['ruins'], fire_watch=c['fire_watch'],
           religion=c['religion'], school=c['school'], theater=c['theater'], food_months=c['food_months'],
           treasury=y['treasury'], requests=sum(d.get('requests', 0) for d in turns), chars=sum(d.get('chars', 0) for d in turns),
           picture=picture)
new = not os.path.exists(CSV)
with open(CSV, 'a', newline='') as f:
    w = csv.DictWriter(f, COLS)
    if new:
        w.writeheader()
    w.writerow(row)
rows = [r for r in csv.DictReader(open(CSV)) if r['save'] == save and r['exam'] == exam]
show = ['date', 'commit', 'arm', 'months', 'progress', 'people', 'culture', 'prosperity', 'peace', 'favour',
        'house_level', 'ruins', 'religion', 'school']
print(' | '.join(show))
for r in rows:
    print(' | '.join(str(r[k]) for k in show))
