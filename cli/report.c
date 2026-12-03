#include "report.h"

#include <inttypes.h>
#include <stdio.h>

static const char *const LANE_TITLES[LANE_COUNT] = {"Controller", "Actuator driver"};

const char *baton_phase_name(uint32_t phase)
{
    static const char *const names[] = {"steady",    "shadow", "cutover",
                                        "probation", "revive", "down"};
    return phase < sizeof(names) / sizeof(names[0]) ? names[phase] : "unknown";
}

void report_summary(const struct baton_status *status, const struct loop_stats *loop,
                    const struct plant_sample *plant)
{
    for (int i = 0; i < LANE_COUNT; i++) {
        const struct baton_lane_status *l = &status->lane[i];
        printf("%-16s %-20s %-10s", LANE_TITLES[i], l->active, baton_phase_name(l->phase));
        printf(" requests %" PRIu64 ", dropped %" PRIu64 ", swaps %" PRIu64
               ", rollbacks %" PRIu64 ", rejected %" PRIu64 "\n",
               l->requests, l->dropped, l->swaps, l->rollbacks, l->rejects);
    }
    if (loop != NULL) {
        printf("%-16s deadlines met %" PRIu64 " of %" PRIu64 ", errors %" PRIu64 "\n",
               "Control loop", loop->ticks - loop->missed, loop->ticks, loop->errors);
    }
    if (plant != NULL) {
        printf("%-16s falls %" PRIu64 " after %" PRIu64 " pushes\n", "Pole", plant->falls,
               plant->pushes);
    }
}

void report_print(const struct baton_status *status, const struct loop_stats *loop,
                  const struct plant_sample *plant)
{
    const uint64_t uptime_ms = (status->now_ns - status->start_ns) / 1000000;

    printf("# Baton report\n\nUptime: %" PRIu64 ".%" PRIu64 " s\n", uptime_ms / 1000,
           uptime_ms % 1000 / 100);
    printf("\n## Machine\n\n| Measure | Count |\n|---|---|\n");
    if (plant != NULL) {
        printf("| Times the pole was pushed | %" PRIu64 " |\n", plant->pushes);
        printf("| Times the pole fell | %" PRIu64 " |\n", plant->falls);
    }
    if (loop != NULL) {
        printf("| Deadlines | %" PRIu64 " |\n", loop->ticks);
        printf("| Deadlines missed | %" PRIu64 " |\n", loop->missed);
        printf("| Requests that returned an error | %" PRIu64 " |\n", loop->errors);
    }
    printf("\n## Lanes\n\n| Measure | %s | %s |\n|---|---|---|\n", LANE_TITLES[0],
           LANE_TITLES[1]);
    const struct baton_lane_status *c = &status->lane[0], *a = &status->lane[1];
    printf("| Active version | %s | %s |\n", c->active, a->active);
#define ROW(title, field)                                                                      \
    printf("| " title " | %" PRIu64 " | %" PRIu64 " |\n", c->field, a->field)
    ROW("Requests", requests);
    ROW("Requests dropped", dropped);
    ROW("Requests that waited through a swap", held);
    ROW("Swaps", swaps);
    ROW("Rejected in shadow", rejects);
    ROW("Rolled back", rollbacks);
    ROW("Restarted from checkpoint", revives);
    ROW("Longest swap (ns)", max_swap_ns);
#undef ROW
    printf("\n## Recent events\n\n");
    for (uint32_t i = 0; i < status->event_count; i++) {
        const struct baton_event *e = &status->events[i];
        const uint64_t ms = (e->time_ns - status->start_ns) / 1000000;
        printf("- %" PRIu64 ".%03" PRIu64 " s: %s\n", ms / 1000, ms % 1000, e->text);
    }
}
