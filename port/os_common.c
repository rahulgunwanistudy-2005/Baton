/* The parts of os.h that are plain POSIX on every platform. */
#include "os_common.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "os.h"

extern char **environ;

struct timespec os_timespec(uint64_t ns)
{
    return (struct timespec){.tv_sec = (time_t)(ns / NS_PER_S), .tv_nsec = (long)(ns % NS_PER_S)};
}

uint64_t os_now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * NS_PER_S + (uint64_t)ts.tv_nsec;
}

void os_sleep_ns(uint64_t ns)
{
    struct timespec ts = os_timespec(ns);
    while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
    }
}

void os_mutex_init(pthread_mutex_t *mutex)
{
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_setprotocol(&attr, PTHREAD_PRIO_INHERIT);
    pthread_mutex_init(mutex, &attr);
    pthread_mutexattr_destroy(&attr);
}

/* Read one newline-terminated address within the timeout. */
static int read_address(int fd, char *address, size_t cap, uint64_t timeout_ns)
{
    const uint64_t deadline = os_now_ns() + timeout_ns;
    size_t used = 0;

    while (used + 1 < cap) {
        const uint64_t now = os_now_ns();
        struct pollfd pfd = {.fd = fd, .events = POLLIN};
        if (now >= deadline) {
            return -ETIMEDOUT;
        }
        if (poll(&pfd, 1, (int)((deadline - now) / NS_PER_MS) + 1) <= 0) {
            continue;
        }
        const ssize_t n = read(fd, address + used, 1);
        if (n == 0) {
            return -ECHILD; /* exited before announcing */
        }
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -errno;
        }
        if (address[used] == '\n') {
            address[used] = '\0';
            return 0;
        }
        used++;
    }
    return -ENAMETOOLONG;
}

pid_t os_spawn_server(char *const argv[], int priority, char *address, size_t cap,
                      uint64_t timeout_ns)
{
    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attr;
    int fds[2];
    pid_t pid;

    if (pipe(fds) == -1) {
        return -errno;
    }
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    if (fds[1] != OS_ANNOUNCE_FD) {
        fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    }
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, fds[1], OS_ANNOUNCE_FD);
    posix_spawnattr_init(&attr);
    posix_spawnattr_setpgroup(&attr, 0);
    posix_spawnattr_setflags(
        &attr, (short)(POSIX_SPAWN_SETPGROUP | os_spawn_set_priority(&attr, priority)));

    int rc = posix_spawn(&pid, argv[0], &actions, &attr, argv, environ);
    posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&actions);
    close(fds[1]);
    if (rc == 0) {
        rc = -read_address(fds[0], address, cap, timeout_ns);
        if (rc != 0) {
            os_kill(pid);
        }
    }
    close(fds[0]);
    return rc == 0 ? pid : -rc;
}

void os_kill(pid_t pid)
{
    if (pid > 0) {
        kill(pid, SIGKILL);
        while (waitpid(pid, NULL, 0) == -1 && errno == EINTR) {
        }
    }
}

void *os_shm_map(const char *name, size_t size, int create)
{
    const int fd = shm_open(name, create ? O_RDWR | O_CREAT : O_RDONLY, 0600);
    if (fd == -1) {
        return NULL;
    }
    struct stat st;
    void *map = MAP_FAILED;
    /* macOS allows ftruncate on a shared memory object only once. */
    if (fstat(fd, &st) == 0 &&
        ((size_t)st.st_size >= size || (create && ftruncate(fd, (off_t)size) == 0))) {
        map = mmap(NULL, size, create ? PROT_READ | PROT_WRITE : PROT_READ, MAP_SHARED, fd, 0);
    }
    close(fd);
    return map == MAP_FAILED ? NULL : map;
}

void os_shm_unlink(const char *name)
{
    shm_unlink(name);
}

uint64_t os_ticker_release(struct os_ticker *ticker, uint64_t now, uint64_t *skipped)
{
    *skipped = 0;
    if (now >= ticker->next_ns + ticker->period_ns) {
        *skipped = (now - ticker->next_ns) / ticker->period_ns;
        ticker->next_ns += *skipped * ticker->period_ns;
    }
    const uint64_t released = ticker->next_ns;
    ticker->next_ns += ticker->period_ns;
    return released;
}
