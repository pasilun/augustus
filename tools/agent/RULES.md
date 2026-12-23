# RULES.md: how the city's balances are calculated

For calculating, not for playing. Read from the game's code on 23 December (item 11.6r a). Paths are under `src/`.

- **[formula]**: calculated from city figures. **[delay]**: a formula that works slowly. **[streets]**: depends on where walkers and carts go,
  so only an estimate. **[chance]**: drawn at random.
- Integers are cut, not rounded: `x% of v = x*v/100` (core/calc.c:22-35). "Calculated" marks arithmetic of mine on top of the code.
- "The manual" is the Augustus 4.0 user guide, used for intent. Where it disagrees, the code is what runs.

## 0. Clock and settings

- 50 ticks a day, 16 days a month, 12 months a year (game/time.h:13-15). 192 days a year.
- Order in a day: game/tick.c:159-201. In a month: health, random events, finance, food (tick.c:84-132). Yearly: tick.c:69-82.
- Our games: difficulty **Normal**, gods on. Read from the last bytes of `c3.inf` in the order of game/settings.c:113-114.
- Normal means money 150%, mood base 70, levies 50%, neutral tax 8% (game/difficulty.c:19-23, line 21).
- Our config (`augustus.ini`): global_labour 1, jealous_gods 0, retire_at_60 0, fixed_workers 0, all_houses_merge 0,
  advanced_tax_wage_sentiment_contribution 0, market_range 1, patrician_devolution_fix 1, monuments_boost_culture_rating 0.

## 1. Workers

- **Available** [formula, daily] = 60% of the people aged 20-49, times the share of people in houses up to grand insula
  (city/labor.c:227-229, city/population.c:243-251). Villas and palaces give no workers. `retire_at_60` would add ages 50-59.
  With `fixed_workers` it would instead be 45% of the plebeians (labor.c:17, 222-225).
- **Needed** [formula, daily] = the sum of the model workers (table in section 11) of all buildings in use that have found labour
  (labor.c:283-298, 245-273).
- **Finding labour** [formula with global_labour]: a road connection to Rome is enough; homes nearby don't matter (building/figure.c:69-77,
  92-100). It wears off one a day without a road (building/house_service.c:64-76).
- **Unemployment %** = unemployed / available (labor.c:367-369). The "workers needed" figure is only the shortage (labor.c:362-365).
- **Shortage** [formula]: priority categories are filled first (318-330). The rest share by weight: engineers 3, prefects 3, food 4, industry 2,
  military 2, water, entertainment, health/education, governance/religion 1 each (135-145, 331-359). Inside a category all get a share;
  with water, some fountains get nobody and go dry (423-468).
- **Fewer staff** [delay]: output of farms and workshops falls in proportion (section 4). Ordinary service walkers wait 3 days at 100%, 7 at 75%, 15 at
  50%, 29 at 25%, 44 under that, never at 0 (building/figure.c:125-141). Prefects 0, 1, 3, 7, 15 days (figure.c:392-401), markets 2, 5, 10,
  20, 30 (figure.c:909-918).

## 2. Moving in and out

- **Direction** [formula, daily] follows city mood (city/migration.c:13-27) and nothing else but room, war and a tutorial cap (32-42).

| City mood | over 70 | 61-70 | 50-60 | 41-49 | 31-40 | 21-30 | 20 or less |
| --- | --- | --- | --- | --- | --- | --- | --- |
| People a day | +12 | +9 | +6 | 0 | -1 | -3 | -6 |
| Most a month (calculated, x16) | 192 | 144 | 96 | 0 | -16 | -48 | -96 |

- From the batch of 12 in migration.c:43-63. The other direction starts after 2 days' pause; nobody leaves a city of 100 or fewer.
- **Room** = capacity - people, over houses connected to Rome (building/house_population.c:72-95). Capacity = people per tile x 4 in a merged house (56-70).
- **Arrival** [streets]: groups of 4, one group per house at a time, first to houses with room for 8 or more, lowest level first; not to plagued houses
  (house_population.c:97-143). They walk from the map's entry, so the delay is the length of the road.
- **Leaving** [formula]: from the lowest levels upwards, only houses below large insula (145-171).
- **Overcrowded** [formula, daily]: when a house falls a level, the people over its new capacity must go (231-248).
- No road within 2 tiles: people are out after more than 4 days; a road that doesn't reach Rome: the house is gone after 8 (building/maintenance.c:253-283).

