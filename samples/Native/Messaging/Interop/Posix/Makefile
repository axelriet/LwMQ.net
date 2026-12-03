#
# LwMQ POSIX interoperability proof of concept.
#
#     make
#     make clean
#

CC ?= cc
CFLAGS ?= -O2
WARNINGS = -std=c99 -Wall -Wextra

all: lwmq-posix-peer

lwmq-posix-peer: lwmq-posix-peer.c lwmq-wire.h
	$(CC) $(WARNINGS) $(CFLAGS) -o $@ lwmq-posix-peer.c

clean:
	rm -f lwmq-posix-peer

.PHONY: all clean
