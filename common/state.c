#include "state.h"

#include <stdatomic.h>

uint32_t crc32_of(const void *data, size_t len, uint32_t seed)
{
    const uint8_t *p = data;
    uint32_t crc = ~seed;

    while (len-- > 0) {
        crc ^= *p++;
        for (int bit = 0; bit < 8; bit++) {
            crc = crc >> 1 ^ (0xEDB88320u & -(crc & 1u));
        }
    }
    return ~crc;
}

static uint32_t state_crc(const struct baton_state *state)
{
    uint32_t crc = crc32_of(&state->schema, sizeof(state->schema), 0);
    crc = crc32_of(&state->len, sizeof(state->len), crc);
    crc = crc32_of(&state->seq, sizeof(state->seq), crc);
    return crc32_of(state->data, state->len, crc);
}

void state_seal(struct baton_state *state)
{
    state->crc = state_crc(state);
}

bool state_valid(const struct baton_state *state)
{
    return state->len <= BATON_STATE_MAX && state->schema != 0 &&
           state->crc == state_crc(state);
}

void checkpoint_store(struct checkpoint *cp, const struct baton_state *state)
{
    const uint32_t next = atomic_load(&cp->newest) ^ 1u;
    cp->slot[next & 1u] = *state;
    atomic_store(&cp->newest, next & 1u);
}

bool checkpoint_load(const struct checkpoint *cp, struct baton_state *state)
{
    const uint32_t newest = atomic_load(&cp->newest) & 1u;
    for (uint32_t i = 0; i < 2; i++) {
        *state = cp->slot[newest ^ i];
        if (state_valid(state)) {
            return true;
        }
    }
    return false;
}
