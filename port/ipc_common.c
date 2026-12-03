#include "ipc.h"

#include "os.h"

#define RETRY_NS (20 * NS_PER_MS)

int ipc_open_waiting(const char *path)
{
    int conn;
    while ((conn = ipc_open(path)) < 0) {
        os_sleep_ns(RETRY_NS);
    }
    return conn;
}
