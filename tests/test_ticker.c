#include "check.h"
#include "os.h"
#include "os_common.h"

static struct os_ticker ticker_at(uint64_t next_ns)
{
    return (struct os_ticker){.next_ns = next_ns, .period_ns = 2000};
}

static void test_on_time_release_skips_nothing(void)
{
    struct os_ticker t = ticker_at(10000);
    uint64_t skipped;
    CHECK(os_ticker_release(&t, 10500, &skipped) == 10000);
    CHECK(skipped == 0);
    CHECK(t.next_ns == 12000);
}

static void test_late_release_takes_the_latest_and_counts_the_rest(void)
{
    struct os_ticker t = ticker_at(10000);
    uint64_t skipped;
    /* Woken at 16500: releases at 10000, 12000 and 14000 passed, 16000 is the one to run. */
    CHECK(os_ticker_release(&t, 16500, &skipped) == 16000);
    CHECK(skipped == 3);
    CHECK(t.next_ns == 18000);
}

static void test_schedule_never_drifts(void)
{
    struct os_ticker t = ticker_at(10000);
    uint64_t skipped;
    os_ticker_release(&t, 15999, &skipped);
    CHECK(skipped == 2);
    CHECK(os_ticker_release(&t, 16000, &skipped) == 16000);
    CHECK(skipped == 0);
}

int main(void)
{
    test_on_time_release_skips_nothing();
    test_late_release_takes_the_latest_and_counts_the_rest();
    test_schedule_never_drifts();
    return 0;
}
