/* Helpers shared by the os.h implementations. Not part of the port API. */
#ifndef BATON_PORT_OS_COMMON_H
#define BATON_PORT_OS_COMMON_H

#include <spawn.h>
#include <stdint.h>
#include <time.h>

struct timespec os_timespec(uint64_t ns);

/* Make the child start at this priority. Returns the spawn flags this needs. */
short os_spawn_set_priority(posix_spawnattr_t *attr, int priority);

#endif
