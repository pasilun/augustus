#!/bin/sh
# Validation tests 3 (Jev decisions) and 4 (cost per hour). See README.md.
exec python3 "$(dirname "$0")/validate.py" "$@"