## 3. Ages, births and deaths

- **Newcomers' ages** [chance]: 0-63 evenly; over 50 becomes 30 younger; under 10 and odd becomes 20 older (city/population.c:92-105).
  Calculated: 75% land in 20-49, so **45% of newcomers become workers**. Leavers are drawn by age, 0-63 evenly and not by head (115-152): only
  about 47% are 20-49, and nobody over 63 leaves. People put out of a falling home are taken out and, if they find another, get a new age.
- **Once a year** everybody ages one year, then deaths, then births (population.c:336-354, 381-391, 445-452).
- **Births** [formula] % of the age group a year: 10-19 3, 20-29 16, 30-39 9, 40-49 2 (population.c:12-14). Only into homes with room
  (house_population.c:13-34): a full city has no births.
- **Deaths** [formula] % a year by age group and city health / 10 (population.c:16-28):

| Health | 0-9 | 10-19 | 20-29 | 30-39 | 40-49 | 50-59 | 60-69 | 70-79 | 80-89 | 90+ |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | 20 | 10 | 5 | 10 | 20 | 30 | 50 | 85 | 100 | 100 |
| 20 | 10 | 6 | 2 | 6 | 12 | 20 | 30 | 55 | 80 | 90 |
| 40 | 3 | 2 | 0 | 2 | 6 | 12 | 20 | 30 | 50 | 70 |
| 60 | 1 | 0 | 0 | 0 | 2 | 6 | 12 | 20 | 30 | 50 |
| 80 | 0 | 0 | 0 | 0 | 0 | 2 | 6 | 10 | 15 | 30 |
| 100 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 2 | 5 | 10 |

- Better health means more old people, who eat, pay tax and don't work. **"A full city ages, so its workers fall" did not hold in the games** (45 games, ten years):
  homes fall and rise all the time, 0.6-2% of the people in the better homes are replaced a month (fitted), mostly by people of 20-49, and a full city has few children.
  The share aged 20-49 rose in four cities (Lugdunum 68 to 74%). Only Valentia, which replaces fewest, aged: 50+ from 6 to 12-13%, workers 0 to -3%, and 5-7% short.

## 4. Food

- **Eaten** [formula, monthly] = half a unit a person, split over the kinds in the house (city/resource.c:537-592). Tents eat nothing (569).
- **Food months** as shown = food in granaries (road, at least half staff) / (half of ALL people, tents too) (resource.c:468-514). Food in houses, markets
  and warehouses isn't counted. So the figure is too low in a city with tents, and says nothing of whether food reaches homes.
- **Production** a month at full staff, in units; 100 units = 1 load (game/resource.c:65-87, game/resource.h:72):

| Goods | Units | Feeds (calculated) |
| --- | --- | --- |
| Wheat | 160, northern climate 80 (resource.c:332-339) | 320, or 160 people |
| Vegetables, fruit, meat | 80 | 160 people |
| Fish (a wharf with a boat) | 100 | 200 people |
| Clay, timber, olives, vines, iron | 80 | two workshops |
| Stone / marble / gold / sand | 80 / 40 / 20 / 120 | |
| Pottery, furniture, oil, wine, weapons | 40 | 20 merged houses |

- **Progress** [formula] grows with the workers present, twice a day (building/industry.c:72-76, 289-305). Half staff, half output.
- **Getting it there** [streets]: a full farm or workshop waits for its cart, and the cart for a store that takes the goods. A granary or
  warehouse holds 32 loads (building/granary.h:8, warehouse.h:8).
- **Market** [streets]: its buyer looks within 40 tiles (building/market.h:6); its seller fills homes within 2 tiles of the walk: food up to 4 a head of the
  house's highest population (figure/service.c:369-401), other goods up to 8 (404-426).
- **Household goods** [formula]: a house whose level needs a good uses 1 a month, a merged or larger one 2 (building/house_evolution.c:553-560, 597-600).
  Workshops use 100 raw to make 100 (game/resource.c:92-102).

## 5. Money

- **Tax** [formula, monthly] = (sum of people x m) / 2 x rate%, over houses a collector passed (city/finance.c:281-334); m = the level's multiplier
  (section 9) x 1.5, cut: 1->1, 2->3, 3->4, 4->6, 9->13, 10->15, 11->16, 12->18, 15->22, 16->24.
  Calculated: **Dn a person and year = 0.06 x m x rate**. At 8%: tents to shacks 0.48, hovels to casae 1.44, insulae 1.92, grand insula 2.88, small villa 6.24.
