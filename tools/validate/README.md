# Validation tests 3 and 4

- **Test 3, Jev decides well:** 20 scenarios in `scenarios.json` (governors, rivals, citizens, procurator, commanders), each with the options a sensible character would pick. Passes if at least 75% of picks are sensible and confidence is lower on the cases marked hard.
- **Test 4, cost fits $5 an hour:** measures real costs for Jev and the Emperor (Opus, with prompt caching) and scales them to one real-time hour at 70% speed. Passes with 20% margin.

```
export OPENROUTER_API_KEY=sk-or-...
./tools/validate/run.sh                      # both tests, about $0.20
./tools/validate/run.sh --only 3             # Jev only, a fraction of a cent
./tools/validate/run.sh --rival-model <id>   # also price a rival model
```

Needs only Python 3. Results also go to `results.json` (not committed).
