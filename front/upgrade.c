#define BATON_COMPONENT "front"

#include "upgrade.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "events.h"
#include "log.h"
#include "os.h"

#define UPGRADE_PRIORITY 20
#define HEARTBEAT_NS (100 * NS_PER_MS)
#define SHADOW_TIMEOUT_NS (250 * NS_PER_MS)
#define POP_TIMEOUT_NS (100 * NS_PER_MS)
#define REVIVE_ATTEMPTS 3
#define RETRY_NS (500 * NS_PER_MS)
#define SOAK_SPACING_NS (4 * NS_PER_MS)

/* ---- Status ------------------------------------------------------------------------- */

static void set_phase(struct lane *l, enum baton_phase phase, const struct proc *other)
{
    char active[BATON_NAME_MAX];

    pthread_mutex_lock(&l->lock);
    memcpy(active, l->active->version, sizeof(active));
    pthread_mutex_unlock(&l->lock);

    pthread_mutex_lock(&l->status_lock);
    l->status.phase = phase;
    l->status.streak = 0;
    memcpy(l->status.active, active, sizeof(active));
    memset(l->status.other, 0, sizeof(l->status.other));
    if (other != NULL) {
        memcpy(l->status.other, other->version, sizeof(l->status.other));
    }
    if (phase != PHASE_SHADOW) {
        l->status.ghost_live = 0;
    }
    pthread_mutex_unlock(&l->status_lock);
}

static void count_rejection(struct lane *l)
{
    pthread_mutex_lock(&l->status_lock);
    l->status.rejects++;
    pthread_mutex_unlock(&l->status_lock);
}

static bool upgrade_interrupted(struct lane *l, const char **why)
{
    pthread_mutex_lock(&l->lock);
    const bool dead = l->active_dead, cancelled = l->cancel;
    pthread_mutex_unlock(&l->lock);
    *why = dead ? "the active version failed" : "cancelled by the operator";
    return dead || cancelled;
}

static void mark_active_dead(struct lane *l)
{
    pthread_mutex_lock(&l->lock);
    l->on_hold = l->active_dead = true;
    pthread_mutex_unlock(&l->lock);
}

/* ---- Cutover -------------------------------------------------------------------------- */

/*
 * A request to the active version queues behind its clients' requests unless it has their
 * priority. Below them, a loaded system makes a healthy version look dead.
 */
static void run_at_client_priority(const struct lane *l)
{
    os_set_priority(l->client_priority > UPGRADE_PRIORITY ? l->client_priority
                                                          : UPGRADE_PRIORITY);
}

/*
 * Move state from the active version to `next` and route to it. Clients that arrive in
 * between stay reply-blocked and are answered by `next`. If any step fails, routing is
 * unchanged and they are answered by the old version.
 */
static int cut_over(struct lane *l, struct proc *next, struct proc *standby)
{
    struct baton_state state;

    /* Run at the priority of the clients we are about to make wait. */
    run_at_client_priority(l);
    const uint64_t start = os_cycles_ns();
    lane_hold(l);
    int rc = proc_export(l->active->aux_conn, &state, l->config.call_timeout_ns);
    if (rc == 0) {
        rc = proc_import(next->aux_conn, &state, l->config.call_timeout_ns);
    }
    if (rc == 0) {
        lane_route(l, next, standby);
    }
    lane_release(l);
    const uint64_t elapsed = os_cycles_ns() - start;
    os_set_priority(UPGRADE_PRIORITY);

    if (rc == 0) {
        checkpoint_store(l->checkpoint, &state);
        pthread_mutex_lock(&l->status_lock);
        l->status.swaps++;
        l->status.last_swap_ns = elapsed;
        if (elapsed > l->status.max_swap_ns) {
            l->status.max_swap_ns = elapsed;
        }
        pthread_mutex_unlock(&l->status_lock);
    }
    return rc;
}

/* ---- Shadow --------------------------------------------------------------------------- */

struct shadow {
    struct lane *lane;
    struct proc *candidate;
    struct proc *twin; /* second instance that flies the ghost; NULL for drivers */
    struct envelope envelope;
    struct ghost ghost;
    int32_t tolerance;
};

static struct verdict failed_call(int rc)
{
    struct verdict v = {.pass = false};
    snprintf(v.why, sizeof(v.why), "%s",
             rc == -ETIMEDOUT ? "stopped answering"
             : rc == -ESRCH   ? "crashed"
                              : strerror(-rc));
    return v;
}

