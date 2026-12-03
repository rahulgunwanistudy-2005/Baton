#ifndef STUB_SYS_RESMGR_H
#define STUB_SYS_RESMGR_H
#include <sys/iomsg.h>
#include <sys/neutrino.h>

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
#endif
