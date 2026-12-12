/*
 * baton-telemetry: a low-priority observer that serves the web UI and streams live state.
 *
 *   GET /         the UI, a single static file
 *   GET /events   server-sent events, one JSON sample per frame
 *
 * It only ever reads. Deploying is reserved for the CLI.
 */
#define BATON_COMPONENT "telemetry"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "baton/protocol.h"
#include "ipc.h"
#include "json.h"
#include "log.h"
#include "os.h"

#define TELEMETRY_PRIORITY 5
#define FRAME_NS (33 * NS_PER_MS)
#define MAX_VIEWERS 8
#define UI_MAX (4u << 20)

static const char SSE_HEADER[] = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n"
                                 "Cache-Control: no-store\r\nConnection: keep-alive\r\n\r\n";
static const char NOT_FOUND[] =
    "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";

struct telemetry {
    int plant, front;
    const struct loop_stats *loop;
    const char *ui_path;
    int viewers[MAX_VIEWERS];
    int viewer_count;
    struct baton_status status;
};

static void write_lane(struct json *j, const struct baton_lane_status *l)
{
    json_open(j, NULL, '{');
    json_string(j, "active", l->active);
    json_string(j, "other", l->other);
    json_uint(j, "phase", l->phase);
    json_uint(j, "streak", l->streak);
    json_uint(j, "gate", l->gate);
    json_uint(j, "requests", l->requests);
    json_uint(j, "dropped", l->dropped);
    json_uint(j, "held", l->held);
    json_uint(j, "swaps", l->swaps);
    json_uint(j, "rollbacks", l->rollbacks);
    json_uint(j, "rejects", l->rejects);
    json_uint(j, "revives", l->revives);
    json_number(j, "output", l->output);
    json_number(j, "otherOutput", l->other_output);
    if (l->ghost_live) {
        json_open(j, "ghost", '{');
        json_number(j, "x", l->ghost_x);
        json_number(j, "theta", l->ghost_theta);
        json_close(j, '}');
    }
    json_close(j, '}');
}

static void write_sample(struct json *j, const struct telemetry *t,
                         const struct plant_sample *plant)
{
    const struct baton_status *s = &t->status;

    json_open(j, NULL, '{');
    json_number(j, "t", (double)(s->now_ns - s->start_ns) / NS_PER_S);
    json_open(j, "plant", '{');
    json_number(j, "x", plant->true_x);
    json_number(j, "theta", plant->true_theta);
    json_number(j, "force", plant->force);
    json_uint(j, "falls", plant->falls);
    json_uint(j, "pushes", plant->pushes);
    json_close(j, '}');
    if (t->loop != NULL) {
        json_open(j, "loop", '{');
        json_uint(j, "ticks", t->loop->ticks);
        json_uint(j, "missed", t->loop->missed);
        json_uint(j, "errors", t->loop->errors);
        json_close(j, '}');
    }
    json_open(j, "lanes", '[');
    for (int i = 0; i < LANE_COUNT; i++) {
        write_lane(j, &s->lane[i]);
    }
    json_close(j, ']');
    json_open(j, "events", '[');
    for (uint32_t i = 0; i < s->event_count; i++) {
        const struct baton_event *e = &s->events[i];
        json_open(j, NULL, '{');
        json_uint(j, "id", e->id);
        json_number(j, "t", (double)(e->time_ns - s->start_ns) / NS_PER_S);
        json_uint(j, "lane", e->lane);
        json_uint(j, "type", e->type);
        json_string(j, "text", e->text);
        json_close(j, '}');
    }
    json_close(j, ']');
    json_close(j, '}');
}

/* A viewer that cannot keep up is dropped rather than waited for. */
static bool send_all(int fd, const char *data, size_t len)
{
    return send(fd, data, len, 0) == (ssize_t)len;
}

static void drop_viewer(struct telemetry *t, int index)
{
    close(t->viewers[index]);
    t->viewers[index] = t->viewers[--t->viewer_count];
}

static void broadcast(struct telemetry *t)
{
    static char buf[16384];
    const struct baton_status_query query = {0};
    const struct plant_request read_request = {.op = PLANT_OP_READ};
    struct plant_sample plant;

    if (t->viewer_count == 0 ||
        ipc_call(t->front, &query, sizeof(query), &t->status, sizeof(t->status), NS_PER_S) !=
            sizeof(t->status) ||
        ipc_call(t->plant, &read_request, sizeof(read_request), &plant, sizeof(plant),
                 NS_PER_S) != sizeof(plant)) {
        return;
    }
    if (t->loop == NULL) {
        t->loop = os_shm_map(BATON_SHM_LOOP, sizeof(*t->loop), 0);
    }
    struct json j = {.buf = buf, .cap = sizeof(buf)};
    json_raw(&j, "data: ");
    write_sample(&j, t, &plant);
    json_raw(&j, "\n\n");
    if (j.overflow) {
        LOG("sample does not fit");
        return;
    }
    for (int i = t->viewer_count; i-- > 0;) {
        if (!send_all(t->viewers[i], buf, j.len)) {
            drop_viewer(t, i);
        }
    }
}

