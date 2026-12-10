/* QNX 8.0 implementation of ipc.h. All messages use the _IO_MSG resource manager type. */
#include "ipc.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
/* iofunc.h first: it makes RESMGR_OCB_T an iofunc_ocb_t before resmgr.h defaults it to void. */
#include <sys/iofunc.h>

#include <sys/dispatch.h>
#include <sys/iomgr.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>
#include <sys/netmgr.h>
#include <sys/resmgr.h>
#include <unistd.h>

#define BATON_MGRID (_IOMGR_PRIVATE_BASE + 0x42)

/* The iofunc attribute is the first member, so an OCB leads back to its service. */
struct endpoint {
    iofunc_attr_t attr;
    const struct ipc_service *svc;
};

static int handle_message(resmgr_context_t *ctp, io_msg_t *msg, RESMGR_OCB_T *ocb)
{
    const struct endpoint *ep = (const struct endpoint *)ocb->attr;

    if (msg->i.mgrid != BATON_MGRID) {
        return ENOSYS;
    }
    if (ctp->info.msglen < ctp->info.srcmsglen) {
        return EMSGSIZE;
    }
    const struct ipc_message m = {
        .rcvid = (ipc_rcvid)ctp->rcvid,
        .priority = ctp->info.priority,
        .data = msg + 1,
        .len = (size_t)ctp->info.msglen - sizeof(*msg),
    };
    ep->svc->on_message(ep->svc->ctx, &m);
    /* The reply is ours to send, now or after a swap. */
    return _RESMGR_NOREPLY;
}

static int handle_unblock(resmgr_context_t *ctp, io_pulse_t *msg, RESMGR_OCB_T *ocb)
{
    const struct endpoint *ep = (const struct endpoint *)ocb->attr;

    if (ep->svc->on_cancel != NULL && ep->svc->on_cancel(ep->svc->ctx, (ipc_rcvid)ctp->rcvid)) {
        return _RESMGR_NOREPLY;
    }
    return iofunc_unblock_default(ctp, msg, ocb);
}

int ipc_serve(const char *path, const struct ipc_service *svc)
{
    struct endpoint ep = {.svc = svc};
    resmgr_attr_t resmgr_attr = {.nparts_max = 1, .msg_max_size = IPC_MSG_MAX + sizeof(io_msg_t)};
    resmgr_connect_funcs_t connect_funcs;
    resmgr_io_funcs_t io_funcs;

    dispatch_t *dpp = dispatch_create();
    if (dpp == NULL) {
        return -errno;
    }
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.msg = handle_message;
    io_funcs.unblock = handle_unblock;
    iofunc_attr_init(&ep.attr, S_IFCHR | svc->mode, NULL, NULL);

    if (resmgr_attach(dpp, &resmgr_attr, path, _FTYPE_ANY, 0, &connect_funcs, &io_funcs,
                      &ep.attr) == -1) {
        return -errno;
    }
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    if (ctp == NULL) {
        return -ENOMEM;
    }
    for (;;) {
        dispatch_context_t *received = dispatch_block(ctp);
        if (received != NULL) {
            dispatch_handler(ctp = received);
        }
    }
}

int ipc_serve_private(int announce_fd, const struct ipc_service *svc)
{
    /*
     * A raw channel without _NTO_CHF_UNBLOCK, on purpose. With that flag (which
     * name_attach() and resmgr_attach() set) a client whose TimerTimeout() expires stays
     * REPLY-blocked until the server handles the unblock pulse. A hung backend never
     * would, so the caller could not time out of it.
     */
    int chid = ChannelCreate(0);
    if (chid == -1) {
        return -errno;
    }
    dprintf(announce_fd, "@%d.%d\n", (int)getpid(), chid);

    for (;;) {
        union {
            io_msg_t header;
            struct _pulse pulse;
            _Alignas(16) char raw[IPC_MSG_MAX + sizeof(io_msg_t)];
        } buffer;
        struct _msg_info info;
        rcvid_t rcvid = MsgReceive(chid, &buffer, sizeof(buffer), &info);

        if (rcvid <= 0) {
            continue; /* pulse or transient error */
        }
        if (info.msglen < (ssize_t)sizeof(io_msg_t) || buffer.header.i.type != _IO_MSG ||
            buffer.header.i.mgrid != BATON_MGRID) {
            MsgError(rcvid, ENOSYS);
            continue;
        }
        const struct ipc_message m = {
            .rcvid = (ipc_rcvid)rcvid,
            .priority = info.priority,
            .data = &buffer.header + 1,
            .len = (size_t)info.msglen - sizeof(io_msg_t),
        };
        svc->on_message(svc->ctx, &m);
    }
}

int ipc_open(const char *address)
{
    int pid, chid, conn;

    if (sscanf(address, "@%d.%d", &pid, &chid) == 2) {
        conn = ConnectAttach(ND_LOCAL_NODE, pid, chid, _NTO_SIDE_CHANNEL, _NTO_COF_CLOEXEC);
    } else {
        conn = open(address, O_RDWR | O_CLOEXEC);
    }
    return conn == -1 ? -errno : conn;
}

void ipc_close(int conn)
{
    if (conn < 0) {
        return;
    }
    /* File descriptors are connections too, but close() also tells a resource manager. */
    if (conn & _NTO_SIDE_CHANNEL) {
        ConnectDetach(conn);
    } else {
        close(conn);
    }
}

ssize_t ipc_call(int conn, const void *req, size_t len, void *rep, size_t cap,
                 uint64_t timeout_ns)
{
    io_msg_t header = {.i = {.type = _IO_MSG,
                             .combine_len = sizeof(header.i),
                             .mgrid = BATON_MGRID}};
    iov_t send[2], receive[1];
    SETIOV(&send[0], &header, sizeof(header));
    SETIOV_CONST(&send[1], req, len);
    SETIOV(&receive[0], rep, cap);

    if (timeout_ns != 0) {
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, NULL, &timeout_ns,
                     NULL);
    }
    long status = MsgSendv_r(conn, send, 2, receive, 1);
    return (ssize_t)status; /* reply length, or a negative errno */
}

int ipc_reply(ipc_rcvid rcvid, const void *rep, size_t len)
{
    return MsgReply_r((rcvid_t)rcvid, (long)len, rep, len);
}

int ipc_fail(ipc_rcvid rcvid, int error)
{
    return MsgError_r((rcvid_t)rcvid, error);
}
