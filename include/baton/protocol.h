/*
 * Wire protocol. Everything that crosses a process boundary is defined here.
 *
 *   client  -> front    request (op HANDLE) on /dev/baton/controller or /dev/baton/actuator
 *   front   -> backend  request (HANDLE, EXPORT, IMPORT) on the backend's private channel
 *   cli     -> front    command on /dev/baton/ctl
 *   anyone  -> front    status query on /dev/baton/status
 */
#ifndef BATON_PROTOCOL_H
#define BATON_PROTOCOL_H

#include <stdint.h>

#define BATON_PATH_CTL "/dev/baton/ctl"       /* commands; operator only */
#define BATON_PATH_STATUS "/dev/baton/status" /* read-only */
#define BATON_PATH_CONTROLLER "/dev/baton/controller"
#define BATON_PATH_ACTUATOR "/dev/baton/actuator"
#define BATON_PATH_PLANT "/dev/plant"
#define BATON_SHM_LOOP "/baton.loop"

#define BATON_PAYLOAD_MAX 64
#define BATON_STATE_MAX 256
#define BATON_NAME_MAX 48
#define BATON_TEXT_MAX 112

/* ---- Requests handled by a backend ---------------------------------------------- */

enum baton_op {
    BATON_OP_HANDLE = 1,
    BATON_OP_EXPORT = 2,
    BATON_OP_IMPORT = 3,
};

struct baton_request {
    uint32_t op;
    uint32_t len;
    uint64_t seq; /* assigned by the front; echoed in exported state */
    uint8_t payload[BATON_PAYLOAD_MAX];
};

struct baton_reply {
    uint32_t len;
    uint32_t reserved;
    uint8_t payload[BATON_PAYLOAD_MAX];
};

/* Versioned state handed from one backend version to the next. */
struct baton_state {
    uint32_t schema;
    uint32_t len;
    uint64_t seq; /* last request included in this state */
    uint32_t crc; /* over schema, len, seq and data */
    uint32_t reserved;
    uint8_t data[BATON_STATE_MAX];
};

struct baton_import {
    uint32_t op;
    uint32_t reserved;
    struct baton_state state;
};

/* ---- Payloads of the two demo lanes --------------------------------------------- */

struct ctl_input {
    double x;      /* cart position, m */
    double theta;  /* pole angle from upright, rad */
    double target; /* requested cart position, m */
    double dt;     /* control period, s */
};

struct ctl_output {
    double force; /* N */
};

struct act_input {
    double force; /* N */
};

struct act_output {
    int32_t counts; /* DAC code */
    int32_t reserved;
};

/* ---- Plant ----------------------------------------------------------------------- */

enum plant_op {
    PLANT_OP_READ = 1,
    PLANT_OP_WRITE = 2, /* value: DAC counts */
};

struct plant_request {
    uint32_t op;
    int32_t value;
};

struct plant_sample {
    double x, theta;         /* encoder readings */
    double true_x, true_theta;
    double force;            /* N actually applied, offset error included */
    uint64_t falls;          /* times the pole fell or the cart left the track */
    uint64_t pushes;
};

/* ---- Control interface ------------------------------------------------------------ */

enum baton_lane_id {
    LANE_CONTROLLER = 0,
    LANE_ACTUATOR = 1,
    LANE_COUNT = 2,
};

enum baton_ctl_op {
    CTL_DEPLOY = 1,
    CTL_ROLLBACK = 2,
    CTL_SOAK = 3, /* swap back and forth `arg` times, for testing */
};

#define DEPLOY_FORCE 0x1u /* skip the shadow gate */

struct baton_ctl {
    uint32_t op;
    uint32_t lane;
    uint32_t flags;
    int32_t arg;          /* CTL_DEPLOY: declared output change; CTL_SOAK: swap count */
    char version[BATON_NAME_MAX];
};

struct baton_status_query {
    uint64_t since_event; /* return only events with a larger id */
};

enum baton_phase {
    PHASE_STEADY = 0,
    PHASE_SHADOW = 1,
    PHASE_CUTOVER = 2,
    PHASE_PROBATION = 3,
    PHASE_REVIVE = 4,
    PHASE_DOWN = 5,
};

enum baton_event_type {
    EVENT_DEPLOY = 1,
    EVENT_PROMOTED,
    EVENT_REJECTED,
    EVENT_COMMITTED,
    EVENT_ROLLED_BACK,
    EVENT_REVIVED,
    EVENT_SOAKED,
    EVENT_FAILED,
};

struct baton_event {
    uint64_t id;
    uint64_t time_ns;
    uint64_t seq; /* lane request index the event refers to */
    uint32_t lane;
    uint32_t type;
    char text[BATON_TEXT_MAX];
};

struct baton_lane_status {
    uint32_t phase;
    uint32_t streak; /* consecutive passes so far */
    uint32_t gate;   /* passes needed */
    uint32_t reserved;
    uint64_t requests;
    uint64_t replied;
    uint64_t dropped; /* requests answered with an error */
    uint64_t held;    /* requests that waited through a swap */
    uint64_t swaps;
    uint64_t rollbacks;
    uint64_t rejects;
    uint64_t revives;
    uint64_t last_swap_ns;
    uint64_t max_swap_ns;
    char active[BATON_NAME_MAX];
    char other[BATON_NAME_MAX]; /* shadow candidate, or warm standby */
    double output;              /* latest active and candidate outputs */
    double other_output;
    double ghost_x; /* closed-loop twin of the candidate */
    double ghost_theta;
    uint32_t ghost_live;
    uint32_t reserved2;
};

#define BATON_STATUS_EVENTS 24

struct baton_status {
    uint64_t now_ns;
    uint64_t start_ns;
    struct baton_lane_status lane[LANE_COUNT];
    uint32_t event_count;
    uint32_t reserved;
    struct baton_event events[BATON_STATUS_EVENTS]; /* oldest first */
};

/* Written by the control loop, read by telemetry. Lives in BATON_SHM_LOOP. */
struct loop_stats {
    _Atomic uint64_t period_ns;
    _Atomic uint64_t ticks;
    _Atomic uint64_t missed;
    _Atomic uint64_t errors;
    _Atomic uint64_t worst_ns;
};

#endif