- **Collector** [streets]: a pass counts for 50 days (figure/service.c:318-327, building/house_service.c:53-62). Rate 0-25 (finance.c:125).
- **Wages** [formula, monthly] = wage x employed / 10 / 12 (finance.c:345-348). Calculated: **a worker costs wage / 10 Dn a year**, so 3 at 30.
  The unemployed cost nothing in money.
- **Interest** [formula, monthly] = 10% a year of the debt (finance.c:353-357).
- **Upkeep (levies)** [formula, monthly] = amount x 50% at Normal (building/building.c:1028-1060, finance.c:28-59). Before halving (finance.h:9-20): small temple,
  oracle, nymphaeum 4; large temple, fort, lighthouse, caravanserai 8; tower, mausoleum 2; colosseum 36; grand temple 44; pantheon 48; hippodrome 72; highway 1
  per 4 tiles. Everything else, statues, gardens, schools, baths, theaters, has no upkeep but its workers.
- **Governor's salary** [formula, monthly], % of Caesar's by rank (city/emperor.c:17, 289-291), stopped at a debt of 5000 (finance.c:362-369, 110).
- **Tribute** [formula, January, on last year] (finance.c:505-567):
  - empty treasury: not paid, favour falls 3, then 5, then 8 (city/ratings.c:574-581);
  - a loss year: 0 up to 1000 people, 100 up to 2000, else 200;
  - a profit year: 25% of the profit, at least 50 / 150 / 225 / 300 / 400 / 500 at up to 500 / over 500 / 1000 / 2000 / 3000 / 5000 people.
  - Building costs count as expenses, so money spent on building in a profit year lowers tribute by a quarter of it.
- **Trade** [streets], price a load, we pay / we get (game/resource.c:65-85): wheat 28/22, vegetables and fruit 38/30, meat and fish 44/36, clay 40/30, timber 50/35,
  olives 42/34, vines 44/36, iron 60/40, marble 200/140, stone 40/30, sand 30/24, gold 350/250, pottery and oil 180/140, furniture 200/150, wine 215/160,
  weapons 250/180, bricks 200/150. Events in a scenario can change them.
  - A route has a yearly quota per good (empire/trade_route.c:271-275). A caravan takes 8 loads, a ship 12 (figuretype/trader.c:1004-1006, 1041-1043), at most 3
    traders a city out at a time, a new try every 4 days by land, 30 by sea (empire/city.c:426-454, 33-35).
  - Calculated: a full workshop makes 4.8 loads a year; pottery 672 Dn, weapons 864. With half a raw producer it employs 15, so 45 Dn in wages at 30.
- **Rome's wages** [chance]: 3 of 128 a month for a rise, 3 of 128 for a cut, more than 12 months apart, by 1-4 Dn, within the scenario's limits and only if the scenario
  has them on (scenario/random_event.c:29-62, 171-182; city/labor.c:188-210). New cities start at 30 (city/data.c:20).
- **Festivals** cost people/20+10, people/10+20 or people/5+40 with wine people/500+1 (city/festival.c:240-243).
- **Theft** [chance]: a robber who gets through takes 1/40 of the treasury, about 400 at most (figuretype/crime.c:105-120).

## 6. Mood

- Each house has its own mood. City mood = mean weighted by people (city/sentiment.c:663-664).
- **Speed** [delay]: on day 0 and day 8, at most 2 towards the target each time (game/tick.c:139-141, sentiment.c:504-512). **At most 4 a month.**
  The manual says 2 a month.
- **Target** [formula] (sentiment.c:446-486), kept in 0-100:

| Term | Points at Normal | Source, sentiment.c |
| --- | --- | --- |
| Base | 70 | 452 |
| Tax, houses a collector passes | (8 - rate) x 4: 0% +32, 7% +4, 10% -8, 13% -20; villas up 80% of it | 276-307, 453-459 |
| Tax, other houses | +16, whatever the rate | 392, 460-462 |
| Wages, up to grand insula | +2 a Dn over Rome's, -3 a Dn under | 262, 464-465 |
| Unemployment, up to grand insula | -1 for each % over 5 | 267-274, 466 |
| Level against the city's average | above: +1 a level. Below: -9 a level for tents, -6 small shack to small casa, -3 large casa to grand insula, 0 villas | 21-29, 342-349, 432-444, 469-477 |
| Surroundings | (desirability - 50) / 2, never under 0, at most level + 1 | 351-355, 373-376 |
| Entertainment | +1 a point over what the level needs, at most 24 | 479-483 |
| Food kinds | +12 for each kind over the need, at most 24; not for tents | 479-483 |
| Festival | +6 / 9 / 18; a second in 12 months +2 / 3 / 9; shrinks 16% a month | city/festival.c:168-184, sentiment.c:197-201 |

