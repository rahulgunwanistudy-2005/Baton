#ifndef STUB_SYS_RESMGR_H
#define STUB_SYS_RESMGR_H
#include <sys/iomsg.h>
#include <sys/neutrino.h>

/* As in QNX: these default to void unless <sys/iofunc.h> came first. */
#ifndef RESMGR_OCB_T
#define RESMGR_OCB_T void
#endif
#ifndef RESMGR_HANDLE_T
#define RESMGR_HANDLE_T void
#endif

typedef struct _dispatch dispatch_t;
typedef struct _resmgr_context {
    rcvid_t rcvid;
    struct _msg_info info;
    dispatch_t *dpp;
} resmgr_context_t;
typedef resmgr_context_t dispatch_context_t;

typedef struct _resmgr_attr {
    unsigned flags, nparts_max;
    size_t msg_max_size;
    int (*other_func)(resmgr_context_t *, void *);
    unsigned reserved[4];
} resmgr_attr_t;

#define _RESMGR_CONNECT_NFUNCS 1
#define _RESMGR_IO_NFUNCS 2
#define _RESMGR_NOREPLY (-2)
enum _file_type { _FTYPE_ANY = 0 };

typedef struct {
    unsigned nfuncs;
} resmgr_connect_funcs_t;
typedef struct {
    unsigned nfuncs;
    int (*msg)(resmgr_context_t *, io_msg_t *, RESMGR_OCB_T *);
    int (*unblock)(resmgr_context_t *, io_pulse_t *, RESMGR_OCB_T *);
} resmgr_io_funcs_t;

int resmgr_attach(dispatch_t *dpp, resmgr_attr_t *attr, const char *path,
                  enum _file_type file_type, unsigned flags,
                  const resmgr_connect_funcs_t *connect_funcs,
                  const resmgr_io_funcs_t *io_funcs, RESMGR_HANDLE_T *handle);
#endif
