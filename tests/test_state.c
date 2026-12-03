#include <string.h>

#include "check.h"
#include "state.h"

static struct baton_state sample(uint64_t seq)
{
    struct baton_state s = {.schema = 2, .len = 5, .seq = seq};
    memcpy(s.data, "hello", 5);
    state_seal(&s);
    return s;
}

static void test_crc_matches_the_standard_check_value(void)
{
    CHECK(crc32_of("123456789", 9, 0) == 0xCBF43926u);
    CHECK(crc32_of("6789", 4, crc32_of("12345", 5, 0)) == 0xCBF43926u);
}

static void test_seal_detects_any_change(void)
{
    struct baton_state s = sample(7);
    CHECK(state_valid(&s));
    s.data[0] ^= 1;
    CHECK(!state_valid(&s));
    s = sample(7);
    s.seq++;
    CHECK(!state_valid(&s));
    s = sample(7);
    s.len = BATON_STATE_MAX + 1;
    CHECK(!state_valid(&s));
}

static void test_checkpoint_survives_a_torn_write(void)
{
    struct checkpoint cp = {0};
    struct baton_state out, older = sample(1), newer = sample(2);

    CHECK(!checkpoint_load(&cp, &out));
    checkpoint_store(&cp, &older);
    checkpoint_store(&cp, &newer);
    CHECK(checkpoint_load(&cp, &out) && out.seq == 2);

    cp.slot[cp.newest].data[0] ^= 0xff;
    CHECK(checkpoint_load(&cp, &out) && out.seq == 1);
}

int main(void)
{
    test_crc_matches_the_standard_check_value();
    test_seal_detects_any_change();
    test_checkpoint_survives_a_torn_write();
    return 0;
}
