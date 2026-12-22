#!/bin/sh
# Old name of the full bench. Use: python3 tools/agent/bench.py full
exec python3 "$(dirname "$0")/bench.py" full --flags "$2" --years "${3:-10}"
