/*
 * Development host emulation of QNX message passing over Unix stream sockets.
 *
 * Every frame carries a tag so that a reply arriving after its caller timed out is
 * recognised and dropped. A public path such as /dev/baton/controller becomes a socket
 * file in $BATON_RUN (default /tmp/baton).
 */
#include "ipc.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include "os.h"

#define MAX_CONNECTIONS 64
#define MAX_SERVED_FDS 1024

struct frame {
    uint32_t len;
    uint32_t tag;
    int32_t status; /* 0, or the errno passed to ipc_fail() */
};

/* A descriptor number can be reused after its client leaves, so a reply checks that the
 * connection generation in its rcvid is still current. */
static struct {
    pthread_mutex_t lock;
    uint16_t generation[MAX_SERVED_FDS];
} served = {.lock = PTHREAD_MUTEX_INITIALIZER};

static ipc_rcvid make_rcvid(int fd, uint16_t generation, uint32_t tag)
{
    return (ipc_rcvid)(((uint64_t)generation << 48) | ((uint64_t)(unsigned)fd << 32) | tag);
}

static int wait_for(int fd, short events, uint64_t deadline_ns)
{
    for (;;) {
        int timeout_ms = -1;
        if (deadline_ns != 0) {
            const uint64_t now = os_now_ns();
            if (now >= deadline_ns) {
                return -ETIMEDOUT;
            }
            timeout_ms = (int)((deadline_ns - now) / NS_PER_MS) + 1;
        }
        struct pollfd pfd = {.fd = fd, .events = events};
        const int n = poll(&pfd, 1, timeout_ms);
        if (n > 0) {
            return 0;
        }
        if (n < 0 && errno != EINTR) {
            return -errno;
        }
    }
}

static int read_full(int fd, void *buf, size_t len, uint64_t deadline_ns)
{
    char *p = buf;
    while (len > 0) {
        int rc = wait_for(fd, POLLIN, deadline_ns);
        if (rc != 0) {
            return rc;
        }
        const ssize_t n = read(fd, p, len);
        if (n == 0) {
            return -ESRCH; /* peer died */
        }
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN) {
                continue;
            }
            return errno == ECONNRESET ? -ESRCH : -errno;
        }
        p += n;
        len -= (size_t)n;
    }
    return 0;
}

static int write_frame(int fd, const struct frame *frame, const void *data)
{
    char buf[sizeof(*frame) + IPC_MSG_MAX];
    size_t len = sizeof(*frame) + frame->len;
    const char *p = buf;

    memcpy(buf, frame, sizeof(*frame));
    if (frame->len > 0) {
        memcpy(buf + sizeof(*frame), data, frame->len);
    }
    while (len > 0) {
        const ssize_t n = write(fd, p, len);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return errno == EPIPE || errno == ECONNRESET ? -ESRCH : -errno;
        }
        p += n;
        len -= (size_t)n;
    }
    return 0;
}

static int socket_address(const char *address, struct sockaddr_un *sun)
{
    const char *run = getenv("BATON_RUN");
    char name[IPC_ADDRESS_MAX];
    int n;

    *sun = (struct sockaddr_un){.sun_family = AF_UNIX};
    if (address[0] == '@') {
        n = snprintf(sun->sun_path, sizeof(sun->sun_path), "%s", address + 1);
    } else {
        snprintf(name, sizeof(name), "%s", address);
        for (char *p = name; *p != '\0'; p++) {
            if (*p == '/') {
                *p = '_';
            }
        }
        n = snprintf(sun->sun_path, sizeof(sun->sun_path), "%s/%s",
                     run != NULL ? run : "/tmp/baton", name);
    }
    return n < (int)sizeof(sun->sun_path) ? 0 : -ENAMETOOLONG;
}

static int listen_at(const char *address, unsigned mode)
{
    struct sockaddr_un sun;
    const int rc = socket_address(address, &sun);
    if (rc != 0) {
        return rc;
    }
    char dir[sizeof(sun.sun_path)];
    memcpy(dir, sun.sun_path, sizeof(dir));
    char *slash = strrchr(dir, '/');
    if (slash != NULL) {
        *slash = '\0';
        mkdir(dir, 0700);
    }
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        return -errno;
    }
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    unlink(sun.sun_path);
    if (bind(fd, (struct sockaddr *)&sun, sizeof(sun)) == -1 ||
        chmod(sun.sun_path, (mode_t)mode) == -1 || listen(fd, 16) == -1) {
        const int error = errno;
        close(fd);
        return -error;
    }
    return fd;
}

static void drop_connection(int fd)
{
    pthread_mutex_lock(&served.lock);
    served.generation[fd]++;
    close(fd);
    pthread_mutex_unlock(&served.lock);
}

