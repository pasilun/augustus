# Playbook, page 1: a full city with money (Valentia)

From one game played by hand by the planner (Claude), 23 December: Valentia, start 15, ten years, same start as an autopilot game. **One city, one game.** The numbers are measured; what caused them
was not tested one decision at a time. Try a rule in another city before trusting it. `RULES.md` has the formulas.

## What was decided, and what happened

| Month | Decision, and what it was for | What was seen after |
| --- | --- | --- |
| 1 | A second town on empty land: two ring streets, 136 plots, all services placed with it. The city was full and the money unused | People 5,525 to 6,531 and quality 49.7 to 57.5 by month 10 |
| 1 | Granaries beside the farms, granaries in town set to "get". 22 farms delivered 170 of about 420 loads | Wheat in store from about 37 to 85 loads in ten months. Later the farm granaries stood full while the town's were empty: the long way between them still limits food |
| 14 | A second town, same plan, moved 45 tiles east | People 7,158 to 9,348 by month 32; unemployment up to 18%, because jobs came later than homes |
| 24 | 15,000 Dn of the governor's savings given to the city | Paid for the rest of the building. The treasury never went under 7,000 |
| 36 | Statues in place of some houses in the middle of the blocks | 80 plots fewer at first; average level 8.67 to 9.49 in a year |
| 49 | A warehouse in each new town, set to "get" pottery, oil, furniture and wine | Houses short of goods from 28 to 4 in seven months |
| 56 | More statues in the old town | **Backfired:** insulae became villas, which hold half as many. People 9,276 to 8,854, from 8% unemployed to too few workers |
| 62 | A third town further east | **Cut the main aqueduct** (below). People 8,854 to 5,322, quality 89 to 31, most of it within two months; 33 months to get back |

## Rules to try

1. **A full city with money needs more plots**, not better houses. Build a whole town at once: street ring, water, market, school, library, baths, theater, amphitheater, temples, doctor, barber, prefecture, engineer.
2. **Food, jobs and homes grow together.** Before a new town, check that the food can be *carried* there, not only grown.
3. **Storage goes at both ends**: beside the farms, and beside the houses, set to "get". Goods lying in a far warehouse don't reach the markets.
4. **Leave gaps for statues in a block of houses** more than two deep; the middle is bare otherwise.
5. **Stop at grand insula** when workers are short: 84 people in a grand insula, 40 in a small villa.
6. **Before clearing or building over land, find the aqueducts.** After it, look at the water one month later. An aqueduct joins a reservoir only at the middle of a side.
   Since 11.6s the game tries such an order a month ahead and refuses it if it costs people; slower harm still gets through.
7. **Never play more than two months without looking**, and stop when people fall by 3%.
8. When workers run out, close what makes nothing (workshops without raw material, spare academies) first.

## What the tools lack

- The map shows an aqueduct as "b", like any building, though its legend promises "a". `clear_land` took the aqueduct with the trees and said only "done".
- Roadblocks can't be placed. `building` and `storage` don't know a new building until a month has passed.
- The autopilot orders two wharves at (54,43) and (56,43) every month and is refused every time.

## Added from the directed game (11.6t, same city and start)

- Check that a road leads from new farms to the town before building them: farms on the plateau at x 55 never delivered, and about 50 houses stayed unfed.
- Give a large clearing as ONE order. Split in five, each part passed the try-first check and together they cost 8% of the people.
- Quality stopped rising after month 47. Later decisions cost tokens and gave nothing.
