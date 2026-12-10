# Linux build host for QNX 8.0. QNX ships its host tools for Linux and Windows only,
# so on a Mac they run in this container. The SDP itself stays on the Mac in ~/qnx800.
FROM ubuntu:24.04
RUN apt-get update \
 && apt-get install -y --no-install-recommends cmake make python3 file xxd openssh-client \
 && rm -rf /var/lib/apt/lists/*
# A user with the Mac's ids: ssh-keygen, which mkqnximage runs, needs one.
ARG UID=1000
ARG GID=1000
RUN groupadd -o -g "$GID" builder && useradd -o -M -u "$UID" -g "$GID" builder
