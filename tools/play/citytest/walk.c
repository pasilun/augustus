static void tmp_walk(int tick)
{
    static int away;
    const char *mode = getenv("TMP_WALK");
    int chase = !strcmp(mode, "chase"), close = 999;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (!m->in_use || m->num_figures <= 0 || m->figure_type != FIGURE_ENEMY_CAESAR_LEGIONARY) { continue; }
        if (tick <= 1 && !strcmp(mode, "nowait")) { fork_attack_clear_order(i); }
        for (int j = 1; j < formation_count(); j++) {
            const formation *l = formation_get(j);
            if (l->in_use && l->is_legion && l->num_figures > 0 && !l->is_at_fort && !l->in_distant_battle) {
                const figure *a = figure_get(m->figures[0]), *b = figure_get(l->figures[0]);
                int d = calc_maximum_distance(a->x, a->y, b->x, b->y);
                close = d < close ? d : close;
            }
        }
    }
    if (chase && !away && tick >= 500 && tick % 50 == 0) { order_all(0); }
    if (chase && !away && tick >= 500 && close <= 15) { away = tick; }
    if (tick % 100 == 0) { printf("TMP t%d closest %d away since %d\n", tick, close, away); }
    for (int i = 1; away && tick == away && i < formation_count(); i++) {
        const formation *m = formation_get(i);
        int best = 0, bx = 0, by = 0;
        if (!m->in_use || m->figure_type != FIGURE_ENEMY_CAESAR_LEGIONARY || m->num_figures <= 0) { continue; }
        for (int n = 0; n < 1600; n++) {
            int x = 2 + n % 40 * 4, y = 2 + n / 40 * 4, near = 999;
            for (int j = 1; j < formation_count(); j++) {
                const formation *l = formation_get(j);
                if (l->in_use && l->is_legion && l->num_figures > 0) {
                    int d = calc_maximum_distance(x, y, l->standard_x, l->standard_y);
                    near = d < near ? d : near;
                }
            }
            if (near > best && calc_maximum_distance(x, y, m->x_home, m->y_home) <= 60 && fork_attack_order(i, x, y)) { best = near; bx = x; by = y; }
        }
        printf("TMP walk group %d from %d,%d to %d,%d ordered %d\n", i, m->x_home, m->y_home, bx, by, best && fork_attack_order(i, bx, by));
    }
    for (int i = 1; tick % 100 == 0 && i < formation_count(); i++) {
        const formation *m = formation_get(i);
        int ox = -1, oy = -1;
        if (!m->in_use || m->num_figures <= 0 || (!m->is_legion && m->figure_type != FIGURE_ENEMY_CAESAR_LEGIONARY)) { continue; }
        if (!m->is_legion) { fork_attack_get_order(i, &ox, &oy); }
        const figure *f = figure_get(m->figures[0]);
        printf("TMP t%d %s %d men %d at %d,%d order %d,%d model %d\n", tick, m->is_legion ? "HIS" : "MINE", i, m->num_figures, f->x, f->y,
            m->is_legion ? m->standard_x : ox, m->is_legion ? m->standard_y : oy, fork_battlebench_war_leads(i));
    }
    if (tick >= (chase ? away ? away + 900 : 3000 : 1600)) { printf("TMP walk end\n"); fflush(stdout); _exit(0); }
}

