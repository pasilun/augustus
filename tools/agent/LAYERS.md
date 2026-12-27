# The layers: who decides what, and why each one exists

Read from the code on 27 December 2026. Each layer decides less often and more broadly than the one below it. "Today" is what is built;
the last section is a proposal that waits for Patrik.

| Layer | Purpose in one line | Decides | Who |
| --- | --- | --- | --- |
| 7. Battle | wins the fight once the armies meet | every few days of a battle | code, or a model |
| 6. Opponent | gives the player somebody to beat | every quarter, and when something happens | a model |
| 5. Governor | chooses where the city is going | once a year | a model |
| 4. Builder | turns a wish into buildings in good places | when asked, within the year | code |
| 3. Caretaker | keeps what exists working | every month and quarter | code |
| 2. Eyes and hands | lets a program see and do what a player can | never | code in the game |
| 1. The game | the world and its rules | all the time | Caesar III |

"Steward" has meant layers 3 and 4 together.

## 1. The game

- **Purpose:** the one truth. It decides every effect; nobody above may bend it.
- **Does:** workers, carts, walkers, houses, prices, gods, battles.
- **Good to know:** a cart takes its load to the nearest workshop with room, however far; walkers and carts may use the stairs in the cliffs.

## 2. Eyes and hands

- **Purpose:** the same screens and the same mouse as a player, as text, so that no program cheats and none has to click.
- **Does:** `look` (advisors, map, a building, a chain of goods, trade routes), `act` (build, roads, trade, tax and so on), `check` (a dry run on a copy), snapshots.
- **Does not:** choose anything. It refuses what a player could not do and says why.
- **Where:** `src/fork/agent.c`, `screens.c`, `controls.c`.
- **Known faults:** `sites` offers warehouse plots that are then refused without a reason; stairs look like buildings on the text map.

## 3. Caretaker

- **Purpose:** hundreds of small duties a year that can't wait for a yearly decision and are not worth a model's time.
- **Does each month:** Caesar's requests, who gets workers first, gods, putting back what fell, attacks.
- **Does each quarter:** water, health, crime, food, trade settings, wages; tax once a year.
- **Also does today, though it is not care:** new farms, workshops, services, culture, forums, homes and whole districts. This is left from the time when it had to play the game alone.
- **How:** about 30 rules (`hands.py`) each propose something; one judge (`arbiter.py`) spends money and workers on them, survival first, and builds little in a loss year. 15 settings (`policy.py`).
- **Where:** `tools/agent/ap/`, about 2,200 lines.

## 4. Builder

- **Purpose:** exact work on the map, which models do badly: the right plot, the road to it, workers for it.
- **Does:** five hands, one each for homes, work, food, houses and safety. Each gets a sum of money for the year and picks buildings and places.
- **Rule in force:** nothing is built that the city has no workers for.
- **Where:** only in the test setup, outside the repo (`c3-runs/course-base/steward.py`, `skills.py`, two towns drawn by hand for Valentia).
- **Known faults:** workshops far from their farms, services with no house in reach, no way up the stairs, no new town on any other map.

## 5. Governor

- **Purpose:** judgement: what limits the city now, what will limit it next, what to aim for.
- **Sees:** one page on how a city works and one table of the whole city, taxes first.
- **Decides:** the yearly course: money for each of the five hands, tax and wages.
- **Tried beside it:** testing courses on a copy first (all marks met in both Sonnet games); looking at screens and pictures and giving direct orders (one of two found the steward's fault).
- **Where:** only in the test setup (`gov`, `PAGE.md`).

## 6. Opponent

- **Purpose:** the reason to play better: a rival with a real city who trades, spies, marches and can be beaten.
- **Decides each quarter, and at once after an army is seen, a battle, a caught spy, or lost trade:** one move against the player, or none.
- **Decides each January:** an aim for his own city, five settings for the caretaker and up to 12 building orders. He sees screens as text, no map.
- **The player** meets him through letters, trade, spies and battles, and never sees his orders.
- **Where:** `tools/agent/opponent.py`, `opponent_mind.py`, `tools/play/opponent.sh`. Runs on the player's own Claude account, Haiku unless another is chosen.
- **Not joined yet:** his January plan is an older way to govern than layer 5.

## 7. Battle

- **Purpose:** a fight worth leading: he can be fooled, but not for free.
- **When his city and the player's meet:** code leads his soldiers, in attack (`attack.c`) and in defence (`defence.c`, `react.c`).
- **On the open field (`battle.sh 2 llm`):** a model leads red. It sees the picture only, looks again every few days of battle, at most 14 times, and gives each group an order.
- **Not joined yet:** the model doesn't lead battles in the war between the cities.

## Where two layers do the same job today

| Job | Done by | What goes wrong |
| --- | --- | --- |
| Tax | governor sets it, caretaker changes it in the autumn | the table shows 9% when 8% was ordered |
| Farms and workshops | caretaker and builder | the caretaker is the likely cause of far workshops coming back after Sonnet had moved them (not confirmed) |
| Services for houses | caretaker and builder | 13 to 21 buildings a city stand idle after five years; which of the two built them was not counted |
| Finding a plot | at least three ways: the nearest from a list, a road search, the game's own "in reach"; and towns drawn by hand | each has its own mistakes |
| Governing a city | layer 5's yearly course and layer 6's January plan | what the tests improve doesn't reach the opponent |

## Proposal, waits for Patrik

One owner for each job:

- **Caretaker:** only keeps what exists working. It no longer grows the city.
- **Builder:** the only one that places new buildings, with one way to find a plot: the shortest walks between what a building needs and whom it serves. It checks after a month and mends or removes what stands idle.
- **Governor:** the only one who decides direction and tax. Asks for results ("40 loads of oil", "homes for 1,500") and may look for itself.
- **Opponent:** uses the same governor for his own city and adds the war.
- **What it costs:** a city without a governor is kept alive but doesn't grow.
