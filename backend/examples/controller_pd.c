/* Controller v1: cart and angle PD, velocities from filtered differences. Schema 1. */
#include <errno.h>
#include <string.h>

#include "baton/backend.h"
#include "baton/protocol.h"
#include "cartpole.h"
#include "controller_state.h"

static const double K_X = 3.0, K_V = 4.5, K_THETA = 38.0, K_OMEGA = 9.0;
static const double FILTER = 0.2;

static int handle(void *self, const void *in, size_t len, void *out, size_t cap)
{
    struct controller_state_v1 *s = self;
    struct ctl_input input;
    struct ctl_output output;

    if (len != sizeof(input) || cap < sizeof(output)) {
        return -EBADMSG;
    }
    memcpy(&input, in, sizeof(input));
    if (s->primed) {
        s->v += FILTER * ((input.x - s->x) / input.dt - s->v);
        s->omega += FILTER * ((input.theta - s->theta) / input.dt - s->omega);
    }
    s->x = input.x;
    s->theta = input.theta;
    s->primed = 1;

    double force = K_X * (s->x - input.target) + K_V * s->v + K_THETA * s->theta +
                   K_OMEGA * s->omega;
    if (force > CARTPOLE_FORCE_MAX) {
        force = CARTPOLE_FORCE_MAX;
    } else if (force < -CARTPOLE_FORCE_MAX) {
        force = -CARTPOLE_FORCE_MAX;
    }
    output.force = force;
    memcpy(out, &output, sizeof(output));
    return sizeof(output);
}

static int export_state(void *self, void *out, size_t cap)
{
    if (cap < sizeof(struct controller_state_v1)) {
        return -ENOSPC;
    }
    memcpy(out, self, sizeof(struct controller_state_v1));
    return sizeof(struct controller_state_v1);
}

static int import_state(void *self, uint32_t schema, const void *in, size_t len)
{
    struct controller_state_v1 *s = self;

    if (schema == 1 && len == sizeof(*s)) {
        memcpy(s, in, sizeof(*s));
        return 0;
    }
    if (schema == 2 && len == sizeof(struct controller_state_v2)) {
        struct controller_state_v2 newer;
        memcpy(&newer, in, sizeof(newer));
        *s = (struct controller_state_v1){
            .x = newer.x, .theta = newer.theta, .v = newer.v, .omega = newer.omega,
            .primed = newer.primed};
        return 0;
    }
    return -ENOTSUP;
}

int main(void)
{
    static struct controller_state_v1 state;
    const struct baton_backend backend = {&state, 1, handle, export_state, import_state};
    return baton_backend_main(&backend);
}
