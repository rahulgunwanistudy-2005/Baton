#define BATON_COMPONENT "front"

#include "events.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "log.h"
#include "os.h"

#define RING 128

static struct {
    pthread_mutex_t lock;
    uint64_t last_id;
    struct baton_event ring[RING];
} events;

void events_init(void)
{
    os_mutex_init(&events.lock);
}

void events_add(enum baton_lane_id lane, enum baton_event_type type, uint64_t seq,
                const char *format, ...)
{
    struct baton_event event = {
        .time_ns = os_now_ns(), .seq = seq, .lane = lane, .type = type};
    va_list args;

    va_start(args, format);
    vsnprintf(event.text, sizeof(event.text), format, args);
    va_end(args);

    pthread_mutex_lock(&events.lock);
    event.id = ++events.last_id;
    events.ring[event.id % RING] = event;
    pthread_mutex_unlock(&events.lock);
    LOG("%s", event.text);
}

uint32_t events_since(uint64_t since, struct baton_event *out, uint32_t cap)
{
    uint32_t n = 0;

    pthread_mutex_lock(&events.lock);
    if (events.last_id > since + cap) {
        since = events.last_id - cap;
    }
    while (since < events.last_id) {
        out[n++] = events.ring[++since % RING];
    }
    pthread_mutex_unlock(&events.lock);
    return n;
}
