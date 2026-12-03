#ifndef STUB_SYS_NEUTRINO_H
#define STUB_SYS_NEUTRINO_H
#include <errno.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <time.h>

#ifndef EOK
#define EOK 0
#endif

typedef long rcvid_t;
typedef struct iovec iov_t;

struct _msg_info {
    pid_t pid;
    int32_t tid, chid, scoid, coid;
    int16_t priority, flags;
    ssize_t msglen, srcmsglen, dstmsglen;
    uint32_t type_id;
};

struct _pulse {
    uint16_t type, subtype;
    int8_t code;
    uint8_t zero[3];
    union sigval value;
    int32_t scoid;
};

#define SETIOV(iov, addr, len) ((iov)->iov_base = (addr), (iov)->iov_len = (len))
#define SETIOV_CONST(iov, addr, len) SETIOV(iov, (void *)(uintptr_t)(addr), len)

#define _NTO_SIDE_CHANNEL 0x40000000
#define _NTO_COF_CLOEXEC 0x0001
#define _NTO_CHF_PRIVATE 0x1000
#define _NTO_TIMEOUT_SEND (1 << 2)
#define _NTO_TIMEOUT_REPLY (1 << 3)
#define _PULSE_CODE_MINAVAIL 0
#define SIGEV_PULSE_PRIO_INHERIT (-1)
#define SIGEV_PULSE_INIT(event, coid, prio, code, value)                                       \
    ((void)(coid), (void)(prio), (void)(code), (void)(value), (event)->sigev_notify = SIGEV_NONE)

int ChannelCreate(unsigned flags);
int ConnectAttach(uint32_t nd, pid_t pid, int chid, unsigned index, int flags);
int ConnectDetach(int coid);
rcvid_t MsgReceive(int chid, void *msg, size_t bytes, struct _msg_info *info);
int MsgReceivePulse(int chid, void *pulse, size_t bytes, struct _msg_info *info);
long MsgSend(int coid, const void *smsg, size_t sbytes, void *rmsg, size_t rbytes);
long MsgSendv_r(int coid, const iov_t *siov, size_t sparts, const iov_t *riov, size_t rparts);
int MsgReply(rcvid_t rcvid, long status, const void *msg, size_t bytes);
int MsgReply_r(rcvid_t rcvid, long status, const void *msg, size_t bytes);
int MsgError(rcvid_t rcvid, int error);
int MsgError_r(rcvid_t rcvid, int error);
int TimerTimeout(clockid_t id, uint32_t flags, const struct sigevent *notify,
                 const uint64_t *ntime, uint64_t *otime);
uint64_t ClockCycles(void);
#endif
