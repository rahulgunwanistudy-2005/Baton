/* Cart-pole dynamics, shared by the plant simulator and the front's shadow judge. */
#ifndef BATON_PLANT_CARTPOLE_H
#define BATON_PLANT_CARTPOLE_H

#include <stdbool.h>

#define CARTPOLE_FORCE_MAX 20.0    /* N */
#define CARTPOLE_TRACK_HALF 1.2    /* m */
#define CARTPOLE_ANGLE_MAX 0.6     /* rad; beyond this the pole has fallen */

/* Motor amplifier: 12-bit DAC, mid-scale nominally zero force. */
#define DAC_MAX 4095
#define DAC_MID 2048
#define DAC_NEWTONS_PER_COUNT (CARTPOLE_FORCE_MAX / 2048.0)
/* This unit's amplifier is offset. Driver v1 does not know that; v2 does. */
#define DAC_TRUE_OFFSET 120

struct cartpole {
    double x, v, theta, omega;
};

void cartpole_step(struct cartpole *s, double force, double dt);
bool cartpole_in_bounds(const struct cartpole *s);

#endif
