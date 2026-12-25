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