- The average level weighs people x1, x10 from large casa, x20 villas, x30 palaces (311-340): a few good homes make the tents far unhappier.
- The manual gives x3/x2/x1 a level below the average (the code gives 9/6/3) and half a point per point of surroundings, without the 50 that is taken off.
- **Crime** [chance, daily]: only if some house is under 50, and then by city mood: chance (108 - city mood) / 128 (calculated from random 0-127), 10 days
  apart. Under 50 protest, 45 robbers, 30 looters, 15 riot if 5% of the people are under 25 (figuretype/crime.c:219-280).

## 7. Health and sickness

- **A house's target** [formula] (city/health.c:303-343) = min(level, 10) + clinic 30, hospital 40, both 50 + bath 15 + barber 10 + fountain or latrines 10
  + mausolea up to 10 + 10 a food kind. At most 100; at most 40 if the level needs food and has none.
  The manual has bath 20, food 15 and no water.
- **City health** moves 2 a month to the mean weighted by people (health.c:426-438). Under 200 people it stands at 50 (388-392).
- **Sickness** [chance to start]: an infected cart or trader passes it on (figure/service.c:42-60, 195-200), or marsh within 3 tiles gives 5 a month (health.c:370-383).
- **Growth** [formula, monthly] = 10 - 2 x (health/10) + min(10, people/1000), less for hospital cover (255-282, 396). At 100: the house is destroyed if city
  health is under 40; else (100 - health)% of its people die and it is plagued (120-174). Stores and docks are plagued too, at 100 (167; manual: 200).
- **Epidemic** [chance, monthly]: when city health is under 40, chance (40 - health + 1) / 64; 7-10% of the people fall ill, less hospital staff; homes
  without a clinic first (187-253).
- **Bad water** [chance, if the scenario has it on]: 2 of 128 a month, over 200 people: health -40 if over 80, -30 if over 60, else -20
  (scenario/random_event.c:92-111).

## 8. Gods

- **A god's target** [formula] = coverage% + 12 - months since the last festival for it, at most 40 (city/gods.c:302-350).
  The one with most temples goes to 100 (or +50 from under 50); the one with fewest gets -25; no change on a tie (352-363).
  Small cities have a floor: 50/40/30/20/10 under 100/200/300/400/500 people (364-381).
- **Speed** [delay]: 1 a day, 16 a month (184-192).
- **Coverage** [formula] = served / people: small temple 750, large 3000, grand 5000, oracle 500 for all five gods, nymphaeum 750, shrine 50, pantheon 1500
  (city/culture.c:13-20, 152-201). Calculated: with no festivals, coverage 68% holds a god at 40; one small temple a god holds 1100 people there.
- **Anger** [chance, daily]: one god is drawn on 5 days of 8 (206). Under 40 it collects wrath: +1, under 20 +2, under 10 +5 (209-238).
  Each month: 20 wrath a small curse, 50 a large one, only if the last festival is over 3 months old (255-280).
- **Curses** (63-182): Ceres stops farms 4 or 48 days and empties the fields (industry.c:425-438); Neptune stops sea trade 40 or 80 days; Venus takes mood and health
  (large: mood capped at 40, health -20 to -50); Mercury hits the stores.
- **Blessing** [chance]: from mood 50, the more the higher and the newer the festival; 5 good marks give one (209-280).
- Other coverage, people served by a building (city/culture.h:7-21): theater 500, amphitheater 1500, arena 2500, tavern 1000, library 800, hospital 1500 (more when upgraded), school 75
  children (0-13), academy 100 students (14-20).

## 9. What each level needs

- **Checked daily** [formula] (building/house_evolution.c:31-51). Up one level: desirability at least "up" of the level it has, and the next level's needs met.
  Down: desirability at or under "down", or a need of its own level missing, for 2 days (20, 194-218).
