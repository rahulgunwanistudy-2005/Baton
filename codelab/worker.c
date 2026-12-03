/* The part we replace: counts up by a step. Usage: worker <step> */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/neutrino.h>
#include <unistd.h>

#include "counter.h"

int main(int argc, char **argv)
{
    const uint64_t step = argc > 1 ? strtoull(argv[1], NULL, 10) : 1;
    const int chid = ChannelCreate(0);
    uint64_t count = 0;

    if (chid == -1) {
        perror("ChannelCreate");
        return 1;
    }
    printf("%d %d\n", (int)getpid(), chid); /* tells the front how to reach us */
    fflush(stdout);

    for (;;) {
        struct counter_msg msg;
        const rcvid_t rcvid = MsgReceive(chid, &msg, sizeof(msg), NULL);
        if (rcvid <= 0) {
            continue;
        }
        switch (msg.op) {
        case OP_NEXT:
            count += step;
            break;
        case OP_EXPORT:
        case OP_STOP:
            break;
        case OP_IMPORT:
            count = msg.count;
            break;
        default:
            MsgError(rcvid, ENOSYS);
            continue;
        }
        MsgReply(rcvid, 0, &count, sizeof(count));
        if (msg.op == OP_STOP) {
            return 0;
        }
    }
}
