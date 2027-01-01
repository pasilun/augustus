#!/bin/bash
# build.sh : a test copy of the game in build-citytest, with a few extra lines (TMP) in two files that are put back afterwards.
# Extra lines: stops after the battle, sets the favour of Mars, walks the player's men about (walk.c). FORK.md "11.6z r5"
HERE=$(cd "$(dirname "$0")" && pwd); cd "$HERE/../../.." || exit 1; S=$(mktemp -d); export HERE; B=${BUILD:-$PWD/build-citytest}
nice cmake -S . -B $B -DCMAKE_BUILD_TYPE=Release > $S/bd.log 2>&1
cp src/fork/attackcheck.c $S/ac.keep; cp src/figure/formation_enemy.c $S/fe.keep
set -e
trap 'cp $S/ac.keep src/fork/attackcheck.c; cp $S/fe.keep src/figure/formation_enemy.c' EXIT
python3 - <<'PY'
def e(p,a,b):
    s=open(p).read(); assert s.count(a)==1,(p,a); open(p,"w").write(s.replace(a,b))
e("src/fork/attackcheck.c","        fork_battlemind_on_frame();\n        usleep(","        fork_battlemind_on_frame();\n        static int tmp; if (++tmp == 900 || tmp == 1500) { window_draw(1); graphics_save_screenshot(SCREENSHOT_DISPLAY); } // TMP\n        usleep(")
e("src/fork/attackcheck.c","    int sent = fork_expedition_start(0);\n    check(\"96 men set out\"","    city_god_set_happiness(GOD_MARS, atoi(getenv(\"TMP_MARS\"))); printf(\"TMP Mars favour %d\\n\", city_god_happiness(GOD_MARS));\n    int sent = fork_expedition_start(0);\n    check(\"96 men set out\"")
e("src/fork/attackcheck.c","    int until = game_time_total_months() + 6;\n    while (game_time_total_months() < until && city_victory","    printf(\"TMP stop after the battle\\n\"); fflush(stdout); _exit(0);\n    int until = game_time_total_months() + 6;\n    while (game_time_total_months() < until && city_victory")
e("src/fork/attackcheck.c","    for (int tick = 0; tick < 4 * 800 && !fork_visit_active(); tick++) {\n        fork_background_tick();\n        live_frame();\n    }\n    check(\"they are in his city\", fork_visit_active(), fork_visit_soldiers());\n    int came = fork_visit_soldiers();\n    garrison(defenders);","    for (int tick = 0; tick < 4 * 800 && !fork_visit_active(); tick++) {\n        fork_background_tick();\n        city_god_set_happiness(GOD_MARS, atoi(getenv(\"TMP_MARS\")));\n        live_frame();\n    }\n    check(\"they are in his city\", fork_visit_active(), fork_visit_soldiers());\n    int came = fork_visit_soldiers();\n    garrison(defenders);")
w=open(__import__("os").environ["HERE"] + "/walk.c").read()
e("src/fork/attackcheck.c","static int conquer(int route, int came, int pictures)\n{", w + "static int conquer(int route, int came, int pictures)\n{")
e("src/fork/attackcheck.c","        if (tick >= 100 && tick % 50 == 0 && tick < 800) {\n            order_all(route == 1);","        if (getenv(\"TMP_WALK\")) { tmp_walk(tick); } else if (tick >= 100 && tick % 50 == 0 && tick < 800) {\n            order_all(route == 1);")
p="src/figure/formation_enemy.c"; s=open(p).read()
a="    if (to_kill <= 0 || fork_visit_spared_by_mars()) {"
assert s.count(a)==1
open(p,"w").write("#include <stdio.h>\n#include <stdlib.h>\n"+s.replace(a,'    { static int once; if (getenv("TMP_SPIRIT") && fork_visit_active() && !once++) { to_kill = 10; } } // TMP\n    { static int t; if (to_kill > 0 && !t++) printf("TMP Mars power %d spared %d\\n", to_kill, fork_visit_spared_by_mars()); }\n'+a).replace("    city_god_spirit_of_mars_mark_used();\n    city_message_post(1, MESSAGE_SPIRIT_OF_MARS",'    printf("TMP Mars killed, left over %d\\n", to_kill);\n    city_god_spirit_of_mars_mark_used();\n    city_message_post(1, MESSAGE_SPIRIT_OF_MARS'))
PY
nice cmake --build $B -j 3 --target augustus >> $S/bd.log 2>&1; echo build=$?; grep -E 'error:|(battlemind|visit).c.*warning' $S/bd.log | head
