#include "test.h"

#include "fork/react.h"

#include <string.h>

static fork_react_group group(int id, int x, int y)
{
    fork_react_group g;
    memset(&g, 0, sizeof(g));
    g.id = id;
    g.x = g.place_x = x;
    g.y = g.place_y = y;
    g.men = 16;
    g.strength = 100;
    g.morale = 80;
    g.shields = 1;
    return g;
}

static void shot_at(void)
{
    fork_react_answer a[3];
    fork_react_group own[3] = { group(1, 0, 0), group(2, 0, 8), group(3, 0, 16) }, his[3] = { group(11, 10, 0), group(12, 8, 4), group(13, 8, 8) };
    his[0].throws = 1;
    fork_react_choose(own, 2, his, 2, 3, a);
    CHECK(a[0].mode == FORK_REACT_NONE && a[1].mode == FORK_REACT_NONE); // nobody has shot
    own[0].shot_by = 11;
    fork_react_choose(own, 2, his, 2, 2, a);
    CHECK(a[0].mode == FORK_REACT_NONE);
    fork_react_choose(own, 2, his, 2, 3, a); // one holds his legion, the other goes; one of the two is in column
    CHECK((a[0].mode == FORK_REACT_CHARGE) + (a[1].mode == FORK_REACT_CHARGE) == 1);
    fork_react_choose(own, 2, his, 3, 3, a); // two heavy ones near: nobody to spare
    CHECK(a[0].mode == FORK_REACT_SHIELD && a[1].mode == FORK_REACT_NONE);
    own[2].rides = 1;
    his[2].x = 60;
    fork_react_choose(own, 3, his, 3, 3, a); // horsemen first
    CHECK(a[0].mode == FORK_REACT_SHIELD && a[2].mode == FORK_REACT_CHARGE && a[2].target == 11);
    own[2].mode = FORK_REACT_CHARGE;
    own[2].target = 11;
    fork_react_choose(own, 3, his, 3, 3, a); // one is enough
    CHECK(a[2].mode == FORK_REACT_CHARGE && a[1].mode != FORK_REACT_CHARGE);
    his[0].x = FORK_REACT_BOUND + 1;
    fork_react_choose(own, 3, his, 3, 3, a); // not farther than that
    CHECK(a[2].mode == FORK_REACT_RETURN);
    own[2].mode = FORK_REACT_RETURN;
    fork_react_choose(own, 3, his, 3, 3, a);
    CHECK(a[2].mode == FORK_REACT_NONE);
    his[0].x = 10;
    own[0].shields = 0; // infantry: no cover, only the charge
    fork_react_choose(own, 1, his, 2, 3, a);
    CHECK(a[0].mode == FORK_REACT_NONE);
    fork_react_choose(own, 1, his, 1, 3, a);
    CHECK(a[0].mode == FORK_REACT_CHARGE);
    own[0] = group(1, 0, 0);
    own[0].mode = FORK_REACT_SHIELD;
    own[0].waits = 1;
    fork_react_choose(own, 1, his, 2, 3, a);
    CHECK(a[0].mode == FORK_REACT_SHIELD);
    own[0].waits = 0;
    fork_react_choose(own, 1, his, 2, 3, a);
    CHECK(a[0].mode == FORK_REACT_NONE);
}

static void about_to_break(void)
{
    fork_react_answer a[2];
    fork_react_group own[2] = { group(1, 0, 0), group(2, 0, 8) }, his[1] = { group(11, 2, 0) };
    CHECK(fork_react_breaking_point(16) == 24 && fork_react_breaking_point(12) == 26 && fork_react_breaking_point(3) == 36 && fork_react_breaking_point(0) == 36);
    own[0].fighting = 4;
    own[0].morale = 25;
    fork_react_choose(own, 2, his, 1, 3, a);
    CHECK(a[0].mode == FORK_REACT_NONE);
    own[0].morale = 24;
    fork_react_choose(own, 2, his, 1, 1, a);
    CHECK(a[0].mode == FORK_REACT_NONE);
    fork_react_choose(own, 2, his, 1, 3, a);
    CHECK(a[0].mode == FORK_REACT_REST && a[1].mode == FORK_REACT_RELIEVE && a[1].target == 1);
    own[1].fighting = 3; // it has its own fight
    fork_react_choose(own, 2, his, 1, 3, a);
    CHECK(a[0].mode == FORK_REACT_REST && a[1].mode == FORK_REACT_NONE);
    own[0].fighting = 5; // too many to hear it
    fork_react_choose(own, 2, his, 1, 3, a);
    CHECK(a[0].mode == FORK_REACT_NONE);
    own[0].fighting = 4;
    own[0].out = 1; // broken: too late
    fork_react_choose(own, 2, his, 1, 3, a);
    CHECK(a[0].mode == FORK_REACT_NONE);
}

static void threatened(void)
{
    fork_react_answer a[2];
    fork_react_group own[2] = { group(1, 0, 0), group(2, 0, 16) }, his[2] = { group(11, 8, 0), group(12, 8, 2) };
    fork_react_choose(own, 2, his, 2, FORK_REACT_SHOT, a);
    CHECK(a[1].mode == FORK_REACT_NONE);
    fork_react_choose(own, 2, his, 1, FORK_REACT_HELP, a); // one against one: it can handle that
    CHECK(a[1].mode == FORK_REACT_NONE);
    fork_react_choose(own, 2, his, 2, FORK_REACT_HELP, a);
    CHECK(a[0].mode == FORK_REACT_NONE && a[1].mode == FORK_REACT_HELPING && a[1].target == 1);
    own[1].mode = FORK_REACT_HELPING;
    own[1].target = 1;
    fork_react_choose(own, 2, his, 2, FORK_REACT_HELP, a);
    CHECK(a[1].mode == FORK_REACT_HELPING);
    his[0].out = his[1].out = 1;
    fork_react_choose(own, 2, his, 2, FORK_REACT_HELP, a);
    CHECK(a[1].mode == FORK_REACT_RETURN);
}

void test_react(void)
{
    shot_at();
    about_to_break();
    threatened();
}
