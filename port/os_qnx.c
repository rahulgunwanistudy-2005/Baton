/* QNX 8.0 implementation of os.h. */
#include "os.h"

#include <errno.h>
#include <sched.h>
#include <signal.h>
#include <sys/neutrino.h>
#include <sys/netmgr.h>
#include <sys/syspage.h>
#include <time.h>

#include "os_common.h"

#define TICK_PULSE (_PULSE_CODE_MINAVAIL + 1)

uint64_t os_cycles_ns(void)
{
    static uint64_t cycles_per_sec;
    if (cycles_per_sec == 0) {
        cycles_per_sec = SYSPAGE_ENTRY(qtime)->cycles_per_sec;
    }
    uint64_t cycles = ClockCycles();
    return cycles / cycles_per_sec * NS_PER_S +
           cycles % cycles_per_sec * NS_PER_S / cycles_per_sec;
}

void os_set_priority(int priority)
{
    pthread_setschedprio(pthread_self(), priority);
}

int os_thread_start(pthread_t *thread, int priority, void *(*fn)(void *), void *arg)
{
    pthread_attr_t attr;
    struct sched_param param = {.sched_priority = priority};

    pthread_attr_init(&attr);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&attr, SCHED_RR);
    pthread_attr_setschedparam(&attr, &param);
    return -pthread_create(thread, &attr, fn, arg);
}

void os_cond_init(pthread_cond_t *cond)
{
    pthread_condattr_t attr;
    pthread_condattr_init(&attr);
    pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
    pthread_cond_init(cond, &attr);
    pthread_condattr_destroy(&attr);
}

int os_cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex, uint64_t timeout_ns)
{
    const struct timespec ts = os_timespec(os_now_ns() + timeout_ns);
    return -pthread_cond_timedwait(cond, mutex, &ts);
}

int os_ticker_start(struct os_ticker *ticker, uint64_t period_ns)
{
    struct sigevent event;
    timer_t timer;

    ticker->channel = ChannelCreate(_NTO_CHF_PRIVATE);
    if (ticker->channel == -1) {
        return -errno;
    }
    ticker->connection =
        ConnectAttach(ND_LOCAL_NODE, 0, ticker->channel, _NTO_SIDE_CHANNEL, 0);
    /*
     * Receiving a pulse sets the thread to the pulse's priority. PRIO_INHERIT does not mean
     * "keep mine" for a timer: on QNX 8.0 it dropped the loop from 50 to 10. So name ours.
     */
    struct sched_param param;
    int policy;
    pthread_getschedparam(pthread_self(), &policy, &param);
    SIGEV_PULSE_INIT(&event, ticker->connection, param.sched_priority, TICK_PULSE, 0);
    if (timer_create(CLOCK_MONOTONIC, &event, &timer) == -1) {
        return -errno;
    }
    ticker->period_ns = period_ns;
    ticker->next_ns = os_now_ns() + period_ns;
    const struct itimerspec spec = {
        .it_value = os_timespec(ticker->next_ns),
        .it_interval = os_timespec(period_ns),
    };
    return timer_settime(timer, TIMER_ABSTIME, &spec, NULL) == -1 ? -errno : 0;
}

uint64_t os_ticker_wait(struct os_ticker *ticker, uint64_t *skipped)
{
    /*
     * The kernel merges expirations it could not deliver, so pulses are not one per
     * period. Wait for one at or after the next release; earlier ones were for releases
     * already skipped.
     */
    struct _pulse pulse;
    uint64_t now;
    do {
        MsgReceivePulse(ticker->channel, &pulse, sizeof(pulse), NULL);
        now = os_now_ns();
    } while (pulse.code != TICK_PULSE || now < ticker->next_ns);
    return os_ticker_release(ticker, now, skipped);
}

short os_spawn_set_priority(posix_spawnattr_t *attr, int priority)
{
    const struct sched_param param = {.sched_priority = priority};
    posix_spawnattr_setschedpolicy(attr, SCHED_RR);
    posix_spawnattr_setschedparam(attr, &param);
    return POSIX_SPAWN_SETSCHEDULER;
}
