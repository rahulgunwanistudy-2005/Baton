#include "cartpole.h"

#include <math.h>

static const double GRAVITY = 9.81;
static const double CART_MASS = 1.0;
static const double POLE_MASS = 0.1;
static const double POLE_HALF_LENGTH = 0.5;
static const double CART_FRICTION = 0.1;

static struct cartpole derivative(const struct cartpole *s, double force)
{
    const double total = CART_MASS + POLE_MASS;
    const double sn = sin(s->theta), cs = cos(s->theta);
    const double drive = (force - CART_FRICTION * s->v +
                          POLE_MASS * POLE_HALF_LENGTH * s->omega * s->omega * sn) / total;
    const double alpha = (GRAVITY * sn - cs * drive) /
                         (POLE_HALF_LENGTH * (4.0 / 3.0 - POLE_MASS * cs * cs / total));
    return (struct cartpole){
        .x = s->v,
        .v = drive - POLE_MASS * POLE_HALF_LENGTH * alpha * cs / total,
        .theta = s->omega,
        .omega = alpha,
    };
}

static struct cartpole advance(const struct cartpole *s, const struct cartpole *d, double dt)
{
    return (struct cartpole){s->x + d->x * dt, s->v + d->v * dt, s->theta + d->theta * dt,
                             s->omega + d->omega * dt};
}

/* Classic fourth-order Runge-Kutta. */
void cartpole_step(struct cartpole *s, double force, double dt)
{
    const struct cartpole k1 = derivative(s, force);
    const struct cartpole s2 = advance(s, &k1, dt / 2);
    const struct cartpole k2 = derivative(&s2, force);
    const struct cartpole s3 = advance(s, &k2, dt / 2);
    const struct cartpole k3 = derivative(&s3, force);
    const struct cartpole s4 = advance(s, &k3, dt);
    const struct cartpole k4 = derivative(&s4, force);

    s->x += dt / 6 * (k1.x + 2 * k2.x + 2 * k3.x + k4.x);
    s->v += dt / 6 * (k1.v + 2 * k2.v + 2 * k3.v + k4.v);
    s->theta += dt / 6 * (k1.theta + 2 * k2.theta + 2 * k3.theta + k4.theta);
    s->omega += dt / 6 * (k1.omega + 2 * k2.omega + 2 * k3.omega + k4.omega);
}

bool cartpole_in_bounds(const struct cartpole *s)
{
    /* Written so that a NaN counts as out of bounds. */
    return fabs(s->x) <= CARTPOLE_TRACK_HALF && fabs(s->theta) <= CARTPOLE_ANGLE_MAX;
}
