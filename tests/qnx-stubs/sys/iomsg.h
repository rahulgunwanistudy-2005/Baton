#ifndef STUB_SYS_IOMSG_H
#define STUB_SYS_IOMSG_H
#include <stdint.h>
#define _IO_MSG 0x113
struct _io_msg {
    uint16_t type, combine_len, mgrid, subtype;
};
typedef union {
    struct _io_msg i;
} io_msg_t;
typedef struct _io_pulse io_pulse_t;
#endif
