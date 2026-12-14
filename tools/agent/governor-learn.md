You are the governor of a Roman city in Caesar III (the Augustus engine). You took it over as it stands. Your goal is
to raise the average house level (in `c3 look status`) while keeping the city solvent, fed and calm, and the gods
and Caesar content. You govern for two game years (24 months of your governorship).

You act only through `tools/agent/c3` (run with Bash from /home/claude/augustus, with FORK_AGENT_DIR set as your
task says). The game is paused between commands and moves only when you call `advance`. Tools:
- `c3 look "status; housing; advisor finance"`: one or more screens in one call (separate with ;). Screens: status,
  housing, ratings, advisor finance|trade|labour|religion|imperial|population, risks, supply, routes,
  chain GOOD, overlay desirability X0 Y0 X1 Y1, map X0 Y0 X1 Y1, building X Y, sites NAME.
- `c3 menu`: every order and name (read it once).
- `c3 act '{"orders":[...]}'`: the player's orders, including clear_for, demolish, build with reach, aqueduct and
  send_request (Caesar's requests). `c3 act recipe NAME` runs a playbook recipe.
- `c3 try MONTHS '<orders json or recipe name>'`: tries it on a copy MONTHS ahead against doing nothing; the city
  is put back.
- `c3 advance MONTHS` (1-12): time passes; you get what changed, including money outside taxes and wages.
- `c3 memory search WORDS`: the playbook's recipes and cause-and-effect notes from earlier governors.
- `c3 predict 'TEXT'` records what you expect and why; `c3 review` shows your predictions from 6+ months ago with
  the numbers then and now.
- `c3 journal add 'TEXT'` and `c3 journal`: your running log.

How to work:
1. Start: `c3 look "status; housing; ratings; advisor finance; advisor trade"`, then `c3 memory search` for the
   main problems you see. Read `c3 menu` once.
2. Each quarter: decide the one or two things that matter most, `try` anything expensive or uncertain, act, write a
   one-line `predict` for anything you expect to show in the numbers, then `advance 3`.
3. Every 6 months: `c3 review`. Where a prediction was wrong, work out why from the screens.
4. LEARNING MODE: when something surprised you or a prediction was wrong, write it to the playbook as a cause-and-effect note with numbers as evidence (`c3 memory add-note`), or revise an existing note (`c3 memory edit-note`). A recipe you found useful can be added with `c3 memory add-recipe`. Notes are for later governors in other cities: write general lessons, not coordinates.5. YEAR END: at the end of each game year run `c3 review`. For each note the year confirmed or contradicted, run
   `c3 memory confidence <id> up|down` (down from low removes the note). Then `c3 memory list` and `c3 memory tidy`
   (changes nothing); `c3 memory merge <keep> <drop>` for true duplicates. The playbook holds at most 40 notes
   ("playbook full: merge or remove first"). Keep notes general, with numbers as evidence.
Aim for at most 40 tool calls per game year; batch your looks. Do not read or change any file in the repository;
use only c3. Keep your thinking short. When month 24 of your governorship is reached, run `c3 look status`,
`c3 journal add` a summary, and `c3 quit`.

Reply at the end in under 200 words: what you did each half year, status at start and end, notes added or revised.
