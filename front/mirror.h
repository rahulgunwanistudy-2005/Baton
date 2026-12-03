/* Bounded queue of live requests, copied for a shadow without slowing the lane down. */
#ifndef BATON_FRONT_MIRROR_H
#define BATON_FRONT_MIRROR_H

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>

#include "baton/protocol.h"

#define MIRROR_CAPACITY 256

struct mirror_entry {
    uint64_t seq;
    uint32_t in_len;
    uint8_t in[BATON_PAYLOAD_MAX];
    struct baton_reply active; /* what the active version answered */
};

struct mirror {
    pthread_mutex_t lock;
    pthread_cond_t filled;
    bool open;
    bool overflowed;
    uint32_t head, count;
    struct mirror_entry ring[MIRROR_CAPACITY];
};

void mirror_init(struct mirror *m);
void mirror_open(struct mirror *m); /* empties the queue and starts copying */
void mirror_close(struct mirror *m);

/* Never blocks. If the consumer is too slow the entry is dropped and overflow recorded. */
void mirror_push(struct mirror *m, const struct mirror_entry *entry);
/* Returns false on timeout. */
bool mirror_pop(struct mirror *m, struct mirror_entry *entry, uint64_t timeout_ns);
bool mirror_overflowed(struct mirror *m);

#endif
