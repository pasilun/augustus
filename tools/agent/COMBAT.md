# How a player handles soldiers (study, 25 December)

For the combat session (PLAN.md 11.6z "(p)"). Three kinds of source, kept apart: **M** the game's manual (caesar3augustus.com/book/military), **P** players' tactics
(caesar3.heavengames.com/strategy/battletactics and /basictraining, forum threads 7874 and 5871; written for the original game), **C** read in our code.
Nothing here has been played on our bench yet. Augustus differs from the original in kinds of troops and numbers, so C wins over P.

## What the code rewards (C)

| Fact | So a good player |
| --- | --- |
| A soldier in a hand-to-hand fight ignores orders until his opponent is dead (`formation_legion_move_to`) | decides before contact; pulls back early or not at all |
| Legionaries standing in column, enemy in front: attack +4, defence +5; infantry +2, +3. Turned away: defence -4, -2 | halts in time, facing the enemy |
| Halted legionaries in column take 1 from any missile | puts them in front of archers and javelins |
| Hit from behind, by someone the victim isn't fighting: +4. Not for legionaries | sends horsemen or infantry round the back once the enemy is busy |
| At most 2 enemies fight one soldier | gets two on one: a wide line against a narrow group |
| Horsemen +4, infantry +2 when they charge, after 5 tiles of way | starts the charge from a distance, once |
| Javelins reach 10 tiles, archers 12, legionaries in a double line 6; they shoot only when standing | keeps throwers standing behind the line, moves them before they are reached |
| Speed: horsemen 3, javelins 2, infantry 1.5, archers 1.25, legionaries 1 | horsemen and javelins can escape everyone slower; legionaries never |
| Morale 20 or less: the legion runs to its fort. Each fallen man costs 4 to 16. Another group that breaks costs the rest 5, and gives the enemy 10 | takes a tired legion out before it breaks; breaks one enemy group first |
| Wounds heal only at rest in the fort | rotates legions if there is time |
| The game's own enemies turn on whoever shoots at them | baits them. **Our attackers don't while they have an order** (on the way to the senate with few defenders near, or raiding); without one they do |
| Orders are taken while the game is paused (read, not tried) | pauses, gives all orders, goes on |

## Defending (M, P)

1. On the warning: all legions out, early, far from the houses, on the enemy's way. Never sit in the forts, never send one legion at a time.
2. Choose the ground: a narrow way, or a wall or water on one side, so that they can't come from two sides.
3. The line: legionaries (else infantry) side by side in column, edges touching. Throwers behind. Horsemen aside, out of sight.
4. The throwers shoot while the enemy walks in, and step back before contact.
5. When the enemy hangs on the line, the horsemen ride round and hit from behind, or go for his throwers.
6. Work from one end: finish one group, then turn on the next one's side.
7. "Mop up" (each man hunts for himself) only when they are broken: it dissolves the formation.
8. Towers and gatehouses: fight within their reach, if there are any.

## Attacking (M, P)

1. Arrive together. Wait at the edge until all are there.
2. Lure the defenders apart: horsemen or javelins show themselves and draw one group off; the heavy ones beat the pieces.
3. Throwers shoot from the greatest reach, step back, shoot again ("draw fire"); fails against horsemen.
4. Bring the long side of the own line against the short side of theirs ("crossing the T").
5. Pin with the heavy ones, hit the side or back with the fast ones.
6. A raid: the fast ones to the store while the heavy ones hold the defenders. Not found in any guide; our own idea.
7. Go home before morale breaks.

**Common mistakes (P):** legions sent one by one; forts in the enemy's way; the line stretched so that groups lose touch; chasing too deep; throwers caught in hand-to-hand fights; too small an army.

## What our game does today (C)

- *His defence:* one line at a good place, columns, throwers behind, charges only a lone weaker group. Orders once a day. Missing: horsemen are placed in the line like infantry and never go round; throwers don't
  step back; no legion is taken out before it breaks; no work from one end.
- *His attack:* a group with few defenders near walks to the senate, raiders walk to the store; else it fights as the game's own attackers do, which walk, halt and regroup by a fixed rhythm. None of
  the seven points above is written for him.
- *The player abroad:* sends each group to a place. No choice of formation, no order home for one group.
- *Armies sent abroad* keep their own morale and training.

## What a governor may know (Patrik, 25 December: "that has to correspond to a spy of theirs succeeding in gathering that knowledge")

- Read in the code: how many men are at home and away stands only in the report of a spy who got through. The neighbours' talk says nobody knows; a caught spy brings nothing. A report shows its age.
- One leak: the warning that an army marches gives its exact number, to both sides, without a spy. From that one can work out what is left at home.
- In the test where he marched, the report of absent troops was written into the question by hand; no spy had brought it.
- In the long game no legion was ever away on either side (272 of 272): the autopilot has no code to send troops to Caesar. So there was nothing for a spy to find.

## What pays on our bench (11.6z p1, 25 December)

