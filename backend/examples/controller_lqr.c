/*
 * Controller v2 and later: LQR on a model-based observer. Schema 2.
 *
 * One source builds several versions; CMake sets the gain set and, for the demo's
 * deliberately broken releases, a fault:
 *   K_*_GAIN                     override a gain (v3: too weak to hold the pole)
 *   CRASH_AFTER=n                abort after n requests       (v4)
 *   STALL_AFTER=n                stop answering after n requests (v5)
 */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "baton/backend.h"
#include "baton/protocol.h"
#include "cartpole.h"
#include "controller_state.h"

#ifndef K_X_GAIN
#define K_X_GAIN 7.746
#endif
#ifndef K_V_GAIN
#define K_V_GAIN 9.378
#endif
#ifndef K_THETA_GAIN
#define K_THETA_GAIN 60.228
#endif
#ifndef K_OMEGA_GAIN
#define K_OMEGA_GAIN 15.503
#endif

/* Observer correction: a fraction of the position error per step, the rest per second. */
static const double L_POSITION = 0.25, L_RATE = 12.0;

static void inject_fault(void)
{
#if defined(CRASH_AFTER) || defined(STALL_AFTER)
    static unsigned handled;
    handled++;
#endif
#ifdef CRASH_AFTER
    if (handled > CRASH_AFTER) {
        abort();
    }
#endif
#ifdef STALL_AFTER
    if (handled > STALL_AFTER) {
        pause();
    }
#endif
}

static void observe(struct controller_state_v2 *s, const struct ctl_input *input)
{
    if (!s->primed) {
        s->x = input->x;
        s->theta = input->theta;
        s->primed = 1;
        return;
    }
    struct cartpole predicted = {s->x, s->v, s->theta, s->omega};
    cartpole_step(&predicted, s->force, input->dt);

    const double ex = input->x - predicted.x;
    const double etheta = input->theta - predicted.theta;
    s->x = predicted.x + L_POSITION * ex;
    s->v = predicted.v + L_RATE * ex;
    s->theta = predicted.theta + L_POSITION * etheta;
    s->omega = predicted.omega + L_RATE * etheta;
}

static int handle(void *self, const void *in, size_t len, void *out, size_t cap)
{
    struct controller_state_v2 *s = self;
    struct ctl_input input;
    struct ctl_output output;

    if (len != sizeof(input) || cap < sizeof(output)) {
        return -EBADMSG;
    }
    memcpy(&input, in, sizeof(input));
    inject_fault();
    observe(s, &input);

    double force = K_X_GAIN * (s->x - input.target) + K_V_GAIN * s->v +
                   K_THETA_GAIN * s->theta + K_OMEGA_GAIN * s->omega;
    if (force > CARTPOLE_FORCE_MAX) {
        force = CARTPOLE_FORCE_MAX;
    } else if (force < -CARTPOLE_FORCE_MAX) {
        force = -CARTPOLE_FORCE_MAX;
    }
    s->force = output.force = force;
    memcpy(out, &output, sizeof(output));
    return sizeof(output);
}

static int export_state(void *self, void *out, size_t cap)
{
    if (cap < sizeof(struct controller_state_v2)) {
        return -ENOSPC;
    }
    memcpy(out, self, sizeof(struct controller_state_v2));
    return sizeof(struct controller_state_v2);
}

static int import_state(void *self, uint32_t schema, const void *in, size_t len)
{
    struct controller_state_v2 *s = self;

    if (schema == 2 && len == sizeof(*s)) {
        memcpy(s, in, sizeof(*s));
        return 0;
    }
    if (schema == 1 && len == sizeof(struct controller_state_v1)) {
        struct controller_state_v1 older;
        memcpy(&older, in, sizeof(older));
        *s = (struct controller_state_v2){
            .x = older.x, .v = older.v, .theta = older.theta, .omega = older.omega,
            .primed = older.primed};
        return 0;
    }
    return -ENOTSUP;
}

int main(void)
{
    static struct controller_state_v2 state;
    const struct baton_backend backend = {&state, 2, handle, export_state, import_state};
    return baton_backend_main(&backend);
}
