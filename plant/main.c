/*
 * baton-plant: the machine. Serves /dev/plant (encoder reads, DAC writes).
 *
 * Time here is real. The state is integrated up to the present on every access with the
 * last force applied, so if the control loop stalls the pole really falls.
 */
#define BATON_COMPONENT "plant"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "baton/protocol.h"
#include "cartpole.h"
#include "ipc.h"
#include "log.h"
#include "os.h"

#define SUBSTEP_NS (500 * NS_PER_US)
#define START_ANGLE 0.05
#define ENCODER_X 1e-5     /* m per count */
#define ENCODER_THETA 1e-4 /* rad per count */
#define PUSH_OMEGA 0.35    /* rad/s */

struct plant {
    struct cartpole state;
    uint64_t time_ns;
    uint64_t push_period_ns;
    uint64_t next_push_ns;
    double force;
    uint64_t falls;
    uint64_t pushes;
};

static void restart(struct plant *p)
{
    p->state = (struct cartpole){.theta = START_ANGLE};
    p->force = 0;
}

static void push(struct plant *p)
{
    p->state.omega += p->pushes++ % 2 ? -PUSH_OMEGA : PUSH_OMEGA;
    p->next_push_ns += p->push_period_ns;
}

static void advance_to_now(struct plant *p)
{
    const uint64_t now = os_now_ns();

    if (p->time_ns == 0) {
        return; /* the pole is held until the first command */
    }
    while (p->time_ns + SUBSTEP_NS <= now) {
        if (p->push_period_ns != 0 && p->time_ns >= p->next_push_ns) {
            push(p);
        }
        cartpole_step(&p->state, p->force, (double)SUBSTEP_NS / NS_PER_S);
        p->time_ns += SUBSTEP_NS;
        if (!cartpole_in_bounds(&p->state)) {
            p->falls++;
            LOG("the pole fell (%llu)", (unsigned long long)p->falls);
            restart(p);
        }
    }
}

static void on_message(void *ctx, const struct ipc_message *msg)
{
    struct plant *p = ctx;
    struct plant_request req;

    if (msg->len != sizeof(req)) {
        ipc_fail(msg->rcvid, EBADMSG);
        return;
    }
    memcpy(&req, msg->data, sizeof(req));
    advance_to_now(p);

    if (req.op == PLANT_OP_WRITE) {
        if (p->time_ns == 0) {
            p->time_ns = os_now_ns();
            p->next_push_ns = p->time_ns + p->push_period_ns;
        }
        const int counts = req.value < 0 ? 0 : req.value > DAC_MAX ? DAC_MAX : req.value;
        p->force = (counts - DAC_MID - DAC_TRUE_OFFSET) * DAC_NEWTONS_PER_COUNT;
        ipc_reply(msg->rcvid, NULL, 0);
    } else if (req.op == PLANT_OP_READ) {
        const struct plant_sample sample = {
            .x = round(p->state.x / ENCODER_X) * ENCODER_X,
            .theta = round(p->state.theta / ENCODER_THETA) * ENCODER_THETA,
            .true_x = p->state.x,
            .true_theta = p->state.theta,
            .force = p->force,
            .falls = p->falls,
            .pushes = p->pushes,
        };
        ipc_reply(msg->rcvid, &sample, sizeof(sample));
    } else {
        ipc_fail(msg->rcvid, ENOSYS);
    }
}

int main(int argc, char **argv)
{
    struct plant plant = {0};
    double push_seconds = 4.0;
    int option;

    while ((option = getopt(argc, argv, "p:")) != -1) {
        if (option != 'p') {
            fprintf(stderr, "usage: baton-plant [-p seconds between pushes, 0 for none]\n");
            return 2;
        }
        push_seconds = atof(optarg);
    }
    restart(&plant);
    plant.push_period_ns = (uint64_t)(push_seconds * NS_PER_S);

    const struct ipc_service service = {.on_message = on_message, .ctx = &plant, .mode = 0666};
    const int rc = ipc_serve(BATON_PATH_PLANT, &service);
    LOG("cannot serve %s: %s", BATON_PATH_PLANT, strerror(-rc));
    return 1;
}
