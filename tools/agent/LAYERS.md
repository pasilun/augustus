# The four parts: why each exists, what it does, how we test it

27 December 2026. Replaces the first version with seven layers (in git, `557520a1c`): Patrik asked "Do we need all layers?", and four are enough.
**Built** means it exists today. **To do** waits for Patrik's yes on this document. Marks without a source are proposals.

| Part | Purpose | Decides | Who | Was |
| --- | --- | --- | --- | --- |
| **Game** | the world, its screens and its orders | nothing for anyone | Caesar III | layers 1, 2 |
| **Steward** | keeps the city working, builds what he is asked for | how and where | code | 3, 4 |
| **Governor** | governs his city and deals with the player | what and why | a model | 5, 6 |
| **Captain** | leads the soldiers once a battle starts | every few days of a battle | code, or a model | 7 |

**The rule that divides them:** the governor decides *what*, the steward decides *how and where*, the game decides *what happens*.
Every job has one owner. When something goes wrong we mend its owner and don't add a rule to another part.

**No cheating** (Patrik, 27 December: "Testing and understanding of code is allowed - but no traditional cheating like using cheat codes"). It holds for every part and every test:
- *Allowed:* trying a course or an order on a copy of his own city; knowing how the game works, from the manual or its code.
- *Not allowed:* cheat codes; money, goods, people or soldiers from nowhere; changing a save or the rules in his favour; orders a player can't give; seeing the player's orders or hidden state, also through a copy.

## Test cities: Valentia at eight stages

Patrik, 27 December: "think about some good test fixtures - cities of different developments (maybe start with Valentia only but at different stages)". Stages 1 to 6 are his own saves from 19 and 20 December
(43 of Valentia in `test/fork-saves`), 7 and 8 come from replayed test games. They lie in `~/.local/share/c3-gov/fixtures/valentia` with their checksums, and are only ever copied.

Measured: today's steward alone for three years (35 months), no asks, one run each, all eight in 21 seconds (`~/.local/share/c3-runs/stages.sh NAME`).

| Stage | Good for testing | People | Quality | Idle buildings | Patrik's own city about three years on |
| --- | --- | --- | --- | --- | --- |
| 1 Start, Nov 70 BC | first homes, food, water | 390 > 977 | 0.9 > 3.3 | 1 > 7 | about 1,270 people, quality 7 |
| 2 Village, Sep 67 | first exports, little money | 1,240 > 1,269 | 6.5 > 7.0 | 3 > 12 | 2,432, 20 |
| 3 Small town, Jun 64 | second quarter, better houses | 2,432 > 2,865 | 20.0 > 25.7 | 1 > 4 | about 3,050, 21 |
| 4 Town, Sep 60 | trade by sea, first far quarter | 3,118 > 3,910 | 24.0 > 35.5 | 2 > 4 | no save near that date |
| 5 City, Nov 56 | many people without work soon | 4,118 > 4,889 | 32.7 > 41.6 | 1 > 4 | 5,456, 48 |
| 6 Grown, Dec 53 | the usual test city | 5,451 > 5,509 | 48.3 > 54.3 | 2 > 6 | his last save |
| 7 Large (best Sonnet game) | keeping much running | 9,259 > 9,369 | 85.0 > 85.0 | 20 > 28 | - |
| 8 Collapsed (Haiku game) | rescue | 3,629 > 2,246 | 7.2 > 4.5 | 67 > 223 | - |

What it shows: he keeps a working city alive, grows one slowly from about 2,400 people on, hardly moves a village, and lets a collapsed city sink further. Patrik's figures are a yardstick, not a like-for-like
race: he was building for his mission, and the steward had no asks. The usual five-year run from stage 6 (saved again 15 months later, as in the Sonnet games) ends at quality 53.2 with 6 idle buildings.
Other cities come later: Tarsus, Lugdunum and Mediolanum have as many saves.

**Use:** a change to the steward runs at all eight stages. It is kept if no stage gets clearly worse. Rescue has its own mark: people and quality must rise again within three years.

---

## 1. The game

**Why it exists.** It is the one truth, and the same for both sides. If a program could do more than a player, beating it would mean nothing; if it could do less, it would be no opponent.

**Its job**
- Shows a program every screen a player has, as text or as a picture.
- Takes the orders a player can give with the mouse, and refuses the others with a reason.
- Plays an order on a copy first when asked (a dry run).

**Not its job:** choosing, helping, or inventing events.

**To do**
1. A plot it offers must be a plot it accepts (warehouses are offered, then refused without a reason).
2. The text map shows stairs as stairs; today they look like buildings.
3. Sales of each good for last year, not only this year's counter, which reads 0 every January.

**How we test it**

