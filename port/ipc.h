/*
 * Synchronous message passing, reduced to the few operations Baton needs.
 *
 * ipc_qnx.c maps these one-to-one onto QNX native calls (resmgr_attach, MsgSend,
 * MsgReply, TimerTimeout). ipc_posix.c emulates them over Unix sockets so the
 * full system can be tested on a development host.
 */
#ifndef BATON_PORT_IPC_H
#define BATON_PORT_IPC_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define IPC_MSG_MAX 8192
#define IPC_ADDRESS_MAX 108

/* Identifies one blocked client. It may be replied to later, from any thread. */
typedef int64_t ipc_rcvid;

struct ipc_message {
    ipc_rcvid rcvid;
    int priority; /* scheduling priority of the sending thread */
    const void *data;
    size_t len;
};

struct ipc_service {
    /* Must arrange for exactly one ipc_reply() or ipc_fail() per message, now or later. */
    void (*on_message)(void *ctx, const struct ipc_message *msg);
    /* Optional: a blocked client wants out (signal or timeout). Returns nonzero if the
     * rcvid was being held and has now been failed. */
    int (*on_cancel)(void *ctx, ipc_rcvid rcvid);
    void *ctx;
    unsigned mode; /* permission bits of a public name */
};

/* Serve a public name. Returns a negative errno only if it cannot be created. */
int ipc_serve(const char *path, const struct ipc_service *svc);

/* Serve an anonymous endpoint and write its address, newline terminated, to announce_fd. */
int ipc_serve_private(int announce_fd, const struct ipc_service *svc);

/* Connect to a public path or to an announced private address. Returns a connection
 * or a negative errno. A connection must be used by one thread at a time. */
int ipc_open(const char *address);
/* As ipc_open(), but waits for the server to appear. */
int ipc_open_waiting(const char *path);
void ipc_close(int conn);

/* Send and block for the reply. timeout_ns == 0 waits forever.
 * Returns the reply length or a negative errno. */
ssize_t ipc_call(int conn, const void *req, size_t len, void *rep, size_t cap,
                 uint64_t timeout_ns);

/* Both return 0, or a negative errno if the client is already gone. */
int ipc_reply(ipc_rcvid rcvid, const void *rep, size_t len);
int ipc_fail(ipc_rcvid rcvid, int error);

#endif
