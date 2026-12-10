#ifndef STUB_SYS_IOFUNC_H
#define STUB_SYS_IOFUNC_H
struct _iofunc_attr;
struct _iofunc_ocb;
#ifndef RESMGR_OCB_T
#define RESMGR_OCB_T struct _iofunc_ocb
#endif
#ifndef RESMGR_HANDLE_T
#define RESMGR_HANDLE_T struct _iofunc_attr
#endif
#include <sys/resmgr.h>
#include <sys/stat.h>

typedef struct _iofunc_attr {
    mode_t mode;
} iofunc_attr_t;
typedef struct _iofunc_ocb {
    iofunc_attr_t *attr;
} iofunc_ocb_t;

void iofunc_func_init(unsigned nconnect, resmgr_connect_funcs_t *connect, unsigned nio,
                      resmgr_io_funcs_t *io);
void iofunc_attr_init(iofunc_attr_t *attr, mode_t mode, iofunc_attr_t *dattr, void *info);
int iofunc_unblock_default(resmgr_context_t *ctp, io_pulse_t *msg, iofunc_ocb_t *ocb);
#endif
