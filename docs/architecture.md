# How Baton is built

## The programs

| Program | Job | Folder |
|---|---|---|
| `baton-front` | Owns the service paths, runs the versions, decides who answers | [front/](../front) |
| Backend versions | One controller or driver each. They own no path and no device | [backend/](../backend) |
| `baton-loop` | The control loop, 500 times a second | [loop/](../loop) |
| `baton-plant` | The simulated robot: a pole on a cart | [plant/](../plant) |
| `baton` | The operator's command line | [cli/](../cli) |
| `baton-telemetry` | Read-only web server for the page | [telemetry/](../telemetry), [ui/](../ui) |

`port/` hides the operating system. `ipc_qnx.c` uses QNX messages. `ipc_posix.c` imitates them
with Unix sockets, so everything else can be tested on a desktop.

## Lanes

A lane is one service that can be upgraded. There are two: `controller` and `actuator`. Each has
two threads:

| Thread | Priority | Job |
|---|---|---|
| Lane thread | 50 | Answers clients |
| Upgrade thread | 20 | Deploys, restarts and health checks. Only it starts or stops versions |

The lane thread holds `lane->lock` for a whole request. So if the upgrade thread has the lock, no
request is in progress.

## A deploy, step by step

```mermaid
stateDiagram-v2
    Steady --> Shadow: deploy
    Shadow --> Steady: rejected
    Shadow --> Cutover: passed every check
    Cutover --> Steady: state handover failed
    Cutover --> Probation: switched
    Probation --> Steady: committed or rolled back
    Steady --> Revive: version died
    Revive --> Steady: restarted
    Revive --> Down: could not restart
    Down --> Revive: try again
```

1. **Shadow** (`pass_gate`). The candidate gets the active version's state, then a copy of each
   live request. It must pass 1,500 checks in a row.
   - A *driver* must match the active driver exactly, or within the change the operator declared
     with `--allow-change`.
   - A *controller* must stay inside a safety envelope: force limit, force change per period, and
     predicted position. A second copy of it must also balance a simulated pole, the "ghost".
2. **Cutover** (`cut_over`). The upgrade thread rises to the client's priority. Then:
   hold, export state, import state, change the route, release. If export or import fails, the
   route stays as it was and the old version answers those who waited.
3. **Probation** (`obtain_reply`). The old version keeps getting copies of requests, so its state
   stays fresh. If the new version crashes, hangs or breaks the envelope, the old one answers
   that same request.

## Waiting clients

While a lane is on hold, requests go into a list of 32 and are not answered. On QNX those clients
stay blocked in the kernel. `lane_release` answers them in order. If a client gives up while it
waits, `on_cancel` removes it from the list.

## When the running version dies

Every 100 ms the upgrade thread asks the active version for its state. That is both the health
check and the checkpoint. A dead version is restarted from the checkpoint, up to three times per
round, while its clients wait.

## Safety rules

- Only the front writes to the motor (`commit_output`). A backend returns a number and has no
  connection to the robot, so a shadow cannot move anything.
- Commands go to `/dev/baton/ctl`, which only its owner can open. Status is read-only, on
  `/dev/baton/status`.
- A version is a file name inside one folder. A name with a path separator is refused.
- [policy/baton.secpol](../policy/baton.secpol) is a draft QNX security policy with the same limits.

## Why backends use a raw QNX channel

`name_attach` and resource managers set `_NTO_CHF_UNBLOCK`. With that flag, a client whose timeout
expires keeps waiting until the server agrees to let go. A hung backend never would. So backends
use `ChannelCreate(0)`, and the front's timeout works even when a backend hangs.
