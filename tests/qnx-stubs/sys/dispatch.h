#ifndef STUB_SYS_DISPATCH_H
#define STUB_SYS_DISPATCH_H
#include <sys/resmgr.h>
dispatch_t *dispatch_create(void);
dispatch_context_t *dispatch_context_alloc(dispatch_t *dpp);
dispatch_context_t *dispatch_block(dispatch_context_t *ctp);
int dispatch_handler(dispatch_context_t *ctp);
#endif
