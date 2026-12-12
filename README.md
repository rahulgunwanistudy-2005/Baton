# Baton

**Baton replaces a running robot's controller or motor driver without stopping the robot.**

It runs on QNX 8.0. It tests the new version on live traffic first, switches inside one control
period, and goes back by itself if the new version misbehaves. *The pendulum never fell while we
replaced its brain and its motor driver.*

**"Isn't it just a proxy?"** No. A proxy only passes messages on. Baton also moves the old
version's memory into the new one, tests the new version before it can touch the motor, and
undoes a bad switch inside the same request. The caller never sees an error.

![Baton swapping controllers while the pole stays up](docs/media/demo.gif)

*Recorded on QNX 8.0 in QEMU, shown at twice real speed. Blue is version 1 and green is version 2.
Version 3 is rejected before it goes live. Version 4 crashes, and Baton goes back to version 2.*

> **Status, 11 December 2026.** Baton builds with the QNX SDP 8.0 and runs on QNX 8.0 in QEMU,
> on an emulated ARM CPU. There, every swap check passed with 0 requests dropped and the pole
> never fell ([the run](docs/results/qnx-qemu-aarch64le.txt)). It has not run on real hardware.
> An emulated CPU is too slow and uneven for deadline counts to mean anything. See
> [limitations](docs/limitations.md).

## Why it matters

