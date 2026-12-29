# make            builds the static test programs for the device
# make CC=...     with another aarch64 compiler
CC     = aarch64-linux-gnu-gcc
CFLAGS = -O2 -Wall -static -pthread -s

PROGS = rambw ramcheck cpuclock

all: $(PROGS)

%: %.c
	$(CC) $(CFLAGS) -o $@ $<

# uses the GPU: needs the Android NDK
roadbw: roadbw.c
	$(NDK)/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android30-clang \
		-O2 -Wall -s -o $@ $< -lEGL -lGLESv3

clean:
	rm -f $(PROGS) roadbw