static struct verdict fly_ghost(struct shadow *s, const struct mirror_entry *entry,
                                const struct ctl_input *live)
{
    struct baton_reply reply;
    struct ctl_output out;

    if (!s->ghost.live) {
        ghost_start(&s->ghost, live);
    }
    const struct ctl_input in = ghost_input(&s->ghost, live);
    const int rc = proc_handle(s->twin->aux_conn, entry->seq, &in, sizeof(in), &reply,
                               SHADOW_TIMEOUT_NS);
    if (rc != 0) {
        return failed_call(rc);
    }
    memcpy(&out, reply.payload, sizeof(out));
    return ghost_step(&s->ghost, out.force, live->dt);
}

static struct verdict judge_one(struct shadow *s, const struct mirror_entry *entry)
{
    struct baton_reply reply;
    const int rc = proc_handle(s->candidate->aux_conn, entry->seq, entry->in, entry->in_len,
                               &reply, SHADOW_TIMEOUT_NS);
    if (rc != 0) {
        return failed_call(rc);
    }
    if (s->lane->config.id == LANE_ACTUATOR) {
        return judge_driver(&entry->active, &reply, s->tolerance);
    }
    struct ctl_input live;
    memcpy(&live, entry->in, sizeof(live));
    struct verdict verdict = judge_envelope(&s->envelope, &live, &reply);
    if (verdict.pass) {
        verdict = fly_ghost(s, entry, &live);
    }
    pthread_mutex_lock(&s->lane->status_lock);
    memcpy(&s->lane->status.other_output, reply.payload, sizeof(double));
    s->lane->status.ghost_live = s->ghost.live;
    s->lane->status.ghost_x = s->ghost.state.x;
    s->lane->status.ghost_theta = s->ghost.state.theta;
    pthread_mutex_unlock(&s->lane->status_lock);
    return verdict;
}

/* Replay live traffic into the candidate until it passes the gate. */
static bool pass_gate(struct shadow *s, uint64_t base_seq)
{
    struct lane *l = s->lane;
    struct mirror_entry entry = {.seq = base_seq};
    struct verdict verdict = {.pass = true};
    const char *why;

    for (uint32_t streak = 0; streak < l->config.gate;) {
        if (upgrade_interrupted(l, &why)) {
            verdict = (struct verdict){.pass = false};
            snprintf(verdict.why, sizeof(verdict.why), "%s", why);
        } else if (mirror_overflowed(&l->mirror)) {
            verdict = (struct verdict){.why = "too slow to keep up with live traffic"};
        } else if (!mirror_pop(&l->mirror, &entry, POP_TIMEOUT_NS) || entry.seq <= base_seq) {
            continue; /* idle lane, or already part of the imported state */
        } else {
            verdict = judge_one(s, &entry);
        }
        if (!verdict.pass) {
            count_rejection(l);
            events_add(l->config.id, EVENT_REJECTED, entry.seq,
                       "%s rejected in shadow at request #%llu: %s", s->candidate->version,
                       (unsigned long long)entry.seq, verdict.why);
            return false;
        }
        streak++;
        pthread_mutex_lock(&l->status_lock);
        l->status.streak = streak;
        pthread_mutex_unlock(&l->status_lock);
    }
    return true;
}

/* ---- Probation ------------------------------------------------------------------------ */

/* Keep the old version warm on live traffic until the new one has proven itself. */
static bool survive_probation(struct lane *l, struct proc *old)
{
    struct mirror_entry entry;

    for (uint32_t passed = 0; passed < l->config.probation;) {
        pthread_mutex_lock(&l->lock);
        if (l->cancel && !l->failed_over) {
            lane_fail_over(l, "operator request");
        }
        const bool failed_over = l->failed_over;
        pthread_mutex_unlock(&l->lock);
        if (failed_over) {
            return false;
        }
        if (!mirror_pop(&l->mirror, &entry, POP_TIMEOUT_NS)) {
            continue;
        }
        const int rc = proc_handle(old->aux_conn, entry.seq, entry.in, entry.in_len,
                                   &(struct baton_reply){0}, SHADOW_TIMEOUT_NS);
        if (rc != 0 && rc != -EALREADY) {
            LOG("standby %s: %s", old->version, strerror(-rc));
            return true; /* nothing left to fall back to; commit */
        }
        passed++;
        pthread_mutex_lock(&l->status_lock);
        l->status.streak = passed;
        pthread_mutex_unlock(&l->status_lock);
    }
    return true;
}

