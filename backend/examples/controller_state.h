/*
 * State layouts of the controller line.
 *
 * Schema 1 keeps filtered velocities. Schema 2 keeps an observer estimate and the force it
 * last applied. Schema 2 can adopt schema 1, so an upgrade keeps the velocity estimate and
 * the motor sees no jolt.
 */
#ifndef CONTROLLER_STATE_H
#define CONTROLLER_STATE_H

#include <stdint.h>

struct controller_state_v1 {
    double x, theta;   /* previous readings */
    double v, omega;   /* filtered velocities */
    uint32_t primed;
    uint32_t reserved;
};

struct controller_state_v2 {
    double x, v, theta, omega; /* observer estimate */
    double force;              /* last output, drives the prediction */
    uint32_t primed;
    uint32_t reserved;
};

#endif