static void serve_ui(const struct telemetry *t, int fd)
{
    char header[160];
    FILE *file = fopen(t->ui_path, "rb");
    char *body = file != NULL ? malloc(UI_MAX) : NULL;

    if (body == NULL) {
        send_all(fd, NOT_FOUND, sizeof(NOT_FOUND) - 1);
    } else {
        const size_t len = fread(body, 1, UI_MAX, file);
        snprintf(header, sizeof(header),
                 "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                 "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                 len);
        if (send_all(fd, header, strlen(header))) {
            for (size_t sent = 0; sent < len;) {
                const ssize_t n = send(fd, body + sent, len - sent, 0);
                if (n <= 0) {
                    break;
                }
                sent += (size_t)n;
            }
        }
    }
    free(body);
    if (file != NULL) {
        fclose(file);
    }
}

/* True if the request is a GET for path, with or without a query string. */
static bool asks_for(const char *request, const char *path)
{
    const size_t n = strlen(path);
    return strncmp(request, "GET ", 4) == 0 && strncmp(request + 4, path, n) == 0 &&
           (request[4 + n] == ' ' || request[4 + n] == '?');
}

static void accept_viewer(struct telemetry *t, int listener)
{
    const struct timeval patience = {.tv_sec = 1};
    char request[1024];
    const int fd = accept(listener, NULL, NULL);

    if (fd < 0) {
        return;
    }
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &patience, sizeof(patience));
    const ssize_t n = recv(fd, request, sizeof(request) - 1, 0);
    request[n > 0 ? n : 0] = '\0';

    if (asks_for(request, "/events") && t->viewer_count < MAX_VIEWERS) {
        if (send_all(fd, SSE_HEADER, sizeof(SSE_HEADER) - 1)) {
            fcntl(fd, F_SETFL, O_NONBLOCK);
            t->viewers[t->viewer_count++] = fd;
            return;
        }
    } else if (asks_for(request, "/")) {
        serve_ui(t, fd);
    } else {
        send_all(fd, NOT_FOUND, sizeof(NOT_FOUND) - 1);
    }
    close(fd);
}

static int listen_on(const char *address, uint16_t port)
{
    struct sockaddr_in sin = {.sin_family = AF_INET, .sin_port = htons(port)};
    const int on = 1;
    const int fd = socket(AF_INET, SOCK_STREAM, 0);

    if (fd < 0 || inet_pton(AF_INET, address, &sin.sin_addr) != 1) {
        return -1;
    }
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    return bind(fd, (struct sockaddr *)&sin, sizeof(sin)) == 0 && listen(fd, 8) == 0 ? fd : -1;
}

int main(int argc, char **argv)
{
    static struct telemetry t = {.ui_path = "ui/dist/index.html"};
    const char *address = "127.0.0.1";
    unsigned long port = 8080;
    int option;

    while ((option = getopt(argc, argv, "b:p:u:")) != -1) {
        switch (option) {
        case 'b':
            address = optarg;
            break;
        case 'p':
            port = strtoul(optarg, NULL, 10);
            break;
        case 'u':
            t.ui_path = optarg;
            break;
        default:
            fprintf(stderr, "usage: baton-telemetry [-b address] [-p port] [-u ui file]\n");
            return 2;
        }
    }
    signal(SIGPIPE, SIG_IGN);
    os_set_priority(TELEMETRY_PRIORITY);
    const int listener = listen_on(address, (uint16_t)port);
    if (listener < 0) {
        LOG("cannot listen on %s:%lu: %s", address, port, strerror(errno));
        return 1;
    }
    LOG("http://%s:%lu", address, port);
    t.plant = ipc_open_waiting(BATON_PATH_PLANT);
    t.front = ipc_open_waiting(BATON_PATH_STATUS);

    for (uint64_t next = os_now_ns();; next += FRAME_NS) {
        uint64_t now;
        while ((now = os_now_ns()) < next) {
            struct pollfd pfd = {.fd = listener, .events = POLLIN};
            if (poll(&pfd, 1, (int)((next - now) / NS_PER_MS) + 1) > 0) {
                accept_viewer(&t, listener);
            }
        }
        broadcast(&t);
        if (now > next + NS_PER_S) {
            next = now; /* do not try to catch up after a long pause */
        }
    }
}
