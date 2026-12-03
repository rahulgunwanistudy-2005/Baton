#include <math.h>
#include <string.h>

#include "check.h"
#include "judge.h"

static struct baton_reply counts(int32_t value)
{
    struct baton_reply r = {.len = sizeof(struct act_output)};
    const struct act_output out = {.counts = value};
    memcpy(r.payload, &out, sizeof(out));
    return r;
}

static struct baton_reply force(double value)
{
    struct baton_reply r = {.len = sizeof(struct ctl_output)};
    const struct ctl_output out = {.force = value};
    memcpy(r.payload, &out, sizeof(out));
    return r;
}

static void test_driver_must_match_exactly_unless_a_change_is_declared(void)
{
    const struct baton_reply a = counts(2048), same = counts(2048), off = counts(2168);
    CHECK(judge_driver(&a, &same, 0).pass);
    CHECK(!judge_driver(&a, &off, 0).pass);
    CHECK(judge_driver(&a, &off, 120).pass);
    CHECK(!judge_driver(&a, &off, 119).pass);
}

static void test_driver_range_is_never_waived(void)
{
    const struct baton_reply a = counts(DAC_MAX), over = counts(DAC_MAX + 1);
    struct baton_reply empty = {0};
    CHECK(!judge_driver(&a, &over, 1000).pass);
    CHECK(!judge_driver(&a, &empty, 1000).pass);
}

static void test_envelope_limits(void)
{
    const struct ctl_input calm = {.dt = 0.002};
    const struct baton_reply ok = force(5), big = force(20.1), bad = force(NAN),
                             jump = force(5 + ENVELOPE_SLEW + 0.1);
    struct envelope env = {0};

    CHECK(!judge_envelope(&env, &calm, &big).pass);
    CHECK(!judge_envelope(&env, &calm, &bad).pass);
    CHECK(judge_envelope(&env, &calm, &ok).pass);
    CHECK(!judge_envelope(&env, &calm, &jump).pass);
    CHECK(judge_envelope(&env, &calm, &ok).pass);

    const struct ctl_input edge = {.x = CARTPOLE_TRACK_HALF - 0.001, .dt = 0.002};
    env = (struct envelope){.primed = true, .x = CARTPOLE_TRACK_HALF - 0.005};
    const struct verdict leaving = judge_envelope(&env, &edge, &ok);
    CHECK(!leaving.pass);
}

static double fly_ghost(double k_x, double k_v, double k_theta, double k_omega)
{
    const struct ctl_input live = {.dt = 0.002};
    struct ghost g = {0};
    int steps = 0;

    ghost_start(&g, &live);
    for (; steps < 5000; steps++) {
        const struct cartpole *s = &g.state;
        double f = k_x * s->x + k_v * s->v + k_theta * s->theta + k_omega * s->omega;
        f = fmax(-CARTPOLE_FORCE_MAX, fmin(CARTPOLE_FORCE_MAX, f));
        if (!ghost_step(&g, f, live.dt).pass) {
            break;
        }
    }
    return steps;
}

static void test_ghost_separates_stable_from_unstable_gains(void)
{
    CHECK(fly_ghost(7.746, 9.378, 60.228, 15.503) == 5000);
    CHECK(fly_ghost(3.0, 4.5, 38.0, 9.0) == 5000);
    CHECK(fly_ghost(7.746, 9.378, 14.0, 4.0) < 1000);
    CHECK(fly_ghost(0, 0, 0, 0) < 1000);
}

int main(void)
{
    test_driver_must_match_exactly_unless_a_change_is_declared();
    test_driver_range_is_never_waived();
    test_envelope_limits();
    test_ghost_separates_stable_from_unstable_gains();
    return 0;
}
