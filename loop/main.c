/*
 * baton-loop: the control loop, and the judge of whether Baton kept its promise.
 *
 * Every period it reads the encoders, asks /dev/baton/controller for a force and sends it
 * to /dev/baton/actuator. It knows nothing about versions or swaps. A deadline is met if
 * all of that finishes before the next release.
 */
#define BATON_COMPONENT "loop"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "baton/protocol.h"
#include "ipc.h"
#include "log.h"
#include "os.h"

#define LOOP_PRIORITY 50

static int ask(int conn, const void *in, size_t in_len, void *out, size_t out_len)
{
    struct baton_request req = {.op = BATON_OP_HANDLE, .len = (uint32_t)in_len};
    memcpy(req.payload, in, in_len);
    const ssize_t n = ipc_call(conn, &req, sizeof(req), out, out_len, 0);
    return n == (ssize_t)out_len ? 0 : n < 0 ? (int)n : -1;
}

static int control_step(int plant, int controller, int actuator, double dt)
{
    const struct plant_request read_request = {.op = PLANT_OP_READ};
    struct plant_sample sample;
    struct ctl_output command;
    struct act_output counts;

    if (ipc_call(plant, &read_request, sizeof(read_request), &sample, sizeof(sample), 0) !=
        sizeof(sample)) {
        return -1;
    }
    const struct ctl_input input = {.x = sample.x, .theta = sample.theta, .dt = dt};
    if (ask(controller, &input, sizeof(input), &command, sizeof(command)) != 0) {
        return -1;
    }
    const struct act_input force = {.force = command.force};
    return ask(actuator, &force, sizeof(force), &counts, sizeof(counts));
}

int main(int argc, char **argv)
{
    unsigned long rate_hz = 500, ticks = 0;
    int option;

    while ((option = getopt(argc, argv, "r:n:")) != -1) {
        switch (option) {
        case 'r':
            rate_hz = strtoul(optarg, NULL, 10);
            break;
        case 'n':
            ticks = strtoul(optarg, NULL, 10);
            break;
        default:
            rate_hz = 0;
        }
    }
    if (rate_hz == 0) {
        fprintf(stderr, "usage: baton-loop [-r rate in Hz] [-n ticks, 0 for endless]\n");
        return 2;
    }
    const uint64_t period = NS_PER_S / rate_hz;
    struct loop_stats *stats = os_shm_map(BATON_SHM_LOOP, sizeof(*stats), 1);
    if (stats == NULL) {
        LOG("cannot create shared memory");
        return 1;
    }
    atomic_store(&stats->period_ns, period);
    atomic_store(&stats->ticks, 0);
    atomic_store(&stats->missed, 0);
    atomic_store(&stats->errors, 0);
    atomic_store(&stats->worst_ns, 0);

    const int plant = ipc_open_waiting(BATON_PATH_PLANT);
    const int controller = ipc_open_waiting(BATON_PATH_CONTROLLER);
    const int actuator = ipc_open_waiting(BATON_PATH_ACTUATOR);
    struct os_ticker ticker;

    os_set_priority(LOOP_PRIORITY);
    if (os_ticker_start(&ticker, period) != 0) {
        LOG("cannot start the timer");
        return 1;
    }
    for (unsigned long i = 0; ticks == 0 || i < ticks; i++) {
        uint64_t skipped;
        const uint64_t released = os_ticker_wait(&ticker, &skipped);
        /* A release that never ran is a deadline missed. */
        atomic_fetch_add(&stats->ticks, skipped);
        atomic_fetch_add(&stats->missed, skipped);
        if (control_step(plant, controller, actuator, (double)period / NS_PER_S) != 0) {
            atomic_fetch_add(&stats->errors, 1);
        }
        const uint64_t elapsed = os_now_ns() - released;
        atomic_fetch_add(&stats->ticks, 1);
        if (elapsed > period) {
            atomic_fetch_add(&stats->missed, 1);
        }
        if (elapsed > atomic_load(&stats->worst_ns)) {
            atomic_store(&stats->worst_ns, elapsed);
        }
    }
    return 0;
}
