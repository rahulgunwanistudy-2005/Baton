/* Usage: client <calls>                 ask for the next count, again and again
 *        client upgrade "<command>"     tell the front to switch to a new worker */
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/neutrino.h>
#include <unistd.h>

#include "counter.h"

int main(int argc, char **argv)
{
    const int front = open(COUNTER_PATH, O_RDWR);
    if (front == -1) {
        perror(COUNTER_PATH);
        return 1;
    }
    if (argc == 3 && strcmp(argv[1], "upgrade") == 0) {
        struct counter_msg msg = counter_request(OP_UPGRADE);
        snprintf(msg.command, sizeof(msg.command), "%s", argv[2]);
        if (MsgSend(front, &msg, sizeof(msg), NULL, 0) == -1) {
            perror("upgrade");
            return 1;
        }
        return 0;
    }
    const long calls = argc > 1 ? atol(argv[1]) : 1000;
    uint64_t last = 0;
    long errors = 0, backwards = 0;

    for (long i = 0; i < calls; i++) {
        const struct counter_msg msg = counter_request(OP_NEXT);
        uint64_t count;
        if (MsgSend(front, &msg, sizeof(msg), &count, sizeof(count)) == -1) {
            errors++;
            continue;
        }
        backwards += count <= last;
        last = count;
        usleep(1000);
    }
    printf("calls %ld, errors %ld, steps backwards %ld, last count %" PRIu64 "\n", calls, errors,
           backwards, last);
    return errors + backwards > 0;
}
