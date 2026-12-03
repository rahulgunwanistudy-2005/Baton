# Limitations

## Not proven yet

- **Nothing has run on QNX.** The QNX files pass a type check against headers we wrote from the
  public documentation. They have not been compiled with the SDP.
- **"No missed deadlines" is not shown.** A Mac misses some deadlines with no swap at all. The
  count needs a real QNX target with a real CPU. QEMU without KVM does not count.
- **The security policy has not been compiled.** `secpolgenerate` may find permissions to add.
- **The propose tool** has been tested only with a fake model reply.

## Limits of the design

- The robot is a simulation.
- The shadow check is only as good as its model. A fault that needs unusual input can pass, which
  is why probation exists.
- `--force` skips the shadow check. Probation still applies.
- After probation there is no warm standby. A crash is then handled by restarting from a
  checkpoint up to 100 ms old.
- If a checkpoint itself makes a version crash, restarting it will fail again.
- All of a lane's state must fit in 256 bytes and move at once. Clients have no separate state.
- A driver that talks to hardware directly must be split: the backend computes and the front
  writes. A driver that needs interrupts or DMA does not fit yet.
- The front itself cannot be upgraded this way.
- At most 32 clients can wait on one lane.

## Changes from the first plan

| Plan | Built | Why |
|---|---|---|
| WebSocket | Server-sent events | Data only flows one way, and the code is smaller |
| QNX Process Launcher and Monitor | Baton's own health check | We found no public guide to its settings |

## How we searched

On 3 December 2026 we searched the web for QNX live update, hot reload, in-service upgrade,
`_RESMGR_NOREPLY` handover and live controller update, including GitHub, GitLab, Devpost, Reddit,
Hackaday and arXiv. We read the top results only. We found the earlier work listed in the
[README](../README.md#what-has-been-done-before), and no public QNX project that tests a new
version on live traffic, switches without retries and undoes inside one request. Two exact-phrase
searches returned nothing at all, so this is not proof that none exists.
