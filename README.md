# Pesma

A small C99 + POSIX library for building wire protocols.

Pesma handles the byte transport - TCP and UDP sockets, files, FIFOs, and in-memory
buffers - behind one opaque handle type with endianness-correct typed I/O.

This is meant to allow developers to write any needed protocol with verbose, typed
read write functions. The API in principle behaves the same whether the 
handle is bound to a socket, file or buffer.

---

## Features

- **One API, four backends.** TCP and UDP sockets, files, FIFOs, and memory buffers
  all flow through the same `pesma_read_*` / `pesma_write_*` typed helpers.
- **Internal buffering** - Typed writes buffer into a per-handle write ring,
  `pesma_send` flushes it to the fd. `pesma_recv` pulls from the fd into the 
  read ring, typed reads consume from there. Buffer handles share one ring,
  so writes are immediately readable.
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
  which is done similarly to basic send/recv architecture. The consumer
  can and is encouraged to write a wrapper if they need 'exactly n' bytes, 
  which is done similarly to basic send/recv architecture. 
  **See the framing example in Quickstart for what that loop might looks like**.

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
  returns bytes count read/written.

- **Why one ring for buffer handles, two for sockets/files?** A buffer
  handle has no latency to bridge; writes are immediately readable.
  Sockets and files need separate read and write rings because bytes 
  arrive from the OS at unpredictable times into a receive ring and 
  leave into a send ring on their own schedules. An architecture of
  two buffers was tried in a previous version (v0.2), but it proved
  unmanageable with conventional methods

- **Why POSIX and not cross-platform?** `#ifdef` branches would make
  the code much more difficult to read, so I made a deliberate decision
  to not do cross platform. POSIX covers Linux/macOS/BSD which is my 
  target audience.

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

All of theese examples can be compiled and tested in the examples directory.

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

/*  (This echoes whatever bytes arrive — it doesn't care about message boundaries.
 *  For a message-based protocol, see the framing section below.)*/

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

### Message framing (length-prefixed)

`pesma_send` / `pesma_recv` return up-to-n bytes per call - one syscall
each. TCP also has no message boundaries: two `send`
calls may arrive as one `recv`, one `send` may need several `recv`s.
"One `recv` = one message" is the bug everyone writes at first.

Length prefix is the simplest framing. Send the length as a u32, then
the payload. On the other end read the length, then that many bytes.
Each "read exactly N" is a loop:

```c
/* Send: 4-byte length header + payload. Returns 0 on success, -1 on error. */
int send_msg(PHandle* h, const char* payload, size_t len) {
    /* Message must fit in the write buffer (default 64KB incl. the 4-byte
     * header). Prevents writing the header and then failing to write the
     * payload — which would orphan 4 bytes in the buffer. */
    if(len > 65536 - 4) return -1;

    if(pesma_write_uint32(h, (uint32_t)len) < 0) return -1;
    if(pesma_write_bytestream(h, payload, len) < 0) return -1;

    size_t total = 4 + len, sent = 0;
    while(sent < total) {
        ssize_t n = pesma_send(h, total - sent);
        if(n <= 0) return -1;
        sent += (size_t)n;
    }
    return 0;
}

/* Receive: read 4-byte length, then that many payload bytes.
   dst must hold at least `max` bytes. Returns payload size, -1 on error. */
ssize_t recv_msg(PHandle* h, char* dst, size_t max)
{
    /* Ensure 4-byte length header is buffered. */
    size_t have = (size_t)pesma_readable_bytes(h);
    while(have < 4) {
        ssize_t got = pesma_recv(h, 4 - have);
        if(got <= 0) return -1;
        have += (size_t)got;
    }

    uint32_t len;
    pesma_read_uint32(h, &len);

    /* Oversize: the 4-byte header is consumed but the payload is orphaned
     * in the read buffer. Stream is desynced — caller must close and
     * reconnect. Size `max` to your protocol's worst-case message. */
    if(len > max) return -1;

    have = (size_t)pesma_readable_bytes(h);
    while(have < len) {
        ssize_t got = pesma_recv(h, len - have);
        if(got <= 0) return -1;
        have += (size_t)got;
    }

    pesma_read_bytestream(h, dst, len);
    return (ssize_t)len;
}
```

Of course, you can also build messages as typed unions, and have packers
and unpackers based on type. (This also works with std::variant if used 
in a cpp app).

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

### UDP Connected Client

```c
int main(void)
{
    PHandle* h = pesma_udp_connect("127.0.0.1", 8080);
    if(!h) {
        perror("pesma_udp_connect");
        return 1;
    }

    /* Connected UDP has no handshake — connect() only stores the peer
     * address. This send returns success even if nothing is listening;
     * the failure shows up at recv (ICMP port unreachable → ECONNREFUSED
     * on Linux) or as a block forever if no ICMP arrives. Run the UDP
     * echo server first. */
    const char* msg = "hello";
    pesma_write_bytestream(h, msg, strlen(msg));

    /* Connected UDP: len is ignored — whole write buffer goes out as one
     * datagram. pesma_send delegates to pesma_udp_send_to(NULL, NULL). */
    if(pesma_send(h, 0) < 0) {
        perror("pesma_send");
        pesma_handle_free(h);
        return 1;
    }

    /* len ignored again one datagram comes into the read buffer. */
    ssize_t got = pesma_recv(h, 0);
    if(got <= 0) {
        fprintf(stderr, "pesma_recv failed: %s\n",
            got == 0 ? "no data" : strerror(errno));
        pesma_handle_free(h);
        return 1;
    }

    /* Datagram size is now the readable-bytes count. */
    char buf[64] = {0};
    ssize_t n = pesma_readable_bytes(h);
    pesma_read_bytestream(h, buf, (size_t)n);
    printf("got reply: %.*s\n", (int)n, buf);

    pesma_handle_free(h);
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
- **POSIX, not pure C99**: built against `_POSIX_C_SOURCE=200809L` - the
  library leans on sockets, poll(2), getaddrinfo, mkfifo, fstat, lseek,
  strdup, inet_ntop. Pure ISO C99 has no sockets. "C99" here is the
  language standard, not a portability promise. Linux tested, other POSIX
  should work but are untested. No Windows support without a POSIX layer.

---

## License

MIT. See [LICENSE](LICENSE) for full text.

---

## Author

Milan Minic (exaltdev)
