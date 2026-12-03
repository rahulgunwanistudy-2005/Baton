# Source qnxsdp-env.sh first. For a Raspberry Pi: make ARCH=aarch64le
ARCH ?= x86_64
CC = qcc -Vgcc_nto$(ARCH)
CFLAGS = -Wall -Wextra -O2 -D_QNX_SOURCE
PROGRAMS = front worker client

all: $(PROGRAMS)

$(PROGRAMS): %: %.c counter.h
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(PROGRAMS)

.PHONY: all clean