`tools/agent/battles.py`: 96 against 96 of the same kinds on open ground, 8 starts on each of two maps (V: infantry, Valentia; M: legionaries, Mediolanum). A figure is men
left more than the enemy, with the move against without it. "Shown" needs at least 5 men and 2.5 times the error of the mean.

**Every figure in this table is from older rules** (before p2 and p4, FORK.md). Since p4 a group abroad holds the place it was ordered to, as a legion does. Measured again with it, 4 starts a map, men left more than the enemy
are not worked out, only who won (legions/attackers/undecided, V and M):

| New rules (p4) | V | M |
| --- | --- | --- |
| both walk in | 2/1/1 | 1/0/3 |
| legions stand, attackers walk in | 2/0/2 | 4/0/0 |
| **attackers stand, legions walk in** | **0/4/0** | **0/2/2** |

So standing pays for both sides now. The rows below on attackers who stand (1, 2, 3, 4, "No attack here wins") no longer hold; the others have not been measured again.

| Move | Legions (V / M) | Attackers (V / M) |
| --- | --- | --- |
| **Equal armies, both walk in** | legions win 6 and 5 of 8, the rest undecided; never the attackers | |
| 1 Standing line against walking in | **+36 / +57, pays** | old rules: -14 / +7, no: they don't hold a line (in formation 0 to 3% of the fight) |
| 2 Throwers behind, against in the line | **+24 / +16 when the line stands, pays**; walking +5 / +1, not shown | -6 / -16, -3 / -12: not shown |
| 2 Throwers in front (4 starts) | -38 / -22, costs | -10 / -52, costs |
| 3 Throwers step back | -4 / +1, not shown: they were seldom reached | not shown: the order changed nothing |
| 4, 10 Horsemen round the back | line stands -3 / +3; line walks +3 / +6: not shown | walking in **+9** / -3: mixed. From a standing line it never came to it |
| 5 One end first | walking in **+15** / +20, against a standing enemy **+7** / +19: pays on V, M same way but too uneven | +2 / +7, -1 / -1: not shown |
| 6 Home before it breaks | standing: seldom came to it; walking +2 / -6: not shown | against a standing line **+14 / +7, saves men, wins nothing** |
| 7 Bait | -29 / -46, costs: the horsemen are missing from the line | **+17 / +27** against a line that leaves its place, see below |
| 8 Together, against one group at a time | **+10** / +5, pays on V | -31 / -4: together was not better |
| 8 Horsemen wait for the line, against own pace | -3 / -20, costs on M | -14 / -29, costs |
| 9 Charge from 13 tiles | against standing -35 / -57, costs; against walking in +1 / 0, no gain | +6 / -7, -8 / 0: no gain |

- **Bait, own pace and one at a time help the attackers for one reason (a guess from the figures):** the script's line goes after the enemy when nobody is near it, and then stands in formation for 13 to
  34% of the fight instead of 56 to 71%. A captain has to keep his line where it is.
- **No attack here wins, whatever the move** (at most 6 of 8 on one map, B/S). The reason is in the next point, not in the tactics.
- **After the new rule (p2: attackers who stand strike a neighbour, as at home):** legions still win every case but one, 4 starts each: 8 of 8 against walking in, horsemen round the back, one end first and
  bait. Only the attackers' own standing line on M gave them 1 win and 3 undecided. Both walking in: 6/0/2 and 5/0/3 as before. Horsemen round the back against plain walking in: +15 / +3 men.
- **The missing strike was not the cause,** as first written here. After the first blow attackers leave their place and chase, each man for himself, and then strike only on the other's tile (C); legions keep
  their place. That this is the reason is a guess: when attackers were allowed to strike in the chase too, they won 16 of 16.

## Flat field: 16 against 16 (11.6z p5, 25 December)

`battles.py formation kinds`; tables in FORK.md "11.6z p5". The bench had a fault until now: attackers who walk went the wrong way for a day at the start. The tables above still have it.

- **Kinds, counted:** legionaries > horsemen > infantry > archers > javelins, everyone in column and walking in. No circle; legionaries beat all (23 to 32 of 32).
- **Standing, counted (p6):** against walkers 115 won, 2 lost, 11 undecided of 128, column or line, home and abroad alike.
- **Stand-offs, counted:** p4 brought them (31 of 64 when attackers walk against a standing legion); since p6 an order onto the enemy stays there, 5 of 64.
- **Home does better than abroad with the same kinds,** most clearly infantry against infantry, 16 to 0. A rule, not a tactic; probably infantry's slower pace abroad (guess).

## Breaking a standing line: 32 against 32 (F3, 11.6z p6, 25 December)

`battles.py break`; the defenders only stand. The attack's wins of 32, home and abroad added; the rest lost, except * undecided:

| Defenders stand in | two legions in front | legion in front, horsemen behind | archers 5 days, then a legion |
| --- | --- | --- | --- |
| column | 0 | 0 | 0* |
| double line | 9 | 0 | **32** |

- **Archers break a line, nothing here breaks a column** (counted). Standing in column every missile does 1 damage (read in the code). So: against archers stand in column.
- **Horsemen in the back** cost a column more men (28 to 16 left at home) but never won.