- Needs are tested in this order: water, entertainment, education, religion, barber, bath, health, food, goods (54-192). The first that fails is the one shown.
- **Services** [streets]: a walker passing within 2 tiles counts for 96 days, 6 months (figure/service.c:18-40, building/house_service.c:16-51).
- From building/properties.c:145 (small tent) and one level every 25 lines to 620. Pottery, oil, furniture, wine: P O F W; W2 = two kinds of wine.

| Level | Down | Up | Water | Food kinds | Gods | Ent. | Edu. | Barber, bath, health | Goods | People | Tax | Prosp. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Small tent | - | -10 | 0 | 0 | 0 | 0 | 0 | | | 5 | 1 | 5 |
| Large tent | -12 | -5 | 1 | 0 | 0 | 0 | 0 | | | 7 | 1 | 10 |
| Small shack | -7 | 0 | 1 | 1 | 0 | 0 | 0 | | | 9 | 1 | 15 |
| Large shack | -2 | 4 | 1 | 1 | 1 | 0 | 0 | | | 11 | 1 | 20 |
| Small hovel | 2 | 8 | 2 | 1 | 1 | 0 | 0 | | | 13 | 2 | 25 |
| Large hovel | 6 | 12 | 2 | 1 | 1 | 10 | 0 | | | 15 | 2 | 30 |
| Small casa | 10 | 16 | 2 | 1 | 1 | 10 | 1 | | | 17 | 2 | 35 |
| Large casa | 14 | 20 | 3 | 1 | 1 | 10 | 1 | bath | P | 19 | 2 | 45 |
| Small insula | 18 | 25 | 3 | 1 | 1 | 25 | 1 | bath | P | 19 | 3 | 50 |
| Medium insula | 22 | 32 | 3 | 1 | 1 | 25 | 1 | bath, health 1 | P F | 20 | 3 | 58 |
| Large insula | 29 | 40 | 3 | 1 | 1 | 25 | 2 | all, 1 | P O F | 84 | 3 | 65 |
| Grand insula | 37 | 48 | 3 | 2 | 1 | 35 | 2 | all, 1 | P O F | 84 | 4 | 80 |
| Small villa | 45 | 53 | 3 | 2 | 2 | 35 | 2 | all, 1 | P O F W | 40 | 9 | 150 |
| Medium villa | 50 | 58 | 3 | 2 | 2 | 40 | 2 | all, 2 | P O F W | 42 | 10 | 180 |
| Large villa | 55 | 63 | 3 | 2 | 2 | 45 | 3 | all, 2 | P O F W | 90 | 11 | 400 |
| Grand villa | 60 | 68 | 3 | 3 | 3 | 50 | 3 | all, 2 | P O F W | 100 | 11 | 600 |
| Small palace | 65 | 74 | 3 | 3 | 3 | 55 | 3 | all, 2 | P O F W2 | 106 | 12 | 700 |
| Medium palace | 70 | 80 | 3 | 3 | 4 | 60 | 3 | all, 2 | P O F W2 | 112 | 12 | 900 |
| Large palace | 76 | 90 | 3 | 3 | 4 | 70 | 3 | all, 2 | P O F W2 | 190 | 15 | 1500 |
| Luxury palace | 85 | - | 3 | 3 | 4 | 80 | 3 | all, 2 | P O F W2 | 200 | 16 | 1750 |

- **People** are per tile up to medium insula (a merged 2x2 house holds 4 times as many), per whole house from large insula.
  Grand insula 84 to small villa 40: half the people must move, and the rest stop working.
- **Size**: large insula needs 2x2, large villa 3x3, large palace 4x4 (house_evolution.c:355, 414, 476), over free ground, homes of the same or lower level,
  or gardens (building/house.c:200-253). 3 lots of 8 never merge below that (house.c:149-173). [chance, fixed by the map]
- **Water**: 1 = well (2 tiles); 2 = latrines (3 tiles) or fountain; 3 = fountain, 4 tiles, 3 in desert, with workers and within a reservoir's 10
  (map/water_supply.c:26-29, 252-257, 346-379).
- **Entertainment points** (house_service.c:92-134): theater 10, tavern 10 with wine and 5 more with food, amphitheater 10 or 15 with both shows, arena 10/20 or
  colosseum 15/25, hippodrome 30; +5 in every house for a finished colosseum, and for a hippodrome.
