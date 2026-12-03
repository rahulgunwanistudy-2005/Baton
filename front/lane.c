#define BATON_COMPONENT "front"

#include "lane.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "events.h"
#include "log.h"
#include "os.h"

int lane_init(struct lane *l, const struct lane_config *config)
{
    *l = (struct lane){.config = *config, .sink_conn = -1};
    os_mutex_init(&l->lock);
    os_mutex_init(&l->status_lock);
    os_cond_init(&l->wake);
    mirror_init(&l->mirror);
    l->status.gate = config->gate;
    if (config->id == LANE_ACTUATOR) {
        l->sink_conn = ipc_open_waiting(BATON_PATH_PLANT);
    }
    /* A checkpoint from an earlier run describes a machine that has since moved on. */
    os_shm_unlink(config->checkpoint_name);
    l->checkpoint = os_shm_map(config->checkpoint_name, sizeof(*l->checkpoint), 1);
    return l->checkpoint != NULL ? 0 : -ENOMEM;
}

static struct verdict check_output(struct lane *l, const struct held_request *h,
                                   const struct baton_reply *rep)
{
    if (l->config.id == LANE_ACTUATOR) {
        return judge_driver_range(rep);
    }
    struct ctl_input in;
    memcpy(&in, h->payload, sizeof(in));
    return judge_envelope(&l->envelope, &in, rep);
}

/* The only way an actuator output reaches the machine. Backends have no path to it. */
static int commit_output(struct lane *l, const struct baton_reply *rep)
{
    if (l->sink_conn < 0) {
        return 0;
    }
    struct act_output out;
    memcpy(&out, rep->payload, sizeof(out));
    const struct plant_request write = {.op = PLANT_OP_WRITE, .value = out.counts};
    return (int)ipc_call(l->sink_conn, &write, sizeof(write), NULL, 0, 0);
}

static bool means_backend_died(int rc)
{
    return rc == -ESRCH || rc == -EBADF || rc == -ETIMEDOUT;
}

bool lane_fail_over(struct lane *l, const char *why)
{
    if (l->standby == NULL) {
        return false;
    }
    events_add(l->config.id, EVENT_ROLLED_BACK, l->seq, "%s rolled back to %s at #%llu: %s",
               l->active->version, l->standby->version, (unsigned long long)l->seq, why);
    struct proc *bad = l->active;
    l->active = l->standby;
    l->standby = bad; /* reaped by the upgrade thread */
    l->failed_over = true;
    l->envelope.primed = false;
    pthread_cond_signal(&l->wake);

    pthread_mutex_lock(&l->status_lock);
    l->status.rollbacks++;
    pthread_mutex_unlock(&l->status_lock);
    return true;
}

static int call_active(struct lane *l, const struct held_request *h, struct baton_reply *rep)
{
    return proc_handle(l->active->data_conn, l->seq, h->payload, h->len, rep,
                       l->config.call_timeout_ns);
}

/*
 * Get an answer, using the warm standby if the active version fails. The client is
 * reply-blocked throughout and cannot tell that this happened.
 */
static int obtain_reply(struct lane *l, const struct held_request *h, struct baton_reply *rep)
{
    int rc = call_active(l, h, rep);
    const bool on_probation = l->standby != NULL && !l->failed_over;

    if (!on_probation) {
        if (rc == 0) {
            check_output(l, h, rep); /* keep the envelope's history current */
        }
        return rc;
    }
    const struct verdict verdict =
        rc == 0 ? check_output(l, h, rep) : (struct verdict){.why = ""};
    if (verdict.pass) {
        return 0;
    }
    const char *why = rc == 0 ? verdict.why : rc == -ETIMEDOUT ? "stopped answering" : "crashed";
    if (rc != 0 && !means_backend_died(rc)) {
        /* It refused the request. Blame the version only if the old one accepts it. */
        struct baton_reply second;
        if (proc_handle(l->standby->data_conn, l->seq, h->payload, h->len, &second,
                        l->config.call_timeout_ns) != 0) {
            return rc;
        }
        lane_fail_over(l, "refused a valid request");
        *rep = second;
        return 0;
    }
    lane_fail_over(l, why);
    return call_active(l, h, rep);
}

static void park(struct lane *l, const struct held_request *h)
{
    if (l->held_count == HELD_MAX) {
        ipc_fail(h->rcvid, EAGAIN);
        pthread_mutex_lock(&l->status_lock);
        l->status.requests++;
        l->status.dropped++;
        pthread_mutex_unlock(&l->status_lock);
        return;
    }
    l->held[l->held_count++] = *h;
}