A line stop costs an automaker [$2.3M an hour](https://assets.new.siemens.com/siemens/assets/api/uuid:1b43afb5-2d07-47f7-9eb7-893fe7d0bc59/tcod-2024_original.pdf),
and failed vehicle updates strand owners. Baton makes an update a non-event: verified before it
acts, switched within one control period, and undone automatically.

## Try it

### On QNX 8.0, in QEMU

You need a Linux computer with KVM, the QNX SDP 8.0 and `qemu-system-x86`. Node 22 is only
needed for the web page.

```sh
source ~/qnx800/qnxsdp-env.sh
(cd ui && npm ci && npm run build)
scripts/qnx-build.sh x86_64
scripts/qnx-image.sh
scripts/qnx-qemu.sh
```

The terminal becomes the QNX console. Type:

```sh
/system/baton/demo.sh /system/baton &
```

Then open <http://localhost:8080>. For a Raspberry Pi 4 or 5, use
`scripts/qnx-build.sh aarch64le` and copy `build-qnx-aarch64le`, `scripts/demo.sh` and
`ui/dist/index.html` to the board.

### On QNX 8.0, from a Mac

QNX ships its host tools for Linux and Windows only, so they run in a Docker container. You need
Docker, QEMU (`brew install qemu`), and the SDP in `~/qnx800` from the QNX Software Center with
these packages: `host.linux.x86_64`, `host.mkqnximage`, `target.qemuvirt`, `target.driver.virtio`
and `target.driver.virtio.devb`.

```sh
scripts/qnx-docker.sh scripts/qnx-build.sh aarch64le
scripts/qnx-docker.sh scripts/qnx-image.sh aarch64le
scripts/qnx-qemu.sh aarch64le
```

The CPU is emulated, so backends need longer to answer. On the QNX console:

```sh
BATON_TIMEOUT_US=5000 /system/baton/demo.sh /system/baton &
```

Open <http://localhost:8080/?deadlines=off>. The option hides the deadline count, which means
nothing on an emulated CPU. From a second terminal, `ssh -p 2222 -i build-qnx-image-aarch64le/id_ed25519 root@localhost`
logs in, and `/system/baton/target-checks.sh /system/baton` runs every swap check below.

### On macOS or Linux, without QNX

```sh
cmake -B build && cmake --build build -j4
(cd ui && npm ci && npm run build)
scripts/demo.sh build
```

### Swap something

Run these in a second terminal. On QNX, the programs are in `/system/baton`.

```sh
build/baton deploy controller controller-v2-lqr       # good: goes live
build/baton deploy controller controller-v3-unstable  # bad: rejected, never goes live
build/baton deploy controller controller-v4-crash --force  # crashes: Baton goes back
build/baton deploy actuator actuator-v2 --allow-change 120 # new motor driver
build/baton report
```

## How it works

```mermaid
flowchart LR
    loop[Control loop<br>500 times a second] -->|request| front[Baton front]
    front -->|request| active[Version in use]
    front -.->|copy| shadow[New version<br>in shadow]
    front -->|motor command| plant[Robot]
    cli[Operator] -->|deploy| front
```

1. **Shadow.** The new version gets a copy of live requests. Its answers are checked, never used.
2. **Switch.** The front makes callers wait, moves the state across, and answers them with the
   new version.
3. **Probation.** The old version stays warm. If the new one crashes, hangs or gives an unsafe
   answer, the old one answers that same request.

Read more: [how it is built](docs/architecture.md) and [the messages](docs/protocol.md).

## Results

From [this public run](https://github.com/rahulgunwanistudy-2005/Baton/actions/runs/47028264987)
on GitHub's Linux machines, 3 December 2026. Every push runs it again. To run it yourself:
`BATON_SOAK=1000 BATON_CRASHES=50 python3 tests/test_system.py build`.

| Test | Result |
|---|---|
| Swap controllers back and forth 1,000 times | 1,000 done, 0 requests dropped, pole never fell |
| Go live with a version that crashes, 50 times | 50 rolled back, 0 requests dropped |
| Go live with a version that hangs | Rolled back, 0 requests dropped |
| Deploy an unstable controller | Rejected in shadow, never went live |
| Deploy a driver whose output changed, undeclared | Rejected in shadow |
| Kill the running version | Restarted from its checkpoint, 0 requests dropped |

The same checks [passed on QNX 8.0 in QEMU](docs/results/qnx-qemu-aarch64le.txt): 1,000 swaps,
0 requests dropped, 0 errors, and the pole never fell.

Missed deadlines are not in the table. macOS and Linux desktops miss some by themselves, so that
count means something only on QNX on real hardware. Keep a Mac awake during the test: sleep pauses the robot.

## Which QNX features it uses

| Feature | What Baton uses it for | Where |
|---|---|---|
| Drivers are ordinary processes | Two versions can run side by side | [front/proc.c](front/proc.c) |
| Replies can come late | Callers wait safely during a switch | [port/ipc_qnx.c](port/ipc_qnx.c) |
| Timeouts inside the kernel | A hung version cannot block the robot | [port/ipc_qnx.c](port/ipc_qnx.c) |
| Priority inheritance | A backend runs at its caller's priority | [front/upgrade.c](front/upgrade.c) |

The [evidence map](docs/evidence-map.md) lists each claim, its function and its test.

**Why only QNX?** On Linux, most drivers live inside the kernel, so replacing one means patching
the kernel. Its usual ways to talk between programs, sockets and pipes, do not lend the caller's
priority to the server. On QNX a driver is a program, and one kernel call sends the request,
waits for the reply and lends the priority. Baton is built on that.

## What has been done before

Safe live upgrades are not a new idea:

- [Simplex](https://doi.org/10.1109/ACC.1998.703255) (1998) upgraded a control system while it ran.
- [Proteos](https://dl.acm.org/doi/pdf/10.1145/2451116.2451147) (2013) updated operating system parts on MINIX 3.
- [NeRTA](https://uu.diva-portal.org/smash/get/diva2:1798152/FULLTEXT01.pdf) (2023) schedules updates in mobile robots.
- QNX's own guide covers [in-service upgrades](https://www.qnx.com/developers/docs/7.1/com.qnx.doc.neutrino.cookbook/topic/s1_ha_In_service_upgrades.html): kill the old driver, start the new one, and let callers retry.

Baton's difference is the combination: test on live traffic, switch without making callers
retry, and undo inside one request. We found no public QNX project that does this, as of
3 December 2026. [How we searched](docs/limitations.md#how-we-searched).

## Optional: let a model suggest a version

`tools/propose.py build "use less force"` asks a language model for four controller numbers and
builds them as a new version. The model cannot deploy. Its version must pass the same checks.
It has been tested with a fake model reply only.

## Learn the main trick

The [codelab](codelab/README.md) teaches the late-reply upgrade in one small program.

## License

[Apache 2.0](LICENSE)
