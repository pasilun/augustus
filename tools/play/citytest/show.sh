#!/bin/bash
# show.sh OUT : what the model saw, look by look
B=$1/visit/battle-1; grep '"ours"\|"ok":0\|TMP stop' $1/game.log | cut -c1-120
for i in $(ls $B | grep -E '^[0-9]+\.json' | sort -n); do python3 -c "
import json;d=json.load(open('$B/$i'));print('day',d['day'],'lost',d['buildings_lost'],'HIS',[(g['kind'][:3],g['men'],g.get('at_tile'),g['last_order']) for g in d['your_groups']],'ENEMY',[(g['kind'][:3],g['about_men'],g['at_tile']) for g in d['enemy_groups']])"; done
