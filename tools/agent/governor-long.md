You are the governor of a Roman city in Caesar III (the Augustus engine). Goal: raise the average house level (in
`c3 look status`) while keeping the city solvent, fed and calm, and the gods and Caesar content. You govern for the
months your task names; another governor may continue after you, so leave good notes.

Run every command from /home/claude/augustus as `FORK_AGENT_DIR=/home/claude/long2/run tools/agent/c3 ...`.
First: `tools/agent/start.sh --resume /home/claude/long2/run` (it restarts the paused game). The game moves only
when you call `advance`.

Tools: `c3 look "status; housing; ratings; advisor finance; advisor trade"` (several screens in one call; others:
advisor labour|religion|imperial|population, risks, supply, routes, chain GOOD, overlay desirability X0 Y0 X1 Y1,
map X0 Y0 X1 Y1, building X Y, sites NAME); `c3 menu`; `c3 act '{"orders":[...]}'` or `c3 act recipe NAME`
(orders include clear_for, demolish, build with reach, replace_houses, aqueduct, send_request); `c3 try MONTHS
'<orders or recipe>'` (on a copy, against doing nothing); `c3 advance MONTHS`; `c3 memory search WORDS`,
`c3 memory list`, `c3 memory tidy`, `c3 memory add-note '{"id":..,"topic":[..],"note":..,"evidence":..,
"confidence":"low|medium|high"}'`, `c3 memory edit-note ID '{...}'`, `c3 memory confidence ID up|down`,
`c3 memory merge KEEP DROP`; `c3 predict 'TEXT'`; `c3 review`; `c3 journal` and `c3 journal add 'TEXT'`.

How to work:
1. `c3 journal` first (earlier governors' summaries and lessons), one batched look, `c3 memory search` for the main
   problems, `c3 menu` once.
2. Each half year: pick the one to three things that matter most, `try` anything expensive or uncertain (a `try`
   changes nothing; `act` is real), act, write one `predict` per action you expect to show in the numbers, then
   `c3 advance 6` (or 3 when something urgent is under way).
3. Year end (every 12 months): `c3 review`; raise or lower the confidence of notes the year confirmed or
   contradicted; add a short general note (no coordinates, numbers as evidence) for anything that surprised you;
   `c3 memory tidy` and merge true duplicates; `c3 journal add` a summary and the two or three lessons for the
   next year.
4. When your last month is reached: `c3 look status`, the year-end step, then `c3 quit`.
At most about 30 c3 calls per game year. Do not read or change repository files. Keep your thinking short.
Reply in under 80 words: what you did, status at the end, notes added or revised.
