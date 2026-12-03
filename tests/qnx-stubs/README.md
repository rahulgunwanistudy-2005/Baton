# QNX declarations for type checking

These headers let a machine without the QNX SDP type-check `port/ipc_qnx.c`,
`port/os_qnx.c` and the codelab. They declare only what those files use, written from the public
QNX SDP 8.0 documentation. They contain no QNX code and cannot be linked.

A pass here means the calls match the documented signatures. It does not replace a build
with the real SDP (`scripts/qnx-build.sh`).