| Test | Mark | Takes | Exists |
| --- | --- | --- | --- |
| Unit tests, `fork_tests` and `bench.py unit` | all pass | seconds | yes |
| *Offered means accepted:* every plot offered for ten kinds of building in the bench cities, by dry run | 100% accepted | about a minute (guess) | no |
| `stress.py`: six games at once, 20,000 calls each | no wrong answer | when `agent.c` or `loop.c3` changes | yes |
| Self-test `--quick` | passes | seconds | yes |

---

## 2. The steward

**Why he exists.** A city needs hundreds of small decisions a year. A model would be too slow and use too much of the player's Claude limit, it is poor at exact work on the map, and fires don't wait for a yearly decision.

**Why one steward and not a caretaker and a builder.** Putting back a burnt workshop and building a new one are the same work: find a good spot, see that there are workers, see that it runs. Two pieces of code that both place buildings is what we have today, and they undo each other.

**His job**
- *Keeps:* repairs, fire, water, workers, gods, Caesar's requests, food in store.
- *Builds:* what he is asked for as a result ("40 loads of oil", "homes for 1,500 people", "a doctor for every house"). He works out the whole chain, the places and the cost.
- *Looks after:* a month later he checks what he built. What stands idle is mended once, otherwise pulled down.
- *Answers honestly* in one line: done, or what stopped him.

**Not his job:** making the city grow on his own, choosing its direction, changing the tax he was given.

**Three principles instead of some 30 rules**
1. *One way to find a place.* A building knows what it takes in and whom it serves. The spot with the shortest walks between them wins; roads and stairs count.
2. *Nothing without workers.* In force today; its absence made three of four Haiku cities collapse.
3. *Look after a month.* Catches mistakes we haven't thought of.

**What we know today:** 13 to 21 idle buildings in each of the four five-year Sonnet cities; workshops 80 tiles from their farms; new towns only on Valentia's map, drawn by hand.

**To do**
1. The one way to find a place, used by all five hands.
2. The check after a month.
3. Take growing out of the monthly rules: farms, workshops, culture, forums, homes, districts, tax. Then switch the remaining rules off one at a time and drop those nobody misses.
4. Asks as results instead of sums of money.
5. A new town on any map.
6. Move him from the test folder into the repo.

**How we test him.** No model is needed, so these cost nothing and give the same answer every time.

| Test | Question | Mark | Takes | Exists |
| --- | --- | --- | --- | --- |
| A. *Placing:* 20 asks in each bench city, then two months | does what he builds work? | 95% have a road, workers, and supply or houses in reach | a minute or less (guess) | no |
| B. *Honesty:* asks that can't be done (no workers, no land, no money) | does he say so? | every one refused with the right reason, nothing built | seconds | no |
| C. *Keeping:* three years with no asks, Valentia at eight stages | does he keep a city alive? | no collapse; quality at the end at least as at the start; under 5 idle buildings; the collapsed city rises again | 21 seconds | yes |
| D. *Replay:* the four Sonnet courses again | is the city better for the same wishes? | under 5 idle; quality no worse in any; more sold abroad in total | about a minute | yes |
| E. *Which rules matter:* C with one rule off at a time | what can go? | a rule stays only if a city gets clearly worse without it | a few minutes | no |

Today's steward, measured 27 December: **C** at eight stages, see "Test cities". **D:** the four Sonnet courses gave the same quality as in the games (78.6, 73.9, 85.0, 76.8) with 13, 21, 20 and 17 idle buildings,
and 5,680, 6,171, 5,897 and 5,181 Dn sold in year five. A is not built yet.

---

## 3. The governor

**Why he exists.** He is the reason to play better: a rival with a real city who can be threatened, squeezed, fooled and beaten.

**Why one mind for city and war.** When the player threatens him, the same person must feel the threat and move money from trade to soldiers. Two minds would have to tell each other. They were two only because we tested city building alone.

**Why he is called governor** (Patrik). The player is one too: same job, same screens, same rules. In the code he is still `opponent` (`opponent.py`, `opponent.sh`, the setting).

**His job**
- *Each January:* looks at his city and decides the year: a few asks to the steward, tax and wages.
- *Each quarter, and at once when something happens:* one move against the player, or none: trade, a spy, legions, a raid.
- *When a figure looks wrong:* looks for himself, at a few screens and pictures a year.
- *Remembers:* a short notebook in his own words.

**Not his job:** choosing building places, daily upkeep, leading soldiers in a fight.

**Limits**
- He knows only what a player in his place would know. That the player's troops are away he learns from a spy who got through.
- No money from savings or gifts; trade before big building.
- **One page and one table.** Detail rules made earlier versions narrow-minded. What he needs to know more, he looks up.
- Haiku unless another is chosen, on the player's own account.