/* Read one request and hand it to the service. Returns 0 while the client is alive. */
static int serve_one(int fd, const struct ipc_service *svc, char *buf)
{
    struct frame frame;
    int rc = read_full(fd, &frame, sizeof(frame), 0);
    if (rc == 0 && frame.len > IPC_MSG_MAX) {
        rc = -EMSGSIZE;
    }
    if (rc == 0) {
        rc = read_full(fd, buf, frame.len, 0);
    }
    if (rc == 0) {
        const struct ipc_message m = {
            .rcvid = make_rcvid(fd, served.generation[fd], frame.tag),
            .data = buf,
            .len = frame.len,
        };
        svc->on_message(svc->ctx, &m);
    }
    return rc;
}

static void serve_forever(int listener, const struct ipc_service *svc)
{
    _Alignas(16) char buf[IPC_MSG_MAX];
    struct pollfd fds[1 + MAX_CONNECTIONS] = {{.fd = listener, .events = POLLIN}};
    nfds_t count = 1;

    signal(SIGPIPE, SIG_IGN);
    for (;;) {
        if (poll(fds, count, -1) < 0) {
            continue;
        }
        for (nfds_t i = count; i-- > 1;) {
            if (fds[i].revents != 0 && serve_one(fds[i].fd, svc, buf) != 0) {
                drop_connection(fds[i].fd);
                fds[i] = fds[--count];
            }
        }
        if (fds[0].revents & POLLIN) {
            const int fd = accept(listener, NULL, NULL);
            if (fd < 0) {
                continue;
            }
            if (count > MAX_CONNECTIONS || fd >= MAX_SERVED_FDS) {
                close(fd);
                continue;
            }
            fcntl(fd, F_SETFD, FD_CLOEXEC);
            fds[count++] = (struct pollfd){.fd = fd, .events = POLLIN};
        }
    }
}

int ipc_serve(const char *path, const struct ipc_service *svc)
{
    const int listener = listen_at(path, svc->mode);
    if (listener < 0) {
        return listener;
    }
    serve_forever(listener, svc);
    return 0;
}

int ipc_serve_private(int announce_fd, const struct ipc_service *svc)
{
    const char *run = getenv("BATON_RUN");
    char address[IPC_ADDRESS_MAX];

    snprintf(address, sizeof(address), "@%s/backend.%d", run != NULL ? run : "/tmp/baton",
             (int)getpid());
    const int listener = listen_at(address, 0600);
    if (listener < 0) {
        return listener;
    }
    dprintf(announce_fd, "%s\n", address);
    close(announce_fd);
    serve_forever(listener, svc);
    return 0;
}

int ipc_open(const char *address)
{
    struct sockaddr_un sun;
    const int rc = socket_address(address, &sun);
    if (rc != 0) {
        return rc;
    }
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        return -errno;
    }
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    signal(SIGPIPE, SIG_IGN);
    if (connect(fd, (struct sockaddr *)&sun, sizeof(sun)) == -1) {
        const int error = errno;
        close(fd);
        return -error;
    }
    return fd;
}

void ipc_close(int conn)
{
    if (conn >= 0) {
        close(conn);
    }
}

ssize_t ipc_call(int conn, const void *req, size_t len, void *rep, size_t cap,
                 uint64_t timeout_ns)
{
    static _Atomic uint32_t next_tag;
    const uint64_t deadline = timeout_ns != 0 ? os_now_ns() + timeout_ns : 0;
    struct frame frame = {.len = (uint32_t)len, .tag = ++next_tag};
    const uint32_t tag = frame.tag;
    char discard[IPC_MSG_MAX];

    int rc = write_frame(conn, &frame, req);
    while (rc == 0) {
        rc = read_full(conn, &frame, sizeof(frame), deadline);
        if (rc != 0) {
            break;
        }
        const int mine = frame.tag == tag;
        if (frame.len > IPC_MSG_MAX || (mine && frame.len > cap)) {
            return -EMSGSIZE;
        }
        rc = read_full(conn, mine ? rep : discard, frame.len, deadline);
        if (rc == 0 && mine) {
            return frame.status != 0 ? -frame.status : (ssize_t)frame.len;
        }
    }
    return rc;
}

static int send_reply(ipc_rcvid rcvid, const void *rep, size_t len, int status)
{
    const int fd = (int)((uint64_t)rcvid >> 32 & 0xffff);
    const uint16_t generation = (uint16_t)((uint64_t)rcvid >> 48);
    const struct frame frame = {
        .len = (uint32_t)len, .tag = (uint32_t)rcvid, .status = status};

    pthread_mutex_lock(&served.lock);
    const int rc =
        served.generation[fd] == generation ? write_frame(fd, &frame, rep) : -ESRCH;
    pthread_mutex_unlock(&served.lock);
    return rc;
}

int ipc_reply(ipc_rcvid rcvid, const void *rep, size_t len)
{
    return send_reply(rcvid, rep, len, 0);
}

int ipc_fail(ipc_rcvid rcvid, int error)
{
    return send_reply(rcvid, NULL, 0, error);
}
