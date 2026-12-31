# Pesma

A small C99 library for building wire protocols.

Pesma handles the byte transport - TCP and UDP sockets, files, FIFOs, and in-memory
buffers - behind one opaque handle type with endianness-correct typed I/O.

This is meant to allow developers to write any needed protocol with verbose, typed
read write functions. The API in principle behaves the same whether the 
handle is bound to a socket, file or buffer.

---

## Features

- **One API, four backends.** TCP and UDP sockets, files, FIFOs, and memory buffers
  all flow through the same `pesma_read_*` / `pesma_write_*` typed helpers.
- **Opaque handles.** `pesma.h` forward-declares `PHandle`; the struct
  layout is not a compatibility promise.
- **Endianness as a feature.** Every typed write emits big-endian bytes;
  every typed read decodes big-endian back to host order. Your protocol
  is portable by construction.
- **Typed I/O helpers** for `int8/16/32/64`, `uint8/16/32/64`, `float`,
  `double`, `char`, and raw byte streams.
- **POSIX-faithful file API.** `pesma_file_open` takes `open(2)` flags
  and `mode_t`, not string modes.
- **UDP** Connected and bound sockets function, one datagram per i/o call. 
- **Poll** `pesma_poll_single/multi` - `poll(2)` wrapper for fd-backed PHandle
- **Thread-friendly.** Handles are I/O primitives - you compose them into
  threads or event loops as your architecture demands.
- **CMake FetchContent-ready.** `GIT_REPOSITORY` + `GIT_TAG <ver>`, zero
  external dependencies.

---

## Design decisions


- **Why up-to-n `pesma_recv` / `pesma_send`?** One syscall per call,
  return whatever arrived. Callers loop for "exactly n". This keeps the
  library out of the blocking-vs-nonblocking decision - that belongs in
  the wrapper layer where the application has context. The consumer can
  and is encouraged to write a wrapper if they need "exactly n" bytes,
  which is done similarly to basic send/recv architecture


- **Why POSIX `open(2)` flags instead of `fopen`-style string modes?**
  Strings conflate four orthogonal concerns (`O_RDWR` / `O_WRONLY`,
  `O_CREAT`, `O_TRUNC`, `O_APPEND`). stdio has no way to express "create
  if missing, don't truncate" - a pattern real code needs constantly.
  The original spec (v0.1) had a string mode parser, but POSIX flags
  turned out to be more ergonomic.

- **Why endianness in the library, not the caller?** Wire format is not
  host-native. Making the caller do their own byte-swap is asking for a
  bug. `pesma_write_uint32` writes big-endian; the library owns this.
  If host byte order writes exist, `pesma_write_bytestream` allows for
  raw byte transport.

- **Why opaque handles?** The alternative - exposing `struct PHandle` -
  freezes every internal field forever. Opacity means the buffer model,
  the union layout, the fd storage can all change without breaking
  consumers. Consumers can query buffer space to read/write with 
  `pesma_readable/writeable_bytes` helpers. As `pesma_send/recv` already
  returns bytes count read/written, these 2 helpers are the only ones
  needed to keep state

- **Why one ring for buffer handles, two for sockets/files?** A buffer
  handle has no latency to bridge; writes are immediately readable.
  Sockets and files need separate read and write rings because bytes 
  arrive from the OS at unpredictable times into a receive ring and 
  leave into a send ring on their own schedules. An architecture of
  two buffers was tried in a previous version (v0.2), but it proved
  unmanageable with conventional methods

---

## Build

### Dependencies

- C99 compiler (GCC or Clang)
- POSIX environment (Linux tested; other POSIX should work but untested)
- CMake 3.15 or newer (only for consumers / installation - local dev build uses `make`)

### From source

```bash
make            # builds build/libpesma.so and build/pesma_test
make test       # runs the test suite
make memcheck   # runs tests under valgrind
make clean      # removes build/ and src/obj/
```

### Via CMake FetchContent

```cmake
include(FetchContent)
FetchContent_Declare(pesma
    GIT_REPOSITORY https://github.com/exaltdev/Pesma.git
    GIT_TAG        v0.3
)
FetchContent_MakeAvailable(pesma)

target_link_libraries(your_target PRIVATE pesma)
```

### System-wide installation

Not yet supported. The `CMakeLists.txt` includes
`install()` rules, but they haven't been validated against a downstream
consumer project using `find_package(Pesma)`. For now, use FetchContent, 
it's the tested path.

If you want to test the install rules locally anyway:

```bash
cmake -B build-cmake -S .
cmake --build build-cmake
cmake --install build-cmake --prefix /usr/local
```

### Compile commands (for LSP / IDE tooling)

The Makefile doesn't emit compile_commands.json. Use one of:

```bash
cmake -B build-cmake -S .   # CMake generates it
# or
bear -- make                # intercept the make invocation
```

---

## Quickstart

### Buffer round trip (no network/file)

