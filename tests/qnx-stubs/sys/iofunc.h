#ifndef STUB_SYS_IOFUNC_H
#define STUB_SYS_IOFUNC_H
#include <sys/resmgr.h>
#include <sys/stat.h>

typedef struct _iofunc_attr {
    mode_t mode;
} iofunc_attr_t;
typedef struct _iofunc_ocb {
    iofunc_attr_t *attr;
} iofunc_ocb_t;
#define RESMGR_OCB_T iofunc_ocb_t
#define RESMGR_HANDLE_T iofunc_attr_t

typedef struct {
    unsigned nfuncs;
} resmgr_connect_funcs_t;
typedef struct {
    unsigned nfuncs;
    int (*msg)(resmgr_context_t *, io_msg_t *, RESMGR_OCB_T *);
    int (*unblock)(resmgr_context_t *, io_pulse_t *, RESMGR_OCB_T *);
} resmgr_io_funcs_t;

void iofunc_func_init(unsigned nconnect, resmgr_connect_funcs_t *connect, unsigned nio,
                      resmgr_io_funcs_t *io);
void iofunc_attr_init(iofunc_attr_t *attr, mode_t mode, iofunc_attr_t *dattr, void *info);
int iofunc_unblock_default(resmgr_context_t *ctp, io_pulse_t *msg, iofunc_ocb_t *ocb);
int resmgr_attach(dispatch_t *dpp, resmgr_attr_t *attr, const char *path,
                  enum _file_type file_type, unsigned flags,
                  const resmgr_connect_funcs_t *connect_funcs,
                  const resmgr_io_funcs_t *io_funcs, RESMGR_HANDLE_T *handle);
#endif
