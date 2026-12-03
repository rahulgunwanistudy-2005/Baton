# Messages

All message layouts are in [include/baton/protocol.h](../include/baton/protocol.h). On QNX every
message is an `_IO_MSG` with Baton's own manager number, followed by the structure below.

## Paths

| Path | Mode | Who uses it |
|---|---|---|
| `/dev/baton/controller` | 0660 | The control loop |
| `/dev/baton/actuator` | 0660 | The control loop |
| `/dev/baton/ctl` | 0600 | The operator: deploy, rollback, soak |
| `/dev/baton/status` | 0666 | Anyone: read-only status |
| `/dev/plant` | | The robot: read sensors, write motor output |

## Requests to a backend

| Operation | Sent | Reply |
|---|---|---|
| `HANDLE` | `baton_request`: a number (`seq`) and up to 64 bytes | `baton_reply` |
| `EXPORT` | `baton_request` | `baton_state` |
| `IMPORT` | `baton_import`, holding a `baton_state` | Empty |

A backend starts with no state. It prints its address on standard output once it is ready.

## Sequence numbers

The front numbers every request. A backend refuses any number it has already handled, with
`EALREADY`. So a late copy of a request cannot be counted twice.

## State

`baton_state` carries a layout number (`schema`), the last request it includes (`seq`), a
checksum (`crc`) and up to 256 bytes. A new version reads its own layout and may read older ones.
To allow a later rollback by redeploy, an old version must also read the newer layout. The demo
controllers read layouts 1 and 2 both ways.

## Errors

| Error | Meaning |
|---|---|
| `EBADMSG` | Wrong size, unknown operation or bad checksum |
| `EALREADY` | Request already handled |
| `ENOTSUP` | Unknown state layout |
| `EBUSY` | The lane is already being upgraded |
| `EAGAIN` | Too many clients are waiting |
| `EIO` | The version could not be restarted |
