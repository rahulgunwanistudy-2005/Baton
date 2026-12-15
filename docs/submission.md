# Contest entry

Deadline: 15 December 2026, 2:00 pm EST. Aim for 14 December.

Everything below is ready to paste into Devpost, in the order the form asks for it. The results
come from QNX 8.0 in QEMU on an emulated ARM CPU, because no board was available. The text says
so wherever a result appears.

## Name

Baton: update a robot's code while it keeps running

## Elevator pitch

Baton replaces a running robot's controller or motor driver on QNX 8.0. It tests the new version
on live traffic, switches inside one control period, and goes back by itself if it fails.

## Category

Robotics & Medical

## Video

Upload `build-video/baton-demo.mp4` to YouTube as a public video, with `build-video/captions.srt`
as its English captions, and paste the link. To make it again, see
[tools/video](../tools/video/README.md).

## About the project

Paste everything between the two lines.

---

**Baton replaces a running robot's controller or motor driver on QNX 8.0, without stopping the
robot.** It tests the new version on live traffic first, switches inside one control period, and
goes back by itself if the new version fails. The robot never sees an error.

The robots that must never stop are the ones whose code changes least. Baton makes a new
controller something you can ship while the robot works.

![Baton on QNX 8.0, just after the switch](https://raw.githubusercontent.com/rahulgunwanistudy-2005/Baton/main/docs/media/gallery/04-live.jpg)
_Live from QNX 8.0 in QEMU: controller v2 (green) has just taken over from v1 (blue). Colour
means version everywhere on the page. On the right, the operator's terminal._

### Why it matters

- **A line stop costs an automaker $2.3 million an hour** (Siemens, *The True Cost of Downtime
  2024*).
- **So robot code changes only in a shutdown.** A new controller waits for a maintenance window,
  and a bad one shows itself only once it is in charge of the motor.
- **A restart is not free either.** QNX's own in-service upgrade guide stops the old driver,
  starts the new one and lets callers retry. A control loop at 500 Hz has 2 ms per request, so a
  caller that must retry has likely missed its deadline.

### What it does

- **Shadow first.** The new version starts beside the old one and gets a copy of every live
  request. Its answers are checked, never used. It must pass 1,500 checks in a row. A controller
  must stay inside a safety envelope, and a second copy of it must balance a simulated pole, the
  "ghost". A driver must match the old one exactly, or within a change the operator declares.
- **A switch inside one control period.** The front holds new requests, moves the old version's
  state into the new one in one message, and answers everyone who waited from the new version.
- **Undone inside the same request.** After the switch the old version stays warm on probation.
  If the new one crashes, hangs or gives an unsafe answer, the old one answers that same request.
- **Motor drivers too.** A driver is replaced the same way, with its state moved across.
- **Restarts from a checkpoint.** If a version dies later, Baton restarts it from a checkpoint at
  most 100 ms old, and the requests that were waiting are answered.
- **A live page.** The pole, both lanes and every event, from a read-only web server on the
  target.

![An unstable controller, rejected in the shadow](https://raw.githubusercontent.com/rahulgunwanistudy-2005/Baton/main/docs/media/gallery/05-rejected.jpg)
_Controller v3 would tip the pole over. In the shadow its ghost pole fell, so Baton turned it
away. It never touched the motor._

### The late reply is the pause button

On QNX, a client that sends a message waits until the server replies, and the server does not
have to reply at once. Baton's front owns `/dev/baton/controller`. During a switch it keeps each
caller's receive ID and returns `_RESMGR_NOREPLY`. The control loop simply waits, for less than a
control period, while the state moves across. Then the front replies from the new version.
Nothing is retried and nothing is lost.

![How the switch works](https://raw.githubusercontent.com/rahulgunwanistudy-2005/Baton/main/docs/media/gallery/08-how.jpg)
_Hold, move the state, release. Kernel timeouts stop a hung version from blocking the robot.
Priority inheritance runs each version at its caller's priority._

### How it works

- **Each version is an ordinary program.** Controllers and drivers run as backend processes that
  own no path and no device. Two versions can run side by side.
- **One front per robot.** `baton-front` owns the service paths, runs the versions and decides
  who answers. Each lane has a thread at the clients' priority, 50, that answers requests, and an
  upgrade thread that alone starts and stops versions.
- **All of a lane's state fits in 256 bytes** and moves at once, so a switch is one export and
  one import.
- **The checks are plain code.** The safety envelope, the ghost pole and the driver comparison
  are deterministic C, tested on their own.
- **A thin port layer.** `port/` hides the operating system. On QNX it uses native messages; on a
  desktop it imitates them with Unix sockets, so every test also runs on macOS and Linux.

### Built for QNX

| QNX feature | What Baton uses it for |
|---|---|
| Resource manager paths | The front owns the paths the control loop calls |
| `_RESMGR_NOREPLY` | Callers wait safely during a switch |
| `TimerTimeout` | A hung version cannot block the robot |
| Priority inheritance | A backend runs at its caller's priority, 50, seen in `pidin` |
| Pulse timer | Releases the control loop 500 times a second |
| `ClockCycles` | Baton times each switch |
| `secpolcompile` | A policy that keeps backends away from the motor. It compiles; it has not been loaded yet |

On Linux most drivers live inside the kernel, and sockets and pipes do not lend the caller's
priority to the server. On QNX a driver is a program, and one kernel call sends the request,
waits for the reply and lends the priority. Baton is built on that.

### Found by running on QNX

The desktop build passed every test. QNX found three bugs it could not show:

- **Merged timer pulses.** QNX merges timer expirations it cannot deliver, so the loop fell
  behind its own schedule and counted almost every deadline as missed. It now skips to the
  latest release and counts the skipped ones as missed. A new unit test covers it.
- **A loop that lost its priority.** A pulse with `SIGEV_PULSE_PRIO_INHERIT` dropped the control
  loop from priority 50 to 10. The pulse now names the thread's own priority.
- **A health check that ran too low.** It queued behind the clients it was checking, so a busy
  CPU made healthy versions look dead. It now runs at their priority.

Getting there took some digging too. Apple's hypervisor offers a GICv3 interrupt controller
without the register interface QNX's `startup-qemu-virt` needs, so on an M1 Mac QNX runs only
with the ARM CPU emulated.

### Results

![Measured on QNX](https://raw.githubusercontent.com/rahulgunwanistudy-2005/Baton/main/docs/media/gallery/09-measured.jpg)
_Every figure comes from a script or test in the repository._

| | | Source |
|---|---|---|
| **requests dropped across 1,000 live swaps, on QNX 8.0** | **0** | [the QNX run](https://github.com/rahulgunwanistudy-2005/Baton/blob/main/docs/results/qnx-qemu-aarch64le.txt), `scripts/target-checks.sh` |
| pole falls on QNX | 0, in each of three clean runs | the same |
| unstable controller on QNX | rejected in the shadow, every run | the same |
| crashing controller, forced live, on QNX | rolled back inside the request, every run | the same |
| on Linux, every push | 1,000 swaps, 50 crash rollbacks, a hang and a killed version: 0 requests dropped, no falls | `tests/test_system.py`, GitHub Actions |
| tests | unit tests in C, system tests in Python, and builds with AddressSanitizer, UndefinedBehaviorSanitizer and ThreadSanitizer | `ctest`, GitHub Actions |
| codelab | every step's output matched on QNX 8.0 | `codelab/README.md` |

These results come from an emulator, not a board. An emulated CPU misses about half its deadlines
with no swap at all, so deadline counts are left out. Its stalls also made Baton restart versions
from their checkpoint a few times a run, and once roll back a good driver; no request was
dropped. [Limitations](https://github.com/rahulgunwanistudy-2005/Baton/blob/main/docs/limitations.md)
lists everything not yet proven.

### Try it

On a Mac, with Docker, QEMU and the QNX SDP 8.0:

```
scripts/qnx-docker.sh scripts/qnx-build.sh aarch64le
scripts/qnx-docker.sh scripts/qnx-image.sh aarch64le
scripts/qnx-qemu.sh aarch64le
```

On the QNX console, `BATON_TIMEOUT_US=5000 /system/baton/demo.sh /system/baton &`, then open
`http://localhost:8080/?deadlines=off` and run `/system/baton/target-checks.sh /system/baton`.
On Linux with KVM, build the x86_64 image instead; the README has both. Without QNX:
`cmake -B build && cmake --build build && scripts/demo.sh build`.

The [codelab](https://github.com/rahulgunwanistudy-2005/Baton/blob/main/codelab/README.md) teaches
the late-reply upgrade in one small program, in 20 minutes.

---

## Build and run instructions

**QNX version:** QNX SDP 8.0, QNX OS 8.0.0, installed with the QNX Software Center.

**Target:** QEMU 11.1, machine `virt-8.2`, Cortex-A57, AArch64, with the CPU emulated, on an
Apple M1 Mac. Not yet run on hardware. Apple's hypervisor cannot run QNX here: it offers a GICv3
without the register interface `startup-qemu-virt` needs, so the CPU is emulated.

**Toolchain:** `qcc` from SDP 8.0 (gcc 12.2.0, `gcc_ntoaarch64le`), driven by CMake through
`cmake/qnx.toolchain.cmake`. `mkqnximage` builds the bootable image. The SDP host tools run on
Linux, so on the Mac they run in an Ubuntu container (`scripts/qnx-docker.sh`, Docker 28).

1. Install QNX SDP 8.0 in `~/qnx800` with these packages: `host.linux.x86_64`,
   `host.mkqnximage`, `target.qemuvirt`, `target.driver.virtio`, `target.driver.virtio.devb`.
   Install Docker and QEMU (`brew install qemu`), and Node 22 for the web page.
2. Build the page: `(cd ui && npm ci && npm run build)`
3. Cross-compile: `scripts/qnx-docker.sh scripts/qnx-build.sh aarch64le`
4. Build the image: `scripts/qnx-docker.sh scripts/qnx-image.sh aarch64le`
5. Boot it: `scripts/qnx-qemu.sh aarch64le`. The terminal becomes the QNX console.
6. On the console: `BATON_TIMEOUT_US=5000 /system/baton/demo.sh /system/baton &`
7. Open `http://localhost:8080/?deadlines=off` to watch the robot.
8. From a second terminal: `ssh -p 2222 -i build-qnx-image-aarch64le/id_ed25519 root@localhost`,
   then `/system/baton/target-checks.sh /system/baton`. It runs every kind of swap and 1,000
   swaps in a row. The expected output is in `docs/results/qnx-qemu-aarch64le.txt`.

On Linux, source `~/qnx800/qnxsdp-env.sh` and use `x86_64` in place of `aarch64le` to boot with
KVM. We had no Linux machine, so that path has not been run.

## How it meets the technology requirement

Baton runs on QNX 8.0: every program in it is built with `qcc` and runs on QNX OS 8.0.0 in QEMU.

| QNX product or feature | What it does in Baton | Where to look |
|---|---|---|
| QNX SDP 8.0 and `qcc` | Cross-compiles the five programs and every backend version | `cmake/qnx.toolchain.cmake`, `scripts/qnx-build.sh` |
| `mkqnximage` | Builds the bootable QEMU image with Baton in `/system/baton` | `scripts/qnx-image.sh` |
| Resource manager | The front owns `/dev/baton/controller` and `/dev/baton/actuator`, the paths the control loop calls | `ipc_serve` in `port/ipc_qnx.c` (`resmgr_attach`) |
| Late reply, `_RESMGR_NOREPLY` | During a switch, callers stay blocked while the state moves across, then get their answer from the new version | `handle_message` in `port/ipc_qnx.c`; `cut_over` in `front/upgrade.c` |
| Neutrino message passing | Front to backend calls: `MsgSendv_r`, `MsgReply_r`, `ConnectAttach`, a private `ChannelCreate(0)` | `ipc_call`, `ipc_reply`, `ipc_serve_private` in `port/ipc_qnx.c` |
| Kernel timeouts, `TimerTimeout` | A hung or crashed version cannot block the robot; the old version answers that same request | `ipc_call` in `port/ipc_qnx.c`; `obtain_reply` in `front/lane.c` |
| Priority inheritance | Backends run at the caller's priority, 50, seen in `pidin`. The switch and the health check run at the clients' priority | `run_at_client_priority` in `front/upgrade.c` |
| Pulse timer | Releases the control loop 500 times a second (`timer_create`, `MsgReceivePulse`) | `os_ticker_start`, `os_ticker_wait` in `port/os_qnx.c` |
| `ClockCycles` | Times each switch | `os_cycles_ns` in `port/os_qnx.c` |
| `posix_spawn` with `SCHED_RR` | Starts each version as its own process at a set priority | `os_spawn_server` in `port/os_common.c`, `os_spawn_set_priority` in `port/os_qnx.c` |
| `secpolcompile` | Compiles a security policy that keeps backends away from the motor. Not loaded yet | `policy/baton.secpol` |

**Output:** `docs/results/qnx-qemu-aarch64le.txt` is a full run on QNX 8.0: `uname -a`, each
swap, 1,000 swaps with 0 requests dropped, and `baton report`.

**In the demo video**, all filmed live on QNX 8.0 in QEMU:

- 0:30: `uname -a` shows QNX 8.0.0 on aarch64le.
- 0:44: controller v2 runs in the shadow.
- 0:52: the switch. v2 (green) takes over, with 0 requests dropped.
- 1:03: v3 is rejected in the shadow.
- 1:14: v4 crashes and is rolled back inside the same request.
- 1:27: the motor driver is swapped.
- 1:36: how the late reply works.
- 2:16: three bugs found only by running on QNX: merged timer pulses, a pulse that dropped the
  loop's priority, and a health check that ran too low.

## Link to the codelab

https://github.com/rahulgunwanistudy-2005/Baton/tree/main/codelab

It teaches the late-reply upgrade with a resource manager and `_RESMGR_NOREPLY` in three small
programs, in 20 minutes. Every step was run on QNX 8.0 for AArch64 in QEMU, and its output
matched.

## Built with

c, qnx, qnx-neutrino, qnx-sdp-8.0, qemu, cmake, react, typescript, vite, server-sent-events,
python, docker, github-actions

## Try it out links

- https://github.com/rahulgunwanistudy-2005/Baton
- https://github.com/rahulgunwanistudy-2005/Baton/tree/main/codelab

## Image gallery

Upload these from `docs/media/gallery`, in order, with their captions. Use `thumbnail.jpg` as the
project thumbnail.

| File | Caption |
|---|---|
| 01-title.jpg | Baton replaces a running robot's controller or motor driver on QNX 8.0, without stopping the robot. |
| 02-cost.jpg | The problem: a stopped line costs an automaker $2.3M an hour, so robot code changes only in a shutdown. |
| 03-shadow.jpg | Shadow: controller v2 (green, dashed) gets a copy of every live request. Its answers are checked, never used. |
| 04-live.jpg | After 1,500 good answers in a row, v2 is in charge and v1 stays warm. No request was dropped. |
| 05-rejected.jpg | An unstable controller is rejected in the shadow: its ghost pole fell. It never touched the motor. |
| 06-rolled-back.jpg | Forced live, a crashing controller is rolled back inside the same request. The robot saw no error. |
| 07-driver.jpg | The motor driver is replaced the same way, with its state moved across. |
| 08-how.jpg | During a switch the front replies late, moves the state, then answers from the new version. |
| 09-measured.jpg | On QNX 8.0 in QEMU: 1,000 live swaps, 0 requests dropped, 0 falls. Not yet run on real hardware. |
| 10-found.jpg | Running on QNX found three bugs the desktop build could not show. All three are fixed. |
| 11-built.jpg | Built on what QNX gives a server: resource manager paths, late replies, kernel timeouts, priority inheritance. |

## Before you submit

- [ ] Watch `build-video/baton-demo.mp4` once, then upload it to YouTube as a public video, with
      `build-video/captions.srt` as captions
- [ ] Fill in Devpost from this page, with the YouTube link
- [ ] Open the pull request with the codelab to github.com/qnx/codelabs
