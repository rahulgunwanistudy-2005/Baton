#include <stdint.h>
struct qtime_entry {
    uint64_t cycles_per_sec;
};
extern struct qtime_entry *stub_qtime;
#define SYSPAGE_ENTRY(entry) (stub_##entry)
