#include <string.h>

#include "check.h"
#include "mirror.h"
#include "os.h"

int main(void)
{
    static struct mirror m;
    struct mirror_entry e = {0};

    mirror_init(&m);
    e.seq = 1;
    mirror_push(&m, &e); /* closed: ignored */
    CHECK(!mirror_pop(&m, &e, NS_PER_MS));

    mirror_open(&m);
    for (uint64_t i = 1; i <= MIRROR_CAPACITY; i++) {
        e.seq = i;
        mirror_push(&m, &e);
    }
    CHECK(!mirror_overflowed(&m));
    mirror_push(&m, &e);
    CHECK(mirror_overflowed(&m));
    for (uint64_t i = 1; i <= MIRROR_CAPACITY; i++) {
        CHECK(mirror_pop(&m, &e, NS_PER_MS) && e.seq == i);
    }
    CHECK(!mirror_pop(&m, &e, NS_PER_MS));

    mirror_open(&m);
    CHECK(!mirror_overflowed(&m));
    return 0;
}