static void serve(struct lane *l, const struct held_request *h, bool was_held)
{
    struct mirror_entry entry = {.seq = ++l->seq, .in_len = h->len};
    int rc = obtain_reply(l, h, &entry.active);

    if (means_backend_died(rc)) {
        /* Nothing can answer. Keep the client waiting while the version is restarted. */
        l->on_hold = l->active_dead = true;
        park(l, h);
        pthread_cond_signal(&l->wake);
        return;
    }
    if (rc == 0) {
        rc = commit_output(l, &entry.active);
    }
    if (rc == 0) {
        ipc_reply(h->rcvid, entry.active.payload, entry.active.len);
        memcpy(entry.in, h->payload, h->len);
        mirror_push(&l->mirror, &entry);
    } else {
        ipc_fail(h->rcvid, -rc);
    }

    pthread_mutex_lock(&l->status_lock);
    l->status.requests++;
    l->status.replied += rc == 0;
    l->status.dropped += rc != 0;
    l->status.held += was_held;
    if (rc == 0 && l->config.id == LANE_CONTROLLER) {
        memcpy(&l->status.output, entry.active.payload, sizeof(l->status.output));
    }
    pthread_mutex_unlock(&l->status_lock);
}

static void on_message(void *ctx, const struct ipc_message *msg)
{
    struct lane *l = ctx;
    const struct baton_request *req = msg->data;

    if (msg->len != sizeof(*req) || req->op != BATON_OP_HANDLE ||
        req->len > BATON_PAYLOAD_MAX) {
        ipc_fail(msg->rcvid, EBADMSG);
        return;
    }
    struct held_request h = {.rcvid = msg->rcvid, .len = req->len};
    memcpy(h.payload, req->payload, req->len);

    pthread_mutex_lock(&l->lock);
    l->client_priority = msg->priority;
    if (l->on_hold) {
        park(l, &h);
    } else {
        serve(l, &h, false);
    }
    pthread_mutex_unlock(&l->lock);
}

static int on_cancel(void *ctx, ipc_rcvid rcvid)
{
    struct lane *l = ctx;
    int found = 0;

    pthread_mutex_lock(&l->lock);
    for (uint32_t i = 0; i < l->held_count && !found; i++) {
        if (l->held[i].rcvid == rcvid) {
            l->held_count--;
            memmove(&l->held[i], &l->held[i + 1],
                    (l->held_count - i) * sizeof(l->held[0]));
            found = 1;
        }
    }
    pthread_mutex_unlock(&l->lock);
    if (found) {
        ipc_fail(rcvid, EINTR);
    }
    return found;
}

void *lane_serve(void *lane)
{
    struct lane *l = lane;
    const struct ipc_service service = {on_message, on_cancel, l, 0660};
    const int rc = ipc_serve(l->config.path, &service);

    LOG("cannot serve %s: %s", l->config.path, strerror(-rc));
    _Exit(1);
}

void lane_hold(struct lane *l)
{
    pthread_mutex_lock(&l->lock);
    l->on_hold = true;
    pthread_mutex_unlock(&l->lock);
}

void lane_route(struct lane *l, struct proc *active, struct proc *standby)
{
    pthread_mutex_lock(&l->lock);
    l->active = active;
    l->standby = standby;
    l->failed_over = false;
    l->active_dead = false;
    pthread_mutex_unlock(&l->lock);
}

void lane_release(struct lane *l)
{
    pthread_mutex_lock(&l->lock);
    l->on_hold = false;
    const uint32_t count = l->held_count;
    struct held_request waiting[HELD_MAX];
    memcpy(waiting, l->held, count * sizeof(waiting[0]));
    l->held_count = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (l->on_hold) {
            park(l, &waiting[i]); /* the backend died again part-way through */
        } else {
            serve(l, &waiting[i], true);
        }
    }
    pthread_mutex_unlock(&l->lock);
}

void lane_fail_waiting(struct lane *l, int error)
{
    pthread_mutex_lock(&l->lock);
    const uint32_t count = l->held_count;
    for (uint32_t i = 0; i < count; i++) {
        ipc_fail(l->held[i].rcvid, error);
    }
    l->held_count = 0;
    pthread_mutex_unlock(&l->lock);

    pthread_mutex_lock(&l->status_lock);
    l->status.requests += count;
    l->status.dropped += count;
    pthread_mutex_unlock(&l->status_lock);
}

void lane_status(struct lane *l, struct baton_lane_status *out)
{
    pthread_mutex_lock(&l->status_lock);
    *out = l->status;
    pthread_mutex_unlock(&l->status_lock);
}