```c
#include "pesma.h"
#include <stdio.h>
#include <stdint.h>

int main(void) {
    PHandle* h = pesma_buffer_create(1024);
    if (!h) return 1;

    pesma_write_uint32(h, 0xDEADBEEF);
    if (pesma_readable_bytes(h) != 4) { printf("fail\n"); return 1; }

    uint32_t v = 0;
    pesma_read_uint32(h, &v);
    printf("read back: 0x%08X\n", v);  /* 0xDEADBEEF */

    pesma_handle_free(h);
    return 0;
}
```

### TCP Echo server

```c
#include "pesma.h"
#include <stdio.h>
#include <stdint.h>

int main(void) {
    PHandle* server = pesma_tcp_listen(8080);
    if (!server) return 1;

    PHandle* client = pesma_tcp_accept(server);
    if (!client) { pesma_handle_free(server); return 1; }

    pesma_recv(client, 64);
    ssize_t n = pesma_readable_bytes(client);
    char buf[64] = {0};
    pesma_read_bytestream(client, buf, n);
    printf("got: %s\n", buf);

    pesma_write_bytestream(client, buf, n);
    pesma_send(client, n);

    pesma_handle_free(client);
    pesma_handle_free(server);
    return 0;
}
```

### TCP Client

```c
#include "pesma.h"

int main(void) {
    PHandle* h = pesma_tcp_connect("127.0.0.1", 8080);
    if (!h) return 1;

    pesma_write_bytestream(h, "hello", 5);
    pesma_send(h, 5);

    pesma_handle_free(h);
    return 0;
}
```

### UDP Echo server

```c
#include "pesma.h"
#include <stdio.h>

int main(void) {
    PHandle* server = pesma_udp_bind(8080);
    if (!server) return 1;

    char host[64] = {0};
    uint16_t port = 0;

    ssize_t n = pesma_udp_recv_from(server, host, &port, sizeof(host));
    if (n < 0) { pesma_handle_free(server); return 1; }

    char buf[64] = {0};
    pesma_read_bytestream(server, buf, n);
    printf("got from %s:%u: %s\n", host, port, buf);

    /* reply to whoever sent it */
    pesma_write_bytestream(server, buf, n);
    pesma_udp_send_to(server, host, port);

    pesma_handle_free(server);
    return 0;
}
```

---

## Full API

See **`inc/pesma.h`** for the complete public API with doc comments.

Categories:

- **TCP sockets** - `pesma_tcp_connect`, `pesma_tcp_listen`, `pesma_tcp_accept`
- **UDP sockets** — `pesma_udp_connect`, `pesma_udp_bind`, `pesma_udp_send_to`, `pesma_udp_recv_from`
- **Socket utilities** - `pesma_socket_shutdown`, `set_nonblock`,
  `set_reuseaddr`, `set_keepalive`, `set_nodelay`, `get_error`, `get_peer`,
  `get_local`
- **File / FIFO** - `pesma_file_open`, `pesma_fifo_open`, `pesma_file_size`,
  `pesma_file_seek`, `pesma_file_tell`
- **Polling** — `pesma_poll_single`, `pesma_poll_multi`
- **Buffer** - `pesma_buffer_create`
- **Typed I/O** - `pesma_read_*` / `pesma_write_*` for all primitive types
- **Byte I/O** - `pesma_send`, `pesma_recv`, `pesma_read_bytestream`,
  `pesma_write_bytestream`
- **Space queries** - `pesma_readable_bytes`, `pesma_writeable_bytes`
- **Utilities** - `pesma_handle_get_type`, `pesma_handle_free`, `pesma_buffer_clear`


---

## Status

**v0.3 is the current stable pin.** It has:

- TCP sockets (client, server, accept, full socket options)
- UDP sockets (connected + bound modes, explicit-dest send_to / recv_from)
- File I/O with POSIX flags
- FIFO I/O with POSIX flags (rejects non-FIFOs)
- Memory buffer (single shared ring)
- Full typed I/O with endianness handling
- Fully opaque PHandle
- pesma_poll_single / pesma_poll_multi (poll wrapper for any fd handle)
- pesma_readable_bytes / pesma_writeable_bytes public space queries

**Pre-1.0.** API may change between minor versions. v0.2 and v0.3 are
both tagged; v0.3 is the current recommendation.

---

## Known limitations

- **IPv4 only**: `pesma_tcp_connect`, `pesma_tcp_listen`, and the socket
  getters cast to `sockaddr_in` unconditionally. IPv6 support is planned
  for a later version.
- **No TLS**: transport is plaintext. TLS via `dlopen("libssl.so")` is a
  possible future option (would keep the library dependency-free) but not
  currently implemented.
- **Linux tested only**: POSIX.1-2008 / `_POSIX_C_SOURCE=200809L`. Other
  POSIX systems should work but are untested.

---

## License

MIT. See [LICENSE](LICENSE) for full text.

---

## Author

Milan Minic (exaltdev)
