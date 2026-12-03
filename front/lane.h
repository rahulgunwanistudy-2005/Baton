/*
 * A lane is one upgradable service: a public path, the backend that answers it, and the
 * upgrade in progress, if any.
 *
 * Two threads share a lane. The lane thread answers clients. The upgrade thread starts,
 * verifies, swaps and stops backend processes; only it creates or destroys a struct proc.
 * `lock` guards routing and is held for the whole of a request, so taking it means no
 * request is in flight.
 */
#ifndef BATON_FRONT_LANE_H
#define BATON_FRONT_LANE_H

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>

#include "baton/protocol.h"
#include "ipc.h"
#include "judge.h"
#include "mirror.h"
#include "proc.h"
#include "state.h"

#define HELD_MAX 32

struct lane_config {
    enum baton_lane_id id;
    const char *path;
    const char *backend_dir;
    const char *initial_version;
    const char *checkpoint_name;
    uint32_t gate;            /* consecutive passes before cutover */
    uint32_t probation;       /* requests before the old version is retired */
    uint64_t call_timeout_ns; /* how long a backend may take to answer */
};

/* A client request parked while the lane is on hold. The client stays reply-blocked. */
struct held_request {
    ipc_rcvid rcvid;
    uint32_t len;
    uint8_t payload[BATON_PAYLOAD_MAX];
};

struct lane {
    struct lane_config config;
    int sink_conn; /* where the actuator lane commits outputs; -1 for none */

    pthread_mutex_t lock;
    pthread_cond_t wake; /* upgrade thread: command, fail-over or dead backend */
    struct proc *active;
    struct proc *standby; /* warm previous version during probation */
    bool on_hold;
    bool active_dead;
    bool failed_over;
    _Atomic int client_priority;
    _Atomic uint64_t seq;
    struct envelope envelope;
    struct held_request held[HELD_MAX];
    uint32_t held_count;
    struct baton_ctl command; /* op 0: none */
    bool cancel;
    char previous[BATON_NAME_MAX]; /* last version retired, for a late rollback */

    pthread_mutex_t status_lock;
    struct baton_lane_status status;

    struct mirror mirror;
    struct checkpoint *checkpoint;
};

int lane_init(struct lane *l, const struct lane_config *config);
/* Thread body: serve the lane's public path. */
void *lane_serve(void *lane);

/* Stop answering. On return no request is in flight; new clients wait reply-blocked. */
void lane_hold(struct lane *l);
/* Answer everyone who waited, in order, then resume. */
void lane_release(struct lane *l);
/* Give up on everyone who is waiting. */
void lane_fail_waiting(struct lane *l, int error);
/* Only while on hold. */
void lane_route(struct lane *l, struct proc *active, struct proc *standby);
/* Make the standby active again. Returns false if there is none. */
bool lane_fail_over(struct lane *l, const char *why);

void lane_status(struct lane *l, struct baton_lane_status *out);

#endif