- **Education**: 1 = school or library, 2 = both, 3 = academy too (house_service.c:141-151). **Health** 1 = clinic or hospital, 2 = both.
- **Prosperity** [formula, yearly] (city/ratings.c:452-520): unemployment under 5% +1, 15% or more -1; a year in profit, building costs added back, +5, else -1;
  2 food kinds eaten +1; wages 2 or more over Rome's +1, under -1; over 30% in tents and shacks -1; over 10% in villas +1; tribute unpaid -1; hippodrome +1.
  Its cap is the mean of "Prosp." **over houses, not people**.

## 10. Surroundings (desirability)

- **Sum** [formula, daily] (map/desirability.c:50-69): a building adds its value on the first ring of tiles around it, and "each" more after every "step" rings, out to
  "range" rings, 8 at most. All buildings add up; each addition is cut to -100..100 (38, 45).
- **A house takes the best of its tiles** (213-228), then +15 within 3 tiles of water, -15 on the map's outskirts, +10 to 18 on high ground
  (building/building.c:810-825, building.h:10-13).
- Ground: rubble and aqueduct -2 over 2 tiles, marsh -3 over 3, beach +1 (desirability.c:181-196). Gardens and plazas count per tile (133-180).
- Effect ring by ring, calculated: garden 3, 2, 1; plaza 4, 2; small statue as a garden; medium statue 10, 8, 6, 4; large statue 14, 14, 12, 12, 10.
  Four garden tiles (48 Dn) give their neighbour 12, a medium statue on the same ground (60 Dn) gives 10 but reaches farther.

## 11. Buildings: cost, surroundings, workers

building/properties.c, line of each entry; "v / step / each / range". Homes: tents -3 over 3, shacks and hovels -2 over 2, casae -1 over 1, insulae 0 (342-617).

| Building (line) | Cost | Surroundings | Workers |
| --- | --- | --- | --- |
| Garden (720), small statue (791) | 12 | 3/1/-1/3 | 0 |
| Plaza (709) | 15 | 4/1/-2/2 | 0 |
| Medium (802), large statue (813) | 60, 150 | 10/1/-2/4, 14/2/-2/5 | 0 |
| Small (925), large temple (982) | 50, 150 | 4/2/-1/6, 14/2/-2/5 | 2, 5 |
| Oracle (1253), nymphaeum (1927) | 200, 400 | 8/2/-1/6, 12/2/-1/6 | 0 |
| Theater (651), amphitheater (643) | 50, 100 | 2/1/-1/2, 4/1/-1/4 | 8, 12 |
| Tavern (1796), arena (1814) | 40, 500 | -2/1/1/6, -3/1/1/3 | 8, 25 |
| Colosseum (669), hippodrome (660) | 1500, 3500 | -3/1/1/3 | 100, 150 |
| Actor colony (693), gladiator school (677) | 50, 75 | 2/1/-1/2, -3/1/1/3 | 5, 8 |
| Clinic (821), hospital (829) | 30, 300 | 0, -2/1/1/2 | 5, 30 |
| Bath (837), barber (845) | 50, 25 | 4/1/-1/4, 2/1/-1/2 | 10, 2 |
| School (857), library (874), academy (865) | 50, 75, 100 | -2/1/1/2, 4/1/-1/4, 4/1/1/4 | 10, 20, 30 |
| Prefecture (883), engineers' post (1130) | 30, 30 | -2/1/1/2, 0/1/1/1 | 6, 5 |
| Well (1206), fountain (1197), latrines (2225) | 5, 15, 15 | -1/1/2/1, 0, 0 | 0, 4, 2 |
| Reservoir (1188) | 80 | -6/1/2/3 | 0 |
| Market (1042), granary (1050), warehouse (1059) | 40, 100, 70 | -2/1/1/6, -4/1/2/2, -5/2/2/3 | 5, 6, 6 |
| Dock (1080), wharf (1088), shipyard (1072) | 100, 60, 100 | -8/2/2/3 | 12, 6, 10 |
| Forum (1160), senate (1152) | 75, 400 | 3/2/-1/2, 8/2/-1/8 | 6, 30 |
| Wheat, vegetable, pig farm (1268, 1276, 1308) | 40 | -2/1/1/2 | 10 |
| Fruit, olive, vine farm (1284-1300) | 40 | 2/1/1/2 | 10 |
| Clay pit (1340), timber yard (1332) | 40 | -3/1/1/2, -4/1/1/3 | 10 |
| Marble quarry (1316), iron mine (1324) | 50 | -6/1/1/4 | 10 |
| Pottery (1380), furniture (1372) | 40 | -4/1/1/2 | 10 |
| Oil (1356), weapons (1364), wine workshop (1348) | 50, 50, 45 | -4/1/1/2, wine -1/1/1/1 | 10 |
| Grand temple (1409-1457) | 2500 | 20/2/-4/8 | 50 |

