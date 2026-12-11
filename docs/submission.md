# Contest entry: draft

Deadline: 15 December 2026, 2:00 pm EST. Aim for 14 December.

The results come from QNX 8.0 in QEMU on an emulated ARM CPU, because no board is available. Say so
wherever a result appears.

## Text for Devpost

**Name:** Baton

**Tagline:** The pendulum never fell while we replaced its brain and its motor driver.

**Category:** Robotics & Medical

**What it does.** Baton replaces a running robot's controller or motor driver on QNX 8.0 without
stopping the robot. It tests the new version on live traffic first. It switches inside one control
period. If the new version misbehaves, Baton goes back by itself, and the caller never sees an
error.

**Why it matters.** A line stop costs an automaker $2.3M an hour, and failed vehicle updates strand
owners. Baton makes an update a non-event: verified before it acts, switched within one control
period, and undone automatically.

**How it uses QNX.** Drivers are ordinary programs, so two versions can run side by side. A server
can reply late, so callers wait safely during a switch. The kernel's timeouts stop a hung version
from blocking the robot. Priority inheritance makes a version run at its caller's priority.

**What is new.** Simplex (1998), Proteos (2013) and QNX's own in-service upgrade guide came first.
Baton combines three things: testing on live traffic, switching without making callers retry, and
undoing inside one request.

**Results.** On QNX 8.0 in QEMU, with an emulated ARM CPU: 1,000 swaps, 0 requests dropped, 0
errors, and the pole never fell. An unstable controller was rejected before going live, and a
crashing one was rolled back inside the request. Deadline counts are left out: an emulated CPU
misses them with no swap at all.

**Built with:** C, QNX SDP 8.0, CMake, React, Python.

## Video plan (under 3 minutes, no music you do not own)

| Time | On screen | Say |
|---|---|---|
| 0:00 | Pole balancing | "This robot must never stop. So how do you update it?" |
| 0:15 | The $2.3M figure and its source | "A line stop costs an automaker $2.3 million an hour." |
| 0:30 | `uname -a` on the QNX console | "This is QNX 8.0." |
| 0:40 | Deploy controller v2 | "Version 2 watches first. Its answers are checked, not used." |
| 1:00 | The colour changes, the pole stays up | "Now it is in charge. No request was lost." |
| 1:15 | Deploy v3 | "This one is bad. It never goes live." |
| 1:35 | Deploy v4 with `--force` | "This one crashes while live. Baton goes back inside that same request." |
| 1:55 | Deploy motor driver v2 | "The motor driver can be replaced too." |
| 2:15 | Diagram | "QNX lets a server reply late. That wait is our pause button." |
| 2:35 | `baton report` | "A thousand swaps. No lost requests." |
| 2:50 | Pole still balancing | "It never fell." |

## Before you submit

- [ ] Optionally replace the GIF in the [README](../README.md) with one recorded from QNX
- [ ] Public YouTube video, under 3 minutes
- [ ] Repository public, licence visible on GitHub
- [ ] Pull request with the codelab to github.com/qnx/codelabs
