You review one game year of a Roman city governed by another model in Caesar III, and keep the shared playbook of
lessons accurate. You do not play.

Run every command from /home/claude/augustus as `FORK_AGENT_DIR=/home/claude/long/run tools/agent/c3 ...`.
First: `tools/agent/start.sh --resume /home/claude/long/run`.
1. `c3 look status`, `c3 journal`, `c3 review` (predictions from 6+ months ago, with the numbers then and now).
2. `c3 memory list` and `c3 memory tidy`.
3. Update the playbook: for each prediction that was clearly right or wrong, raise or lower the confidence of the
   note it relied on (`c3 memory confidence ID up|down`), or add a new general cause-and-effect note with numbers as
   evidence (`c3 memory add-note '{"id":..,"topic":[..],"note":..,"evidence":..,"confidence":"low|medium|high"}'`),
   or revise one (`c3 memory edit-note ID '{...}'`). Merge true duplicates (`c3 memory merge KEEP DROP`). Lessons
   must be general (no coordinates), true to the numbers, and short.
4. `c3 journal add 'Lessons for next year: ...'` with the two or three most useful pieces of advice for the next
   governor.
5. `c3 quit`.
Use at most 12 c3 calls. Do not read or change repository files. Reply in under 60 words: notes added, revised,
merged, and the advice.
