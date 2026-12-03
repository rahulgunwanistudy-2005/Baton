/*
 * Decides whether an output is acceptable. Pure functions: no I/O, no clocks.
 *
 * Drivers are judged by exact match, or within a tolerance the operator declared for a
 * deliberate change. Controllers are judged by a safety envelope, and by a ghost: the
 * plant model flown in closed loop by the candidate alone.
 */
#ifndef BATON_FRONT_JUDGE_H
#define BATON_FRONT_JUDGE_H

#include <stdbool.h>
#include <stdint.h>

#include "baton/protocol.h"
#include "cartpole.h"

#define ENVELOPE_SLEW 12.0     /* N per control period */
#define GHOST_NUDGE 0.25       /* rad/s */
#define GHOST_NUDGE_EVERY 500  /* requests */

struct verdict {
    bool pass;
    char why[BATON_TEXT_MAX / 2];
};

/* Per-stream memory of the envelope check. Zero-initialise before the first request. */
struct envelope {
    bool primed;
    double x, theta, force;
};

struct ghost {
    bool live;
    unsigned steps;
    struct cartpole state;
};

struct verdict judge_driver(const struct baton_reply *active, const struct baton_reply *candidate,
                            int32_t tolerance);
/* A driver output that could never be legal, whatever the active version says. */
struct verdict judge_driver_range(const struct baton_reply *reply);

struct verdict judge_envelope(struct envelope *env, const struct ctl_input *in,
                              const struct baton_reply *reply);

void ghost_start(struct ghost *g, const struct ctl_input *in);
struct ctl_input ghost_input(const struct ghost *g, const struct ctl_input *live);
struct verdict ghost_step(struct ghost *g, double force, double dt);

#endif
