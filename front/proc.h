/* One running backend process. */
#ifndef BATON_FRONT_PROC_H
#define BATON_FRONT_PROC_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#include "baton/protocol.h"

struct proc {
    char version[BATON_NAME_MAX];
    pid_t pid;
    int data_conn; /* used by the lane thread */
    int aux_conn;  /* used by the upgrade thread */
};

/* Version names are file names inside dir; anything with a path separator is refused. */
int proc_start(struct proc *p, const char *dir, const char *version);
void proc_stop(struct proc *p);

int proc_handle(int conn, uint64_t seq, const void *in, size_t len, struct baton_reply *rep,
                uint64_t timeout_ns);
int proc_export(int conn, struct baton_state *state, uint64_t timeout_ns);
int proc_import(int conn, const struct baton_state *state, uint64_t timeout_ns);

#endif
