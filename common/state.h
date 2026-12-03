/* Integrity check for baton_state, and the shared memory checkpoint that stores it. */
#ifndef BATON_COMMON_STATE_H
#define BATON_COMMON_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "baton/protocol.h"

uint32_t crc32_of(const void *data, size_t len, uint32_t seed);

void state_seal(struct baton_state *state);
bool state_valid(const struct baton_state *state);

/* Two slots: the newest complete one always survives a crash during a write. */
struct checkpoint {
    _Atomic uint32_t newest;
    struct baton_state slot[2];
};

void checkpoint_store(struct checkpoint *cp, const struct baton_state *state);
/* Copy out the newest valid state. Returns false if there is none. */
bool checkpoint_load(const struct checkpoint *cp, struct baton_state *state);

#endif
