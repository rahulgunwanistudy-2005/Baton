# Upgrade a QNX service without dropping a request

You will replace a running program while a client keeps calling it. The client gets an answer
to every call.

**Time:** 20 minutes. **You need:** QNX SDP 8.0 and a QNX 8.0 target you can log in to as root.

> Tested on QNX 8.0 for AArch64, in QEMU, on 12 December 2026. Every step gave the output shown.

## The idea

On QNX, a client that sends a message waits until the server replies. The server does not have
to reply right away. That wait gives us a free pause button:

1. Stop answering. New clients simply wait.
2. Move the saved state from the old program to the new one.
3. Answer everyone who waited, using the new program.

## The programs

| File | Job |
|---|---|
| [worker.c](worker.c) | Counts up. This is the part we replace. |
| [front.c](front.c) | Owns `/dev/counter` and passes each request to the worker. |
| [client.c](client.c) | Asks for the next number, over and over. |

## Step 1: Build

```sh
source ~/qnx800/qnxsdp-env.sh
make
scp front worker client root@<target>:/tmp
```

For a Raspberry Pi, use `make ARCH=aarch64le`.

## Step 2: Run the first version

On the target:

```sh
cd /tmp
./front "./worker 1" &
./client 100
```

You should see `errors 0` and `last count 100`.

## Step 3: See how a late reply works

Open `front.c` and find `on_message`. Two lines do the work:

```c
waiting[waiting_count++] = ctp->rcvid; /* the client stays blocked */
```

`rcvid` is the ticket QNX gives us for this client. We keep it for later.

```c
return _RESMGR_NOREPLY;
```

This tells QNX: "I will reply later." Without it, QNX would reply as soon as we return.

## Step 4: Upgrade while a client is running

```sh
./client 5000 &
./client upgrade "./worker 10"
wait
```

`client upgrade` returns as soon as the switch starts. The front does the rest in its own thread.

You should see `errors 0` and `steps backwards 0`. The last count is well above 5,000, because
the second half was counted in tens.

Now read `upgrade` in `front.c`:

| Part | Why |
|---|---|
| `start_worker` comes first | Starting a program is slow, so clients are still served. |
| `on_hold = true` | From here on, new clients wait. |
| `OP_EXPORT`, then `OP_IMPORT` | The count moves across. |
| `answer(waiting[i])` | Everyone who waited gets a reply from the new worker. |
| `OP_STOP` comes last | The losing worker stops only when nobody needs it. |

## Step 5: Try a bad upgrade

```sh
./client upgrade "./no-such-worker"
./client 100
```

You should see `errors 0`. The old worker kept going.

## Good to know

- `worker.c` uses `ChannelCreate(0)`, without the `_NTO_CHF_UNBLOCK` flag. With that flag, a
  client's timeout must wait for the worker to agree. A stuck worker never would.
- This lesson has no safety check on the new version. [Baton](../README.md) adds one: it tests
  the new version on real traffic first, and goes back by itself if the new version fails.
