/* Clocks, priorities, processes and shared memory. */
#ifndef BATON_PORT_OS_H
#define BATON_PORT_OS_H

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define NS_PER_US 1000ULL
#define NS_PER_MS 1000000ULL
#define NS_PER_S 1000000000ULL

/* File descriptor on which a spawned backend announces its address. */
#define OS_ANNOUNCE_FD 3

uint64_t os_now_ns(void);      /* monotonic */
uint64_t os_cycles_ns(void);   /* highest resolution interval timer */
void os_sleep_ns(uint64_t ns);

/* Best effort: hosts without real-time privileges run at the default priority. */
void os_set_priority(int priority);
int os_thread_start(pthread_t *thread, int priority, void *(*fn)(void *), void *arg);

/* Mutex with priority inheritance, and a condition variable on the monotonic clock. */
void os_mutex_init(pthread_mutex_t *mutex);
void os_cond_init(pthread_cond_t *cond);
int os_cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex, uint64_t timeout_ns);

/* Periodic release: a timer pulse on QNX, absolute sleep elsewhere. */
struct os_ticker {
    uint64_t next_ns;
    uint64_t period_ns;
    int channel;
    int connection;
};
/* Releases wake the calling thread at the priority it has now. */
int os_ticker_start(struct os_ticker *ticker, uint64_t period_ns);
/*
 * Blocks until the next release and returns its nominal time. Releases that passed while
 * the caller was late, or that the system never delivered, are skipped rather than run in
 * a burst; *skipped says how many.
 */
uint64_t os_ticker_wait(struct os_ticker *ticker, uint64_t *skipped);

/* Start argv[0] and wait for the address it announces. Returns pid or negative errno. */
pid_t os_spawn_server(char *const argv[], int priority, char *address, size_t cap,
                      uint64_t timeout_ns);
void os_kill(pid_t pid);

/* Map a named shared memory object. With create nonzero it is zeroed if new. */
void *os_shm_map(const char *name, size_t size, int create);
void os_shm_unlink(const char *name);

#endif
