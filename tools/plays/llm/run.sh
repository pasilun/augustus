#!/bin/bash
# run.sh <save>: runs 60 months with the llm chooser until the next pending year
sv=$1; mkdir -p ${LLM_DIR:-/tmp/plays-llm}/h-$sv
env FORK_PLAYS_RECIPES=/home/claude/augustus/tools/plays/recipes.json FORK_PLAYS_LLM_DIR=${LLM_DIR:-/tmp/plays-llm}/$sv FORK_SIMULATE="Syracusae 03-12-26 $sv.svx" FORK_SIM_MONTHS=60 FORK_SIM_GOVERNANCE=plays FORK_SIM_CHOOSER=llm FORK_SIM_SAVE_OUT=/home/claude/c3runs/llm-$sv.svx FORK_LOGIC_ONLY=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy FORK_PLAYLOG=0 HOME=${LLM_DIR:-/tmp/plays-llm}/h-$sv timeout 1500 /home/claude/augustus/build/augustus /home/claude/c3game > ${LLM_DIR:-/tmp/plays-llm}/$sv.jsonl 2>${LLM_DIR:-/tmp/plays-llm}/$sv.err
grep -h 'llm_pending' ${LLM_DIR:-/tmp/plays-llm}/$sv.jsonl | tail -1