**What we know today:** four Sonnet games of five years without a collapse, both with trials met every mark. Asked to find a fault of the steward's, one of two did. Threatened by letter, four of four built a second fort and none of eight others did (11.6v, a different setup). Haiku hasn't played with the staffing rule.

**To do**
1. One page, one table and one notebook for city and war together; the yearly course replaces his old January plan.
2. Asks as results, once the steward takes them.
3. A few looks and pictures a year.
4. A short profile that gives him a character.
5. Trying courses on a copy of his own city before he chooses (allowed by Patrik; both Sonnet games with it met every mark).

**How we test him.** Smallest first; the next only when the one before holds.

| Test | Question | Mark | Size | Exists |
| --- | --- | --- | --- | --- |
| A. *City:* five years, no war | can he govern? | quality 75 in Valentia, under 10% without work, no loss in the last year; no collapse in any game | 2 games, 80,000 to 90,000 tokens and 1.5 to 6 minutes each | yes |
| B. *Second city:* the same elsewhere | or is it only Valentia? | better than the same city with no asks | 2 games | needs a town on any map |
| C. *Fault:* a planted fault, told only that a figure is wrong | does he find causes? | 3 of 4 | 4 games of two years, about 120,000 tokens each | yes, 1 of 2 so far |
| D. *Influence:* one saved moment, with a threat, with a blockade, with nothing | does what the player does change him? | clear turn in 3 of 4 when threatened, at most 1 of 4 when not | 12 single decisions | the threat part was run once |
| E. *Both at once:* A again, with moves against him | does the war make him forget his city? | no collapse, quality at least 80% of A | 2 games | no |
| F. *Patrik plays* an evening | is he fun? | he changed his plans because of the governor at least twice; the moves felt aimed at him; he wants to go on | an evening | `opponent.sh`, with the old January plan |

Taxes at a fixed rate are the main figure, quality the check. Haiku first in A; Sonnet or Opus only with Patrik's yes.

---

## 4. The captain

**Why he exists.** A battle needs orders every few days; the governor thinks once a quarter. Code leads for free, and a model can lead when the player wants a harder or less predictable fight.

**His job:** line up, choose targets, answer the player's moves, know when to give up.

**Not his job:** whether to march. That is the governor's.

**Limits**
- Only orders a player can give, and only what a player can see. Neither side sees the other's orders.
- No bonus. No rule of battle changes until Patrik has read the field tests and chosen.
- Good but possible to fool: the fun was hunting his bowmen with horsemen and luring his horsemen into infantry.

**What we know today:** the model leads only on the open field (`battle.sh 2 llm`); Patrik won easily, and called it fun. Between the cities code leads.

**To do**
1. Let a model lead in the war between the cities, as a choice.
2. Decide which of the two built reactions stay: answering when shot at, and pulling back a breaking group (the second showed no gain).
3. *Perhaps:* he remembers earlier battles.

**How we test him**

| Test | Question | Mark | Takes | Exists |
| --- | --- | --- | --- | --- |
| A. *Bench:* `battles.py`, equal armies, both ways | does a move pay? | wins 7 or 8 of 8 starts | seconds to a minute, free | yes |
| B. *Tricks:* a bait, and archers left alone, played by script | can he be fooled, but not always? | each trick works at least 2 and at most 6 of 8 | about a minute, free with code | the scripts in part |
| C. *Same rules:* the same battle with sides changed | is it fair? | neither side above 7 of 10 | about a minute | yes |
| D. *Patrik plays* one battle in each city | is it fun? | he can say why he won or lost; the captain did one thing he would have done himself | 20 minutes | yes |

---

## All four together

| Test | Question | When |
| --- | --- | --- |
| *One war:* from a saved moment, until the men are home | do the parts hand over to each other? | when steward and governor each pass A; about 2 minutes, about $0.60 at list price |
| *Long game:* `duel.py`, twelve years, model against model | does it hold for years? | once at the end, only with Patrik's yes: 21 minutes, about $7 at list price |
| *Patrik plays* | the only test that counts | end of every step |

**Rules for every test:** one question each, one change at a time, the same start, a comparison with "nothing done", the smallest run that answers. Pictures when it ends. What one run shows is called a hint. Two misses in a row: stop and rethink.

## Order of work

1. **Steward:** measure today's (A, C, D), then the one way to find a place and the check after a month. Everything above him stands on this.
2. **Steward:** take growing out of the monthly rules; asks as results.
3. **Governor:** one mind with the new steward (A, C, D), Haiku first.
4. **Steward and governor:** a town on any map, then a second city (B).
5. **Captain:** a model in the war between the cities, as a choice.
6. **Patrik plays** a whole evening.
