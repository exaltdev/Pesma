CC      = gcc
CFLAGS  = -g -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -I../inc
LDFLAGS = -L../build -Wl,-rpath,'$$ORIGIN/../../build' -lpesma

EXAMPLES = buffer_roundtrip framing tcp_client tcp_echo_server udp_echo_server udp_client
BINARIES = $(addprefix build/,$(EXAMPLES))

.PHONY: all clean run

all: $(BINARIES)

build/%: %.c | build
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

build:
	mkdir -p build

# The two self-contained examples
run: build/buffer_roundtrip build/framing
	./build/buffer_roundtrip
	./build/framing

clean:
	rm -rf build
