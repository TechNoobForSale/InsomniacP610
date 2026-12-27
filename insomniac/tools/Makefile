# make            builds the static test programs for the device
# make CC=...     with another aarch64 compiler
CC     = aarch64-linux-gnu-gcc
CFLAGS = -O2 -Wall -static -pthread -s

PROGS = rambw ramcheck cpuclock

all: $(PROGS)

%: %.c
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(PROGS)
