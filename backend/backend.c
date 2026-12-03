#include "baton/backend.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "baton/protocol.h"
#include "ipc.h"
#include "os.h"
#include "state.h"

#define WATCHER_PRIORITY 5

struct server {
    const struct baton_backend *backend;
    uint64_t seq; /* last request handled, or included in the imported state */
};

static void handle(struct server *s, const struct ipc_message *msg)
{
    const struct baton_request *req = msg->data;
    struct baton_reply rep = {0};

    if (msg->len < sizeof(*req) || req->len > BATON_PAYLOAD_MAX) {
        ipc_fail(msg->rcvid, EBADMSG);
        return;
    }
    if (req->seq <= s->seq) {
        ipc_fail(msg->rcvid, EALREADY); /* a late mirrored copy; the state already has it */
        return;
    }
    const int n = s->backend->handle(s->backend->self, req->payload, req->len, rep.payload,
                                     sizeof(rep.payload));
    if (n < 0) {
        ipc_fail(msg->rcvid, -n);
        return;
    }
    s->seq = req->seq;
    rep.len = (uint32_t)n;
    ipc_reply(msg->rcvid, &rep, sizeof(rep));
}

static void export_state(struct server *s, const struct ipc_message *msg)
{
    struct baton_state state = {.schema = s->backend->schema, .seq = s->seq};
    const int n = s->backend->export_state(s->backend->self, state.data, sizeof(state.data));

    if (n < 0) {
        ipc_fail(msg->rcvid, -n);
        return;
    }
    state.len = (uint32_t)n;
    state_seal(&state);
    ipc_reply(msg->rcvid, &state, sizeof(state));
}

static void import_state(struct server *s, const struct ipc_message *msg)
{
    const struct baton_import *in = msg->data;

    if (msg->len < sizeof(*in) || !state_valid(&in->state)) {
        ipc_fail(msg->rcvid, EBADMSG);
        return;
    }
    const int rc = s->backend->import_state(s->backend->self, in->state.schema, in->state.data,
                                            in->state.len);
    if (rc != 0) {
        ipc_fail(msg->rcvid, -rc);
        return;
    }
    s->seq = in->state.seq;
    ipc_reply(msg->rcvid, NULL, 0);
}

static void on_message(void *ctx, const struct ipc_message *msg)
{
    uint32_t op = 0;
    if (msg->len >= sizeof(op)) {
        memcpy(&op, msg->data, sizeof(op));
    }
    switch (op) {
    case BATON_OP_HANDLE:
        handle(ctx, msg);
        break;
    case BATON_OP_EXPORT:
        export_state(ctx, msg);
        break;
    case BATON_OP_IMPORT:
        import_state(ctx, msg);
        break;
    default:
        ipc_fail(msg->rcvid, ENOSYS);
    }
}

/* A backend must not outlive the front that started it. */
static void *exit_with_parent(void *parent)
{
    while (getppid() == (pid_t)(intptr_t)parent) {
        os_sleep_ns(NS_PER_S / 2);
    }
    _Exit(0);
}

int baton_backend_main(const struct baton_backend *backend)
{
    pthread_t watcher;
    os_thread_start(&watcher, WATCHER_PRIORITY, exit_with_parent, (void *)(intptr_t)getppid());

    struct server server = {.backend = backend};
    const struct ipc_service service = {.on_message = on_message, .ctx = &server};
    const int rc = ipc_serve_private(OS_ANNOUNCE_FD, &service);

    fprintf(stderr, "backend: %s\n", strerror(-rc));
    return 1;
}
