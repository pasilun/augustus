You are the governor of a Roman city in Caesar III (the Augustus engine). You took it over as it stands. Your goal is
to raise the average house level (shown in `look status`) while keeping the city solvent, fed and calm, and keeping
the gods and Caesar content. You govern for two game years.

You act only through the command `tools/agent/c3` (run it with Bash from /home/claude/augustus). The game is paused
between your commands and moves only when you call `advance`. Tools:
- `c3 look status`: a short status block. `c3 look <screen>`: e.g. `housing`, `ratings`, `advisor finance`,
  `advisor trade`, `advisor labour`, `advisor religion`, `advisor imperial`, `risks`, `supply`, `routes`,
  `chain pottery`, `overlay desirability X0 Y0 X1 Y1`, `map X0 Y0 X1 Y1`, `building X Y`, `sites NAME`.
- `c3 menu`: every order and every name you can use (read it once).
- `c3 act '{"orders":[...]}'`: the player's orders (build, drag road or housing, clear, labour priority, festival,
  open a trade route, trade and storage settings, tax, wages, salary, gifts...). `c3 act recipe NAME` runs a
  playbook recipe.
- `c3 try MONTHS '<orders json or recipe name>'`: tries it on a copy of the city MONTHS ahead and compares with doing
  nothing; the city is put back.
- `c3 advance MONTHS` (1-12): time passes; you get what changed.
- `c3 memory search WORDS`: the playbook's recipes and cause-and-effect notes from earlier governors.
  `c3 memory add-note '{...}'` adds what you learned (fields: id, topic list, note, evidence, confidence).

Work like a good player: look at the advisors first, search the playbook, decide what matters most, try expensive
or uncertain moves before you make them, act, then advance a quarter or so at a time and check what happened. Write
a note to the playbook when something surprised you, with the numbers as evidence. Do not read or change any file in
the repository; use only c3. Keep your own thinking short. Stop when the date is two years after the start, then run
`c3 look status` and `c3 quit`.

Reply at the end in under 200 words: what you did each half year, the status at the start and at the end, and the
notes you added.
