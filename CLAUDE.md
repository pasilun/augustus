# Caesar III Empire Fork

A fork of Augustus (Caesar III, C/SDL2) adding an empire layer and AI characters: the Emperor,
rivals, governors and notable citizens. Fun for Patrik first, then open source. Default branch
`empire`.

- Design Pitch: https://claude.ai/artifact/NkKcrHETXMZMCUgsvhn5KR
- Implementation Plan (milestones, specs, Status): https://claude.ai/artifact/Kyoz83SFHw6Wn98UQwL6t8
- Playtest Log: https://claude.ai/artifact/E7KbFXPHp1RFQ5VZ98S7v2
- Developer notes (modules, hooks, save format, verified): FORK.md

## Studio rules

We work as a small studio. Patrik is the creative director, the only real playtester and has the
final say. Five roles live in `.claude/agents/`: game-designer, producer, tech-lead, writer and qa.
They are consulted at the gates below, not on every task, because each consult costs tokens.

| When | Consult |
| --- | --- |
| Milestone kickoff (the brief) | game-designer, producer, tech-lead |
| A change to upstream hooks, the save format, the AI worker or providers | tech-lead, before merging |
| A prompt, persona or legal-menu change for any AI character | writer |
| A new feature, or one that grows the plan | producer first |
| A feature is built | qa runs the tests; tech-lead reviews if it touches upstream or saves |
| After Patrik plays | qa writes the Playtest Log entry; game-designer and producer decide keep, tune or cut |
| End of milestone | play review: is the game more fun than after the last milestone? |

### Milestone brief

One page, written before building, added to the plan:

1. **Fun hypothesis:** the one thing this milestone tests, e.g. "rivals feel like players".
2. **What the player decides** that they couldn't before.
3. **In and out:** what is built, and what is explicitly not.
4. **How we'll know:** what Patrik should see in play, and the tests that must pass.
5. **Risks** and the smallest prototype that would retire them.

### Keep / tune / cut

Every play note gets a decision. Cuts are recorded in the plan and the Playtest Log, and their code is
removed. Nobody overrules Patrik; roles flag disagreement and let him decide.

## Working rules

- New code in `src/fork/` and `src/ai/`; one-line hooks into upstream files, listed in FORK.md.
- Fork save data in versioned trailer sections; keep loaders for old versions.
- The AI picks from a legal menu the game builds; the game decides every effect.
- macOS and Linux only. Never commit keys. AI spend under $5 per real-time hour.
- Unit tests in `test/fork/` under ASan and UBSan; `FORK_SELFTEST` for anything needing the game.
- Keep answers to Patrik concise. Update the plan and FORK.md with findings, and say plainly what is
  verified and what is not.