## 12. Fire and collapse

- **Collapse** [chance + streets] (building/maintenance.c:187-201): risk +1 a day, +3 on one day in 8; over 200 it falls. Calculated: about 160 days, 10 months, without
  an engineer. Tents never.
- **Fire** [chance + streets] (203-230): on one day in 8: buildings and hovel to grand insula +5, tents and shacks +10, villas +2; desert +3, no fire risk in the northern
  climate; over 100 it burns. Calculated: tents about 88 days, others 168 days. Fire-proof buildings neither burn nor fall (183): statues, gardens,
  wells, fountains, latrines, warehouses, engineers' posts, large temples.
- A prefect or engineer passing within 2 tiles sets the risk to 0 (figure/service.c:296-316).
- **Spread** [chance]: a ruin burns 32 days and may spread every 8 days (4 in desert), 1 in 4, downwind or beside (43-111).

## Key balances

1. **Workers over** = 0.6 x (people aged 20-49) x (share below villas) - sum of building workers. A new home of 100 newcomers brings about 45; after that the
   turnover in homes keeps the share of 20-49 up; it falls with age only where homes seldom change (Valentia).
2. **Moving in a month** = min(room, 192 / 144 / 96 / 0 at city mood over 70 / over 60 / 50 up / under 50). Under 41 people leave.
3. **Mood target** (house) = 70 + 4 x (8 - rate) + 2 x (wage - Rome's) - (unemployment% - 5) - 9 / 6 / 3 x levels under the average + (desirability - 50) / 2 if over 50 + extra
   entertainment + 12 x extra food kinds + festival. The real mood gets there at 4 a month at most.
4. **Money a month** = sum(people x m) x rate / 200 (taxed homes) + exports - imports - wage x employed / 120 - half the levies - debt / 120 - building.
   January: minus the larger of 25% of the profit and the least tribute.
5. **One tax point** = 0.005 x sum(people x m) Dn a month, and costs 4 mood points in every house a collector passes.
6. **Food a month** = 160 x wheat farms (80 in the north) + 80 x other farms + 100 x wharves, each x staff share, against people outside tents / 2.
   Food months = granary stock / (all people / 2).
7. **Goods a month** = 40 x workshops x staff share, against 2 x merged homes + 1 x single homes at a level that needs the good. Raw: one producer to two workshops.
8. **A house rises** if desirability >= "Up" of its own level AND every need of the next level is met; the first unmet need in the order of section 9 is what blocks.
9. **Health** (house) = level (10 at most) + 30/40/50 clinic, hospital, both + 15 bath + 10 barber + 10 fountain + 10 a food kind. Under 40 for the city is dangerous.
10. **A god stays calm** if coverage% + 12 - months since its festival (40 at most) >= 40, with coverage = 750 x small temples + 3000 x large + 500 x oracles, by people.

## Checked in the games (11.6r b, 45 games of ten years)

- **The saves carry the numbers of properties.c**: every building compared (86) and all 20 house levels, in all five cities. Trade quotas and changed prices: not looked up.
- **Climate**: Tarsus desert, Lugdunum and Mediolanum northern (half wheat), Valentia and Syracusae central. **Rome's wages** can only change in Tarsus: up, to 45 at most.
- **Exact each month**: tax (within 3 Dn), wages (5 on average), workers available (2 on average). The books add up to the treasury. Upkeep is 9 to 49 Dn off in three cities (highways, a guess).
- **A year ahead** (predict.py, starts 20-23): employment is right to 0-3 workers where hands are plenty and the buildings are known. Treasury isn't: trade swings by 750-1600 Dn a year.
  Housing level is no better than "nothing changes": it hangs on what walkers and sellers reach. That, and how long newcomers walk, is still not settled.
- `wages_paid` in history.jsonl stands still: the game fills that field only when an adviser window asks for the estimate (city/finance.c:236).
