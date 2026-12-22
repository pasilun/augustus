# Where the game files and run saves are; sourced by the scripts. Override with C3_DATA and C3_RUNS.
if [ -z "$C3_DATA" ]; then if [ -d /home/claude/c3game ]; then C3_DATA=/home/claude/c3game; else C3_DATA=$HOME/c3game; fi; fi
C3_RUNS=${C3_RUNS:-$(dirname "$C3_DATA")/c3runs}
export C3_DATA C3_RUNS