/* Drop the standby. Returns the process that is no longer routed to. */
static struct proc *retire(struct lane *l)
{
    pthread_mutex_lock(&l->lock);
    struct proc *unused = l->standby;
    l->standby = NULL;
    l->failed_over = false;
    pthread_mutex_unlock(&l->lock);
    return unused;
}

static void discard(struct proc *p)
{
    if (p != NULL) {
        proc_stop(p);
        free(p);
    }
}

/* ---- Deploy --------------------------------------------------------------------------- */

static struct proc *start(struct lane *l, const char *version)
{
    struct proc *p = calloc(1, sizeof(*p));
    const int rc = p != NULL ? proc_start(p, l->config.backend_dir, version) : -ENOMEM;

    if (rc != 0) {
        events_add(l->config.id, EVENT_FAILED, l->seq, "cannot start %s: %s", version,
                   strerror(-rc));
        free(p);
        return NULL;
    }
    return p;
}

/* Copy the active state into the shadow processes and begin mirroring from that point. */
static int seed(struct lane *l, struct proc *candidate, struct proc *twin, uint64_t *base_seq)
{
    struct baton_state state;

    mirror_open(&l->mirror);
    int rc = proc_export(l->active->aux_conn, &state, SHADOW_TIMEOUT_NS);
    if (rc == 0) {
        rc = proc_import(candidate->aux_conn, &state, SHADOW_TIMEOUT_NS);
    }
    if (rc == 0 && twin != NULL) {
        rc = proc_import(twin->aux_conn, &state, SHADOW_TIMEOUT_NS);
    }
    *base_seq = state.seq;
    return rc;
}

static void deploy(struct lane *l, const struct baton_ctl *command)
{
    const bool force = command->flags & DEPLOY_FORCE;
    const bool wants_twin = !force && l->config.id == LANE_CONTROLLER;
    struct proc *candidate = start(l, command->version);
    struct proc *twin = candidate != NULL && wants_twin ? start(l, command->version) : NULL;
    uint64_t base_seq;

    if (candidate == NULL || (wants_twin && twin == NULL)) {
        discard(candidate);
        return;
    }
    events_add(l->config.id, EVENT_DEPLOY, l->seq, "%s %s", command->version,
               force ? "forced: shadow gate skipped" : "started in shadow");
    set_phase(l, PHASE_SHADOW, candidate);

    int rc = seed(l, candidate, twin, &base_seq);
    if (rc != 0) {
        count_rejection(l);
        events_add(l->config.id, EVENT_REJECTED, l->seq, "%s rejected: state handover: %s",
                   candidate->version, strerror(-rc));
        goto out;
    }
    struct shadow shadow = {.lane = l,
                            .candidate = candidate,
                            .twin = twin,
                            .tolerance = command->arg};
    if (!force && !pass_gate(&shadow, base_seq)) {
        goto out;
    }

    struct proc *old = l->active;
    set_phase(l, PHASE_CUTOVER, candidate);
    rc = cut_over(l, candidate, old);
    if (rc != 0) {
        count_rejection(l);
        events_add(l->config.id, EVENT_REJECTED, l->seq, "%s rejected at cutover: %s",
                   candidate->version, strerror(-rc));
        goto out;
    }
    events_add(l->config.id, EVENT_PROMOTED, l->seq, "%s is live, %s stays warm",
               candidate->version, old->version);
    set_phase(l, PHASE_PROBATION, old);

    const bool survived = survive_probation(l, old);
    struct proc *unused = retire(l);
    if (survived && unused == old) {
        pthread_mutex_lock(&l->lock);
        memcpy(l->previous, old->version, sizeof(l->previous));
        pthread_mutex_unlock(&l->lock);
        events_add(l->config.id, EVENT_COMMITTED, l->seq, "%s committed, %s retired",
                   candidate->version, old->version);
    }
    candidate = unused;
out:
    mirror_close(&l->mirror);
    discard(twin);
    discard(candidate);
}

/* ---- Soak, revive, heartbeat ---------------------------------------------------------- */

static void soak(struct lane *l, const struct baton_ctl *command)
{
    struct proc *spare = start(l, command->version);
    int done = 0;

    if (spare == NULL) {
        return;
    }
    events_add(l->config.id, EVENT_DEPLOY, l->seq, "soak: %d swaps between %s and %s",
               command->arg, l->active->version, spare->version);
    set_phase(l, PHASE_CUTOVER, spare);
    struct verdict stop = {.pass = true};
    while (done < command->arg) {
        struct proc *old = l->active;
        const char *why;
        if (upgrade_interrupted(l, &why)) {
            snprintf(stop.why, sizeof(stop.why), "%s", why);
            stop.pass = false;
            break;
        }
        const int rc = cut_over(l, spare, NULL);
        if (rc != 0) {
            stop = failed_call(rc);
            break;
        }
        spare = old;
        done++;
        os_sleep_ns(SOAK_SPACING_NS);
    }
    if (stop.pass) {
        events_add(l->config.id, EVENT_SOAKED, l->seq, "soak: %d of %d swaps completed", done,
                   command->arg);
    } else {
        events_add(l->config.id, EVENT_FAILED, l->seq, "soak stopped after %d of %d swaps: %s",
                   done, command->arg, stop.why);
    }
    discard(spare);
}

