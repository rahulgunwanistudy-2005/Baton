/* The upgrade protocol: start, seed, shadow, gate, cut over, probation, commit. */
#ifndef BATON_FRONT_UPGRADE_H
#define BATON_FRONT_UPGRADE_H

#include "lane.h"

/* Thread body: runs a lane's upgrades, checkpoints its state, revives a dead backend. */
void *upgrade_run(void *lane);

/* Queue a command. Returns 0, or -EBUSY while another is running. */
int upgrade_command(struct lane *l, const struct baton_ctl *command);

#endif
