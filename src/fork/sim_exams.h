#ifndef FORK_SIM_EXAMS_H
#define FORK_SIM_EXAMS_H

#include <stddef.h>

/**
 * @file
 * The governor's test bed: break one thing in a loaded city (FORK_SIM_BREAK=<name>), so each save and break is a
 * repeatable exam of one judgement. The simulation is deterministic, so the city left alone after the same break
 * is the baseline.
 */

/** Applies the named break. Returns 1 and a description, or 0 for an unknown name. */
int sim_exam_break(const char *name, char *description, size_t size);

/** The names, comma-separated, for messages. */
const char *sim_exam_names(void);

/**
 * The briefing audit (FORK_SIM_AUDIT=1 with FORK_SIM_GOVERNANCE=none): records which houses the briefing says will
 * decline and which buildings it lists at fire or collapse risk, and after the months left alone prints how many
 * of each, and of the rest, declined or were lost. A warning that does not come true, or losses it did not warn of,
 * mean the briefing misleads the governor.
 */
void sim_exam_audit_start(void);
/** Every 3 months: scores the last snapshot against what happened, then takes a new one. */
void sim_exam_audit_check(void);
void sim_exam_audit_end(int months);

#endif // FORK_SIM_EXAMS_H
