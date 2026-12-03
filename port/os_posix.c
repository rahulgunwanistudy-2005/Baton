/* Development host (Linux, macOS) implementation of os.h. */
#include "os.h"

#include <sched.h>
#include <time.h>

#include "os_common.h"

uint64_t os_cycles_ns(void)
{
    return os_now_ns();
}

void os_set_priority(int priority)
{
    const struct sched_param param = {.sched_priority = priority};
    pthread_setschedparam(pthread_self(), SCHED_RR, &param); /* needs privileges on Linux */
}

int os_thread_start(pthread_t *thread, int priority, void *(*fn)(void *), void *arg)
{
    (void)priority;
    return -pthread_create(thread, NULL, fn, arg);
}

void os_cond_init(pthread_cond_t *cond)
{
#ifdef __APPLE__
    pthread_cond_init(cond, NULL);
#else
    pthread_condattr_t attr;
    pthread_condattr_init(&attr);
    pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
    pthread_cond_init(cond, &attr);
    pthread_condattr_destroy(&attr);
#endif
}

int os_cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex, uint64_t timeout_ns)
{
#ifdef __APPLE__
    const struct timespec ts = os_timespec(timeout_ns);
    return -pthread_cond_timedwait_relative_np(cond, mutex, &ts);
#else
    const struct timespec ts = os_timespec(os_now_ns() + timeout_ns);
    return -pthread_cond_timedwait(cond, mutex, &ts);
#endif
}

int os_ticker_start(struct os_ticker *ticker, uint64_t period_ns)
{
    ticker->period_ns = period_ns;
    ticker->next_ns = os_now_ns() + period_ns;
    return 0;
}

uint64_t os_ticker_wait(struct os_ticker *ticker)
{
    const uint64_t released = ticker->next_ns;
    const uint64_t now = os_now_ns();
    if (released > now) {
        os_sleep_ns(released - now);
    }
    ticker->next_ns += ticker->period_ns;
    return released;
}

short os_spawn_set_priority(posix_spawnattr_t *attr, int priority)
{
    (void)attr;
    (void)priority;
    return 0;
}
