/* The part that stays: owns /dev/counter and passes requests to the current worker. */
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* iofunc.h first: it makes RESMGR_OCB_T an iofunc_ocb_t before resmgr.h defaults it to void. */
#include <sys/iofunc.h>

#include <sys/dispatch.h>
#include <sys/netmgr.h>
#include <sys/neutrino.h>
#include <sys/resmgr.h>

#include "counter.h"

#define WAITING_MAX 64

static pthread_mutex_t one_upgrade = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; /* protects all of the below */
static int worker;                    /* connection to the current worker */
static bool on_hold;                  /* true while we switch workers */
static rcvid_t waiting[WAITING_MAX];  /* clients we have not answered yet */
static int waiting_count;

static int start_worker(const char *command)
{
    int pid, chid;
    FILE *out = popen(command, "r"); /* kept open for as long as the worker lives */

    if (out == NULL || fscanf(out, "%d %d", &pid, &chid) != 2) {
        return -1;
    }
    return ConnectAttach(ND_LOCAL_NODE, pid, chid, _NTO_SIDE_CHANNEL, _NTO_COF_CLOEXEC);
}

static int ask(int conn, uint32_t op, uint64_t *count)
{
    struct counter_msg msg = counter_request(op);
    msg.count = *count;
    return MsgSend(conn, &msg, sizeof(msg), count, sizeof(*count)) == -1 ? errno : 0;
}

static void answer(rcvid_t rcvid)
{
    uint64_t count = 0;
    const int error = ask(worker, OP_NEXT, &count);

    if (error != 0) {
        MsgError(rcvid, error);
    } else {
        MsgReply(rcvid, 0, &count, sizeof(count));
    }
}

static void *upgrade(void *command)
{
    uint64_t count = 0;

    pthread_mutex_lock(&one_upgrade);
    const int old = worker;
    const int next = start_worker(command); /* slow, so clients are still served */
    free(command);
    if (next == -1) {
        pthread_mutex_unlock(&one_upgrade);
        return NULL; /* the old worker carries on */
    }

    pthread_mutex_lock(&lock);
    on_hold = true;
    pthread_mutex_unlock(&lock);

    /* Nobody is using the old worker now. Move its count to the new one. */
    const bool moved = ask(old, OP_EXPORT, &count) == 0 && ask(next, OP_IMPORT, &count) == 0;

    pthread_mutex_lock(&lock);
    if (moved) {
        worker = next;
    }
    on_hold = false;
    for (int i = 0; i < waiting_count; i++) {
        answer(waiting[i]); /* these clients noticed nothing but a short wait */
    }
    waiting_count = 0;
    pthread_mutex_unlock(&lock);

    const int unused = moved ? old : next;
    ask(unused, OP_STOP, &count);
    ConnectDetach(unused);
    pthread_mutex_unlock(&one_upgrade);
    return NULL;
}

static int start_upgrade(const char *command)
{
    pthread_t thread;
    char *copy = strndup(command, sizeof(((struct counter_msg *)0)->command));

    if (copy == NULL || pthread_create(&thread, NULL, upgrade, copy) != 0) {
        free(copy);
        return EAGAIN;
    }
    pthread_detach(thread);
    return EOK;
}

static int on_message(resmgr_context_t *ctp, io_msg_t *raw, RESMGR_OCB_T *ocb)
{
    const struct counter_msg *msg = (const struct counter_msg *)raw;
    int result = _RESMGR_NOREPLY; /* "I will reply later": the heart of this codelab */

    (void)ocb;
    if (ctp->info.msglen < (ssize_t)sizeof(*msg) || msg->header.mgrid != COUNTER_MGRID) {
        return ENOSYS;
    }
    if (msg->op == OP_UPGRADE) {
        return start_upgrade(msg->command);
    }
    if (msg->op != OP_NEXT) {
        return ENOSYS;
    }
    pthread_mutex_lock(&lock);
    if (!on_hold) {
        answer(ctp->rcvid);
    } else if (waiting_count < WAITING_MAX) {
        waiting[waiting_count++] = ctp->rcvid; /* the client stays blocked */
    } else {
        result = EAGAIN;
    }
    pthread_mutex_unlock(&lock);
    return result;
}

int main(int argc, char **argv)
{
    resmgr_attr_t resmgr_attr = {.nparts_max = 1, .msg_max_size = sizeof(struct counter_msg)};
    resmgr_connect_funcs_t connect_funcs;
    resmgr_io_funcs_t io_funcs;
    iofunc_attr_t attr;

    worker = start_worker(argc > 1 ? argv[1] : "./worker 1");
    if (worker == -1) {
        fprintf(stderr, "cannot start the worker\n");
        return 1;
    }
    dispatch_t *dpp = dispatch_create();
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.msg = on_message;
    iofunc_attr_init(&attr, S_IFCHR | 0666, NULL, NULL);
    if (dpp == NULL || resmgr_attach(dpp, &resmgr_attr, COUNTER_PATH, _FTYPE_ANY, 0,
                                     &connect_funcs, &io_funcs, &attr) == -1) {
        perror(COUNTER_PATH);
        return 1;
    }
    for (dispatch_context_t *ctp = dispatch_context_alloc(dpp);;) {
        ctp = dispatch_block(ctp);
        if (ctp == NULL) {
            return 1;
        }
        dispatch_handler(ctp);
    }
}
