#include "proc.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "ipc.h"
#include "os.h"
#include "state.h"

#define START_TIMEOUT_NS (2 * NS_PER_S)
/* Backends float to the priority of whoever calls them; this is only their idle level. */
#define BACKEND_PRIORITY 10

int proc_start(struct proc *p, const char *dir, const char *version)
{
    char path[256], address[IPC_ADDRESS_MAX];

    *p = (struct proc){.data_conn = -1, .aux_conn = -1};
    if (version[0] == '\0' || version[0] == '.' || strchr(version, '/') != NULL) {
        return -EINVAL;
    }
    snprintf(p->version, sizeof(p->version), "%s", version);
    if (snprintf(path, sizeof(path), "%s/%s", dir, version) >= (int)sizeof(path)) {
        return -ENAMETOOLONG;
    }
    char *const argv[] = {path, NULL};
    p->pid = os_spawn_server(argv, BACKEND_PRIORITY, address, sizeof(address),
                             START_TIMEOUT_NS);
    if (p->pid < 0) {
        return (int)p->pid;
    }
    p->data_conn = ipc_open(address);
    p->aux_conn = ipc_open(address);
    if (p->data_conn < 0 || p->aux_conn < 0) {
        const int rc = p->data_conn < 0 ? p->data_conn : p->aux_conn;
        proc_stop(p);
        return rc;
    }
    return 0;
}

void proc_stop(struct proc *p)
{
    os_kill(p->pid);
    if (p->data_conn >= 0) {
        ipc_close(p->data_conn);
    }
    if (p->aux_conn >= 0) {
        ipc_close(p->aux_conn);
    }
    *p = (struct proc){.data_conn = -1, .aux_conn = -1};
}

int proc_handle(int conn, uint64_t seq, const void *in, size_t len, struct baton_reply *rep,
                uint64_t timeout_ns)
{
    struct baton_request req = {
        .op = BATON_OP_HANDLE, .len = (uint32_t)len, .seq = seq};

    memcpy(req.payload, in, len);
    const ssize_t n = ipc_call(conn, &req, sizeof(req), rep, sizeof(*rep), timeout_ns);
    if (n < 0) {
        return (int)n;
    }
    return n == sizeof(*rep) && rep->len <= BATON_PAYLOAD_MAX ? 0 : -EBADMSG;
}

int proc_export(int conn, struct baton_state *state, uint64_t timeout_ns)
{
    const struct baton_request req = {.op = BATON_OP_EXPORT};
    const ssize_t n = ipc_call(conn, &req, sizeof(req), state, sizeof(*state), timeout_ns);

    if (n < 0) {
        return (int)n;
    }
    return n == sizeof(*state) && state_valid(state) ? 0 : -EBADMSG;
}

int proc_import(int conn, const struct baton_state *state, uint64_t timeout_ns)
{
    const struct baton_import req = {.op = BATON_OP_IMPORT, .state = *state};
    return (int)ipc_call(conn, &req, sizeof(req), NULL, 0, timeout_ns);
}
