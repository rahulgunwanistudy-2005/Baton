/*
 * baton-front: owns the public device paths and routes each request to the active backend.
 */
#define BATON_COMPONENT "front"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "events.h"
#include "lane.h"
#include "log.h"
#include "os.h"
#include "upgrade.h"

#define LANE_PRIORITY 50
#define UPGRADE_THREAD_PRIORITY 20
#define STATUS_PRIORITY 10

struct front {
    uint64_t start_ns;
    struct lane lanes[LANE_COUNT];
};

static void on_status(void *ctx, const struct ipc_message *msg)
{
    struct front *f = ctx;
    struct baton_status_query query;
    struct baton_status status = {.now_ns = os_now_ns(), .start_ns = f->start_ns};

    if (msg->len != sizeof(query)) {
        ipc_fail(msg->rcvid, EBADMSG);
        return;
    }
    memcpy(&query, msg->data, sizeof(query));
    for (int i = 0; i < LANE_COUNT; i++) {
        lane_status(&f->lanes[i], &status.lane[i]);
    }
    status.event_count = events_since(query.since_event, status.events, BATON_STATUS_EVENTS);
    ipc_reply(msg->rcvid, &status, sizeof(status));
}

static void on_control(void *ctx, const struct ipc_message *msg)
{
    struct front *f = ctx;
    struct baton_ctl ctl;

    if (msg->len != sizeof(ctl)) {
        ipc_fail(msg->rcvid, EBADMSG);
        return;
    }
    memcpy(&ctl, msg->data, sizeof(ctl));
    ctl.version[sizeof(ctl.version) - 1] = '\0';

    int rc = -EINVAL;
    if (ctl.lane < LANE_COUNT &&
        (ctl.op == CTL_DEPLOY || ctl.op == CTL_ROLLBACK || ctl.op == CTL_SOAK)) {
        rc = upgrade_command(&f->lanes[ctl.lane], &ctl);
    }
    if (rc == 0) {
        ipc_reply(msg->rcvid, NULL, 0);
    } else {
        ipc_fail(msg->rcvid, -rc);
    }
}

static void *serve_status(void *front)
{
    const struct ipc_service service = {.on_message = on_status, .ctx = front, .mode = 0666};
    const int rc = ipc_serve(BATON_PATH_STATUS, &service);

    LOG("cannot serve %s: %s", BATON_PATH_STATUS, strerror(-rc));
    _Exit(1);
}

static int start_lane(struct lane *l, const struct lane_config *config)
{
    pthread_t thread;
    struct proc *initial = calloc(1, sizeof(*initial));
    int rc = initial != NULL ? lane_init(l, config) : -ENOMEM;

    if (rc == 0) {
        rc = proc_start(initial, config->backend_dir, config->initial_version);
    }
    if (rc != 0) {
        LOG("%s: cannot start %s: %s", config->path, config->initial_version, strerror(-rc));
        return rc;
    }
    lane_route(l, initial, NULL);
    rc = os_thread_start(&thread, UPGRADE_THREAD_PRIORITY, upgrade_run, l);
    return rc != 0 ? rc : os_thread_start(&thread, LANE_PRIORITY, lane_serve, l);
}

static void usage(void)
{
    fprintf(stderr,
            "usage: baton-front [options]\n"
            "  -d dir       directory holding backend versions (default .)\n"
            "  -c version   initial controller (default controller-v1-pd)\n"
            "  -a version   initial actuator driver (default actuator-v1)\n"
            "  -g count     passes needed to leave shadow (default 1500)\n"
            "  -p count     requests on probation after cutover (default 1500)\n"
            "  -t microsec  time a backend may take to answer (default 800)\n");
}

int main(int argc, char **argv)
{
    static struct front front;
    struct lane_config controller = {
        .id = LANE_CONTROLLER,
        .path = BATON_PATH_CONTROLLER,
        .backend_dir = ".",
        .initial_version = "controller-v1-pd",
        .checkpoint_name = "/baton.ckpt.ctl",
        .gate = 1500,
        .probation = 1500,
        .call_timeout_ns = 800 * NS_PER_US,
    };
    const char *actuator_version = "actuator-v1";
    int option;

    while ((option = getopt(argc, argv, "d:c:a:g:p:t:")) != -1) {
        switch (option) {
        case 'd':
            controller.backend_dir = optarg;
            break;
        case 'c':
            controller.initial_version = optarg;
            break;
        case 'a':
            actuator_version = optarg;
            break;
        case 'g':
            controller.gate = (uint32_t)strtoul(optarg, NULL, 10);
            break;
        case 'p':
            controller.probation = (uint32_t)strtoul(optarg, NULL, 10);
            break;
        case 't':
            controller.call_timeout_ns = strtoull(optarg, NULL, 10) * NS_PER_US;
            break;
        default:
            usage();
            return 2;
        }
    }
    struct lane_config actuator = controller;
    actuator.id = LANE_ACTUATOR;
    actuator.path = BATON_PATH_ACTUATOR;
    actuator.initial_version = actuator_version;
    actuator.checkpoint_name = "/baton.ckpt.act";

    signal(SIGPIPE, SIG_IGN);
    events_init();
    front.start_ns = os_now_ns();
    if (start_lane(&front.lanes[LANE_CONTROLLER], &controller) != 0 ||
        start_lane(&front.lanes[LANE_ACTUATOR], &actuator) != 0) {
        return 1;
    }
    pthread_t status_thread;
    if (os_thread_start(&status_thread, STATUS_PRIORITY, serve_status, &front) != 0) {
        return 1;
    }
    const struct ipc_service service = {
        .on_message = on_control, .ctx = &front, .mode = 0600};
    const int rc = ipc_serve(BATON_PATH_CTL, &service);
    LOG("cannot serve %s: %s", BATON_PATH_CTL, strerror(-rc));
    return 1;
}
