/* Messages shared by the codelab programs. */
#ifndef COUNTER_H
#define COUNTER_H

#include <stdint.h>
#include <sys/iomgr.h>
#include <sys/iomsg.h>

#define COUNTER_PATH "/dev/counter"
#define COUNTER_MGRID (_IOMGR_PRIVATE_BASE + 0x43)

enum { OP_NEXT = 1, OP_EXPORT, OP_IMPORT, OP_STOP, OP_UPGRADE };

struct counter_msg {
    struct _io_msg header;
    uint32_t op;
    uint64_t count;   /* OP_IMPORT: the count to continue from */
    char command[64]; /* OP_UPGRADE: command that starts the new worker */
};

static inline struct counter_msg counter_request(uint32_t op)
{
    return (struct counter_msg){
        .header = {.type = _IO_MSG, .combine_len = sizeof(struct _io_msg),
                   .mgrid = COUNTER_MGRID},
        .op = op,
    };
}

#endif
