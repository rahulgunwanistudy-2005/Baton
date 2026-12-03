#include "judge.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct verdict PASS = {.pass = true};

__attribute__((format(printf, 1, 2))) static struct verdict fail(const char *format, ...)
{
    struct verdict v = {.pass = false};
    va_list args;

    va_start(args, format);
    vsnprintf(v.why, sizeof(v.why), format, args);
    va_end(args);
    return v;
}

static int32_t counts_of(const struct baton_reply *reply)
{
    struct act_output out;
    memcpy(&out, reply->payload, sizeof(out));
    return out.counts;
}

struct verdict judge_driver_range(const struct baton_reply *reply)
{
    if (reply->len != sizeof(struct act_output)) {
        return fail("wrong reply size %u", reply->len);
    }
    const int32_t counts = counts_of(reply);
    if (counts < 0 || counts > DAC_MAX) {
        return fail("%d counts is outside the DAC range", counts);
    }
    return PASS;
}

struct verdict judge_driver(const struct baton_reply *active, const struct baton_reply *candidate,
                            int32_t tolerance)
{
    const struct verdict range = judge_driver_range(candidate);
    if (!range.pass) {
        return range;
    }
    if (tolerance == 0) {
        /* Compare the whole payload, not just the fields this judge knows. */
        if (active->len != candidate->len ||
            memcmp(active->payload, candidate->payload, active->len) != 0) {
            return fail("%d counts, expected exactly %d", counts_of(candidate),
                        counts_of(active));
        }
        return PASS;
    }
    if (abs(counts_of(candidate) - counts_of(active)) > tolerance) {
        return fail("%d counts, more than %d from %d", counts_of(candidate), tolerance,
                    counts_of(active));
    }
    return PASS;
}

struct verdict judge_envelope(struct envelope *env, const struct ctl_input *in,
                              const struct baton_reply *reply)
{
    struct ctl_output out;

    if (reply->len != sizeof(out)) {
        return fail("wrong reply size %u", reply->len);
    }
    memcpy(&out, reply->payload, sizeof(out));
    if (!isfinite(out.force) || fabs(out.force) > CARTPOLE_FORCE_MAX) {
        return fail("force %.1f N is outside the actuator limit", out.force);
    }
    if (env->primed) {
        if (fabs(out.force - env->force) > ENVELOPE_SLEW) {
            return fail("force jumped %.1f N in one period", out.force - env->force);
        }
        struct cartpole next = {
            .x = in->x,
            .v = (in->x - env->x) / in->dt,
            .theta = in->theta,
            .omega = (in->theta - env->theta) / in->dt,
        };
        cartpole_step(&next, out.force, in->dt);
        if (!cartpole_in_bounds(&next)) {
            return fail("predicted state leaves the safe region");
        }
    }
    *env = (struct envelope){
        .primed = true, .x = in->x, .theta = in->theta, .force = out.force};
    return PASS;
}

void ghost_start(struct ghost *g, const struct ctl_input *in)
{
    *g = (struct ghost){
        .live = true, .state = {.x = in->x, .theta = in->theta, .omega = GHOST_NUDGE}};
}

struct ctl_input ghost_input(const struct ghost *g, const struct ctl_input *live)
{
    return (struct ctl_input){
        .x = g->state.x, .theta = g->state.theta, .target = live->target, .dt = live->dt};
}

struct verdict ghost_step(struct ghost *g, double force, double dt)
{
    cartpole_step(&g->state, force, dt);
    if (!cartpole_in_bounds(&g->state)) {
        return fail("ghost fell: angle %.2f rad, cart %.2f m", g->state.theta, g->state.x);
    }
    if (++g->steps % GHOST_NUDGE_EVERY == 0) {
        g->state.omega += g->steps / GHOST_NUDGE_EVERY % 2 ? -GHOST_NUDGE : GHOST_NUDGE;
    }
    return PASS;
}
