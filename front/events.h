/* The front's event log: a fixed ring, also echoed to stderr. */
#ifndef BATON_FRONT_EVENTS_H
#define BATON_FRONT_EVENTS_H

#include "baton/protocol.h"

void events_init(void);
void events_add(enum baton_lane_id lane, enum baton_event_type type, uint64_t seq,
                const char *format, ...) __attribute__((format(printf, 4, 5)));
/* Copy the newest events with id > since, oldest first. Returns how many. */
uint32_t events_since(uint64_t since, struct baton_event *out, uint32_t cap);

#endif
