/*
 * Motor driver: force in newtons to DAC counts. Schema 1.
 *
 * OFFSET is the calibration constant, set by CMake. v1 ships with 0, v1.1 is a refactor
 * with identical output, and v2 carries the measured offset of the real amplifier.
 */
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "baton/backend.h"
#include "baton/protocol.h"
#include "cartpole.h"

#ifndef OFFSET
#define OFFSET 0
#endif

/* Lifetime wear data. It must survive an upgrade, like an odometer. */
struct actuator_state {
    uint64_t commands;
    uint64_t travel; /* total counts moved */
    int32_t last_counts;
    int32_t reserved;
};

static int handle(void *self, const void *in, size_t len, void *out, size_t cap)
{
    struct actuator_state *s = self;
    struct act_input input;
    struct act_output output = {0};

    if (len != sizeof(input) || cap < sizeof(output)) {
        return -EBADMSG;
    }
    memcpy(&input, in, sizeof(input));
    double counts = DAC_MID + OFFSET + input.force / DAC_NEWTONS_PER_COUNT;
    if (!(counts > 0)) {
        counts = 0;
    } else if (counts > DAC_MAX) {
        counts = DAC_MAX;
    }
    output.counts = (int32_t)lround(counts);
    s->commands++;
    s->travel += (uint64_t)(output.counts > s->last_counts ? output.counts - s->last_counts
                                                           : s->last_counts - output.counts);
    s->last_counts = output.counts;
    memcpy(out, &output, sizeof(output));
    return sizeof(output);
}

static int export_state(void *self, void *out, size_t cap)
{
    if (cap < sizeof(struct actuator_state)) {
        return -ENOSPC;
    }
    memcpy(out, self, sizeof(struct actuator_state));
    return sizeof(struct actuator_state);
}

static int import_state(void *self, uint32_t schema, const void *in, size_t len)
{
    if (schema != 1 || len != sizeof(struct actuator_state)) {
        return -ENOTSUP;
    }
    memcpy(self, in, len);
    return 0;
}

int main(void)
{
    static struct actuator_state state = {.last_counts = DAC_MID};
    const struct baton_backend backend = {&state, 1, handle, export_state, import_state};
    return baton_backend_main(&backend);
}
