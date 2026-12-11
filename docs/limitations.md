# Limitations

## Not proven yet

- **QNX has run only in an emulator.** Baton runs on QNX 8.0 in QEMU on a Mac, with the ARM CPU
  emulated. Apple's hypervisor cannot run it: it offers a GICv3 interrupt controller without the
  register interface QNX's `startup-qemu-virt` needs, and no GICv2.
- **"No missed deadlines" is not shown.** The emulated CPU misses about half of them with no swap
  at all, and a Mac misses some too. The count needs QNX on a real CPU.
- **The emulator stalls.** Backends get 5 ms to answer there instead of 800 µs. Even so, a stall
  sometimes makes a healthy version look dead: in four runs Baton restarted versions from their
  checkpoint up to five times a run, and in two runs rolled back a good version. No request was dropped in
  any run. The pole fell twice in one run made while the Mac was also running the test suite.
- **The security policy compiles but has not been loaded.** `secpolgenerate` may find permissions
  to add.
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

## Found by running on QNX

- QNX merges timer expirations it cannot deliver, so the loop gets fewer pulses than periods. It
  counted from its own schedule and fell behind. It now skips to the latest release and counts the
  rest as missed.
- A timer pulse with `SIGEV_PULSE_PRIO_INHERIT` set the loop thread back to priority 10. The pulse
  now names the thread's own priority.
- The health check ran below the clients it waited behind, so a busy CPU made a healthy version look
  dead. It now runs at their priority, like the switch.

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
