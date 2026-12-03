/* Human-readable views of the front's status. */
#ifndef BATON_CLI_REPORT_H
#define BATON_CLI_REPORT_H

#include "baton/protocol.h"

const char *baton_phase_name(uint32_t phase);
/* `loop` is NULL if no control loop is running, `plant` if there is no plant. */
void report_summary(const struct baton_status *status, const struct loop_stats *loop,
                    const struct plant_sample *plant);
void report_print(const struct baton_status *status, const struct loop_stats *loop,
                  const struct plant_sample *plant);

#endif