/* Restart the version that died, from the last checkpoint, then answer whoever waited. */
static void revive(struct lane *l)
{
    set_phase(l, PHASE_REVIVE, NULL);
    for (int attempt = 0; attempt < REVIVE_ATTEMPTS; attempt++) {
        struct proc *fresh = start(l, l->active->version);
        struct baton_state state = {0};
        if (fresh == NULL) {
            continue;
        }
        if (checkpoint_load(l->checkpoint, &state) &&
            proc_import(fresh->aux_conn, &state, SHADOW_TIMEOUT_NS) != 0) {
            LOG("%s refused the checkpoint; starting clean", fresh->version);
        }
        struct proc *dead = l->active;
        lane_route(l, fresh, NULL);
        events_add(l->config.id, EVENT_REVIVED, l->seq, "%s restarted from checkpoint #%llu",
                   fresh->version, (unsigned long long)state.seq);
        lane_release(l);
        discard(dead);

        pthread_mutex_lock(&l->status_lock);
        l->status.revives++;
        pthread_mutex_unlock(&l->status_lock);
        return;
    }
    set_phase(l, PHASE_DOWN, NULL);
    lane_fail_waiting(l, EIO);
    events_add(l->config.id, EVENT_FAILED, l->seq, "%s could not be restarted",
               l->active->version);
    os_sleep_ns(RETRY_NS);
}

/* One export serves as both liveness check and checkpoint. */
static void heartbeat(struct lane *l)
{
    struct baton_state state;

    run_at_client_priority(l);
    const int rc = proc_export(l->active->aux_conn, &state, SHADOW_TIMEOUT_NS);
    os_set_priority(UPGRADE_PRIORITY);
    if (rc == 0) {
        checkpoint_store(l->checkpoint, &state);
    } else {
        mark_active_dead(l);
    }
}

void *upgrade_run(void *lane)
{
    struct lane *l = lane;
    struct baton_ctl command;

    os_set_priority(UPGRADE_PRIORITY);
    set_phase(l, PHASE_STEADY, NULL);
    for (;;) {
        pthread_mutex_lock(&l->lock);
        if (l->command.op == 0 && !l->active_dead) {
            os_cond_wait(&l->wake, &l->lock, HEARTBEAT_NS);
        }
        command = l->command;
        const bool dead = l->active_dead;
        pthread_mutex_unlock(&l->lock);

        if (dead) {
            revive(l);
        } else if (command.op == CTL_DEPLOY) {
            deploy(l, &command);
        } else if (command.op == CTL_SOAK) {
            soak(l, &command);
        } else {
            heartbeat(l);
            continue;
        }
        pthread_mutex_lock(&l->lock);
        if (!dead) {
            l->command.op = 0;
            l->cancel = false;
        }
        const bool still_dead = l->active_dead;
        pthread_mutex_unlock(&l->lock);
        if (!still_dead) {
            set_phase(l, PHASE_STEADY, NULL);
        }
    }
}

int upgrade_command(struct lane *l, const struct baton_ctl *command)
{
    int rc = 0;

    pthread_mutex_lock(&l->lock);
    if (command->op == CTL_ROLLBACK && l->command.op != 0) {
        l->cancel = true;
    } else if (command->op == CTL_ROLLBACK && l->previous[0] == '\0') {
        rc = -ENOENT;
    } else if (command->op == CTL_ROLLBACK) {
        /* Already committed: bring the retired version back, without a shadow run. */
        l->command = (struct baton_ctl){.op = CTL_DEPLOY, .flags = DEPLOY_FORCE};
        memcpy(l->command.version, l->previous, sizeof(l->previous));
        pthread_cond_signal(&l->wake);
    } else if (l->command.op != 0) {
        rc = -EBUSY;
    } else {
        l->command = *command;
        l->cancel = false;
        pthread_cond_signal(&l->wake);
    }
    pthread_mutex_unlock(&l->lock);
    return rc;
}
