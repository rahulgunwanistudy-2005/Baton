/* baton: deploy, inspect and roll back live controllers and drivers. */
#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "baton/protocol.h"
#include "ipc.h"
#include "os.h"
#include "report.h"

#define POLL_NS (50 * NS_PER_MS)

static const char *const LANE_NAMES[LANE_COUNT] = {"controller", "actuator"};

static int usage(void)
{
    fputs("usage: baton <command>\n"
          "\n"
          "  deploy <lane> <version> [--force] [--allow-change N]\n"
          "           Verify a version in shadow, then switch to it.\n"
          "           --force          skip the shadow gate\n"
          "           --allow-change N accept a driver whose output differs by up to N counts\n"
          "  rollback <lane>            Return to the previous version now.\n"
          "  status                     Show what is running.\n"
          "  report                     Print a Markdown report.\n"
          "  soak <lane> <version> <n>  Swap back and forth n times.\n"
          "\n"
          "lanes: controller, actuator\n",
          stderr);
    return 2;
}

static int die(const char *what, int rc)
{
    fprintf(stderr, "baton: %s: %s\n", what, strerror(-rc));
    return 1;
}

static int parse_lane(const char *name)
{
    for (int i = 0; i < LANE_COUNT; i++) {
        if (strcmp(name, LANE_NAMES[i]) == 0) {
            return i;
        }
    }
    return -1;
}

static int get_status(int conn, uint64_t since, struct baton_status *status)
{
    const struct baton_ctl ctl = {.op = CTL_STATUS, .since_event = since};
    const ssize_t n = ipc_call(conn, &ctl, sizeof(ctl), status, sizeof(*status), 0);
    return n == sizeof(*status) ? 0 : n < 0 ? (int)n : -EBADMSG;
}

static int get_plant(struct plant_sample *sample)
{
    const struct plant_request req = {.op = PLANT_OP_READ};
    const int conn = ipc_open(BATON_PATH_PLANT);
    const ssize_t n =
        conn < 0 ? conn : ipc_call(conn, &req, sizeof(req), sample, sizeof(*sample), NS_PER_S);

    ipc_close(conn);
    return n == sizeof(*sample) ? 0 : -EIO;
}

static uint64_t last_event_id(const struct baton_status *status)
{
    return status->event_count > 0 ? status->events[status->event_count - 1].id : 0;
}

static bool ends_command(uint32_t type)
{
    return type == EVENT_REJECTED || type == EVENT_COMMITTED || type == EVENT_ROLLED_BACK ||
           type == EVENT_SOAKED || type == EVENT_FAILED;
}

/* Print events and progress until the command ends. Returns the process exit status. */
static int follow(int conn, uint32_t lane, uint64_t since)
{
    static struct baton_status status;

    for (;;) {
        const int rc = get_status(conn, since, &status);
        if (rc != 0) {
            return die("status", rc);
        }
        const struct baton_lane_status *l = &status.lane[lane];
        for (uint32_t i = 0; i < status.event_count; i++) {
            const struct baton_event *e = &status.events[i];
            since = e->id;
            if (e->lane != lane) {
                continue;
            }
            printf("\r\033[K%s\n", e->text);
            if (ends_command(e->type)) {
                return e->type == EVENT_COMMITTED || e->type == EVENT_SOAKED ? 0 : 1;
            }
        }
        if (l->phase == PHASE_SHADOW || l->phase == PHASE_PROBATION) {
            printf("\r\033[K%s: %" PRIu32 " of %" PRIu32, baton_phase_name(l->phase), l->streak,
                   l->gate);
            fflush(stdout);
        }
        os_sleep_ns(POLL_NS);
    }
}

static int send_command(int conn, const struct baton_ctl *ctl)
{
    static struct baton_status status;
    int rc = get_status(conn, 0, &status);

    if (rc == 0) {
        rc = (int)ipc_call(conn, ctl, sizeof(*ctl), NULL, 0, 0);
    }
    if (rc == -EBUSY) {
        fprintf(stderr, "baton: an upgrade is already in progress on this lane\n");
        return 1;
    }
    if (rc == -ENOENT) {
        fprintf(stderr, "baton: there is no previous version to return to\n");
        return 1;
    }
    return rc < 0 ? die("command refused", rc) : follow(conn, ctl->lane, last_event_id(&status));
}

static int set_version(struct baton_ctl *ctl, const char *version)
{
    return snprintf(ctl->version, sizeof(ctl->version), "%s", version) <
                   (int)sizeof(ctl->version)
               ? 0
               : -1;
}

static int deploy(int conn, int argc, char **argv)
{
    struct baton_ctl ctl = {.op = CTL_DEPLOY};
    const int lane = argc >= 2 ? parse_lane(argv[0]) : -1;

    if (lane < 0 || set_version(&ctl, argv[1]) != 0) {
        return usage();
    }
    ctl.lane = (uint32_t)lane;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--force") == 0) {
            ctl.flags |= DEPLOY_FORCE;
        } else if (strcmp(argv[i], "--allow-change") == 0 && i + 1 < argc) {
            ctl.arg = atoi(argv[++i]);
        } else {
            return usage();
        }
    }
    return send_command(conn, &ctl);
}

static int rollback(int conn, int argc, char **argv)
{
    const int lane = argc == 1 ? parse_lane(argv[0]) : -1;
    const struct baton_ctl ctl = {.op = CTL_ROLLBACK, .lane = (uint32_t)lane};
    return lane < 0 ? usage() : send_command(conn, &ctl);
}

static int soak(int conn, int argc, char **argv)
{
    struct baton_ctl ctl = {.op = CTL_SOAK};
    const int lane = argc == 3 ? parse_lane(argv[0]) : -1;

    if (lane < 0 || set_version(&ctl, argv[1]) != 0) {
        return usage();
    }
    ctl.lane = (uint32_t)lane;
    ctl.arg = atoi(argv[2]);
    return send_command(conn, &ctl);
}

int main(int argc, char **argv)
{
    static struct baton_status status;

    if (argc < 2) {
        return usage();
    }
    const int conn = ipc_open(BATON_PATH_CTL);
    if (conn < 0) {
        return die("cannot reach baton-front", conn);
    }
    if (strcmp(argv[1], "deploy") == 0) {
        return deploy(conn, argc - 2, argv + 2);
    }
    if (strcmp(argv[1], "rollback") == 0) {
        return rollback(conn, argc - 2, argv + 2);
    }
    if (strcmp(argv[1], "soak") == 0) {
        return soak(conn, argc - 2, argv + 2);
    }
    const bool wants_report = strcmp(argv[1], "report") == 0;
    if (!wants_report && strcmp(argv[1], "status") != 0) {
        return usage();
    }
    const int rc = get_status(conn, 0, &status);
    if (rc != 0) {
        return die("status", rc);
    }
    const struct loop_stats *loop = os_shm_map(BATON_SHM_LOOP, sizeof(*loop), 0);
    struct plant_sample sample;
    const struct plant_sample *plant = get_plant(&sample) == 0 ? &sample : NULL;
    if (wants_report) {
        report_print(&status, loop, plant);
    } else {
        report_summary(&status, loop, plant);
    }
    return 0;
}
