# Evidence map

Each claim, where it lives, and what checks it. "Desktop" means macOS and Linux, with Unix
sockets in place of QNX messages. "QNX" means QNX 8.0 in QEMU on an emulated ARM CPU, run with
[target-checks.sh](../scripts/target-checks.sh). [The QNX run](results/qnx-qemu-aarch64le.txt).

| Claim | Code | Checked by | Where it ran |
|---|---|---|---|
| A good version goes live | `deploy` in [upgrade.c](../front/upgrade.c) | `test_good_controller_is_promoted` | Desktop, QNX |
| A bad controller never goes live | `pass_gate`, `ghost_step` | `test_unstable_controller_is_rejected_in_shadow` | Desktop, QNX |
| A driver must match unless told otherwise | `judge_driver` in [judge.c](../front/judge.c) | `test_driver_must_match_unless_the_change_is_declared` | Desktop, QNX |
| 1,000 swaps drop nothing | `cut_over`, `lane_release` | `test_soak` | Desktop, QNX |
| A crash is undone inside one request | `obtain_reply` in [lane.c](../front/lane.c) | `test_crash_after_promotion_rolls_back_every_time` | Desktop, QNX |
| A hang is undone inside one request | `obtain_reply` | `test_stall_after_promotion_rolls_back` | Desktop |
| A dead version is restarted | `revive`, `checkpoint_load` | `test_killed_backend_is_restarted_without_losing_a_request` | Desktop, QNX |
| The operator can undo | `upgrade_command` | `test_operator_rollback_during_and_after_probation` | Desktop |
| Saved state is checked before use | `state_valid` in [state.c](../common/state.c) | `test_state` | Desktop |

Every system test also checks that no request was dropped and the pole never fell.

## QNX features

| Feature | Code | Status |
|---|---|---|
| Late reply with `_RESMGR_NOREPLY` | `handle_message` in [ipc_qnx.c](../port/ipc_qnx.c) | Ran: 1,000 swaps, 0 dropped |
| A waiting client can be cancelled | `handle_unblock` | Built, not exercised |
| Kernel timeout with `TimerTimeout` | `ipc_call` | Ran: the hung version was rolled back |
| Channel without the unblock flag | `ipc_serve_private` | Ran |
| Pulse timer for the control loop | `os_ticker_start` in [os_qnx.c](../port/os_qnx.c) | Ran |
| Cycle counter for swap time | `os_cycles_ns` | Ran |
| Priority inheritance | Kernel behaviour, used by `cut_over` | Seen: backends run at the loop's priority, 50, in `pidin` |
| Security policy | [baton.secpol](../policy/baton.secpol) | Compiles with `secpolcompile`; not loaded |

## Still to fill in on real hardware

Run `scripts/target-checks.sh` on a board and add its output to [results](results), with the
board and QNX version. Report counts and Baton's own times only. QNX staff said on the developer
forum (thread 45882) that entries may publish results for their own software, but not performance
tests of QNX products.
