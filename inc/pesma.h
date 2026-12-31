#ifndef PESMA_H
#define PESMA_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <sys/types.h>
#include <poll.h>

/* ===============================================================
 * ===o===  PESMA - a small C99 library for protocol building
 * ===============================================================
 *
 * One PHandle*, four backends: sockets, files, FIFOs, and
 * in-memory buffers. Typed I/O writes big-endian by default,
 * protocols come out portable.
 *
 * ===============================================================
 * ===o=== ===o=== ===o=== ===o=== ===o=== ===o=== ===o=== ===o===  
 * ===============================================================
 */


/* ===============================================================
 * ===o===  HANDLE TYPES
 * ===============================================================
 *
 * PSocketType is only meaningful on P_TYPE_SOCKET handles.
 *
 * PHandle is opaque. 
 */

typedef enum {
    P_TYPE_SOCKET = 1,
    P_TYPE_FILE,
    P_TYPE_BUFFER,
    P_TYPE_FIFO
} PType;

typedef enum {
    P_TCP_SERVER,
    P_TCP_CLIENT,
    P_TCP_CONNECTION,
    P_UDP
} PSocketType;

typedef struct PHandle PHandle;

#ifdef __cplusplus
extern "C" {
#endif

/* ===============================================================
 * ===o===  TCP SOCKETS
 * ===============================================================
 *
 * IPv4 only.
 *
 * listen() gives you a P_TCP_SERVER handle,
 * accept() blocks until a client arrives and hands you a new
 * P_TCP_CONNECTION handle for that client.
 * connect() connects to a bound socket,
 * returns a P_TCP_CLIENT handle.
 *
 * Functions return NULL on failure.
 *
 * Shutting down the listener makes an in progress accept return NULL
 * with errno == EINVAL.
 *
 */

PHandle* pesma_tcp_connect(const char* host, uint16_t port);
PHandle* pesma_tcp_listen(uint16_t port);
PHandle* pesma_tcp_accept(PHandle* server);

/* ===============================================================
 * ===o===  UDP SOCKETS
 * ===============================================================
 *
 * IPv4 only.
 *
 * Connected (from udp_connect): pesma_send / pesma_recv work similar to TCP,
 * len is ignored, whole write buffer goes out as one datagram,
 * one datagram comes in on recv. Buffer cleared on use.
 *
 * Bound (from udp_bind): no peer, send / recv return -1. Use the
 * send_to / recv_from functions with an explicit address.
 *
 * Zero-byte datagram is a valid message.
 *
 * connect/bind return NULL on error, send_to/recv_from
 * return -1 on error.
 */

PHandle* pesma_udp_connect(const char* host, uint16_t port);
PHandle* pesma_udp_bind(uint16_t port);

/* host == NULL - use the connected peer (equivalent to pesma_send,
 *                returns -1 on bound handle).
 * host != NULL - resolve destination via getaddrinfo per call. Works on both
 *                bound and connected handles: on a connected handle, the
 *                explicit dest overrides the connected peer for this
 *                datagram only.
 *
 * Note: on some BSDs, sendto with an explicit dest on a connected handle
 * returns EISCONN instead of overriding. Linux is the tested target, and
 * portability across BSDs would require dropping the connection first
 * (or using a separate bound handle)
 */
ssize_t pesma_udp_send_to(PHandle* handle, const char* host, uint16_t port);

/* out_host / out_port are optional,
 * out_len is the size of the out_host buffer (NULL,NULL,0 to not use).
 * Clears the read buffer, then pulls one datagram into it.
 * Returns datagram size, -1 on error. */
ssize_t pesma_udp_recv_from(PHandle* handle, char* out_host, uint16_t* out_port, size_t out_len);

/* ===============================================================
 * ===o===  SOCKET OPTIONS
 * ===============================================================
 *
 * Options for advanced use, the tcp/udp functions set defaults
 * that work out of the box.
 *
 * set_keepalive and set_nodelay reject UDP handles.
 *
 * get_error reads-and-clears the SO_ERROR slot.
 * 0 = no pending error, >0 = pending errno value,
 * -1 = getsockopt itself failed.
 *
 * get_peer / get_local write the address string into the caller's
 * buffer, port optional (NULL to not use).
 *
 * Other options return 0 on success, -1 on error.
 */

int pesma_socket_shutdown(PHandle* handle, int how);
int pesma_socket_set_reuseaddr(PHandle* handle, bool enable);
int pesma_socket_set_nonblock(PHandle* handle, bool enable);
int pesma_socket_set_keepalive(PHandle* handle, bool enable);
int pesma_socket_set_nodelay(PHandle* handle, bool enable);
int pesma_socket_get_error(PHandle* handle);
int pesma_socket_get_peer(PHandle* handle, char* ip_str, size_t ip_len, uint16_t* port);
int pesma_socket_get_local(PHandle* handle, char* ip_str, size_t ip_len, uint16_t* port);

/* ===============================================================
 * ===o===  FILE / FIFO
 * ===============================================================
 *
 * POSIX open semantics. flags is a bitwise-OR of O_* flags
 * (O_RDONLY, O_WRONLY, O_RDWR plus O_CREAT, O_TRUNC, O_APPEND, etc).
 * mode is only consulted when O_CREAT is set, ignored otherwise.
 *
 * pesma_fifo_open creates the FIFO if missing (mkfifo, EEXIST ignored),
 * opens with the given flags, then checks whether the opened fd is a FIFO.
 * Regular files and directories are rejected.
 * Opening a FIFO blocks until the peer opens the other end, unless
 * O_NONBLOCK is passed in flags.
 * Returns NULL on error.
 *
 * file_seek / file_size / file_tell operate on the raw fd and do NOT
 * invalidate buffered data. Seeking after a pesma_recv can cause
 * subsequent reads to return stale bytes from the read ring. Call
 * pesma_buffer_clear(handle, 'r') before seeking if applicable.
 * Returns -1 on error.
 */

PHandle* pesma_file_open(const char* path, int flags, mode_t mode);
PHandle* pesma_fifo_open(const char* path, int flags, mode_t mode);
off_t    pesma_file_size(PHandle* handle);
off_t    pesma_file_seek(PHandle* handle, off_t offset, int whence);
off_t    pesma_file_tell(PHandle* handle);

/* ===============================================================
 * ===o===  MEMORY BUFFER
 * ===============================================================
 *
 * Standalone in-memory ring buffer. Read and write
 * share one ring and writes are immediately readable.
 * Buffer handles use the typed I/O helpers (pesma_write_* /
 * pesma_read_*) directly. pesma_send is a no-op returning 0 on buffer
 * handles, pesma_recv returns -1 (no syscall to make).
 *
 * For P_TYPE_BUFFER handles, pesma_readable_bytes +
 * pesma_writeable_bytes == capacity at all times.
 */

PHandle* pesma_buffer_create(size_t capacity);

/* ===============================================================
 * ===o===  POLLING
 * ===============================================================
 *
 * poll wrapper for any fd handle.
 * Buffer handles have no fd and are rejected with -1.
 *
 * events is a poll(2) bitmask (POLLIN, POLLOUT, POLLPRI).
 * POLLHUP / POLLERR / POLLNVAL always appear,
 * and you check them in the revents output.
 *
 * timeout_ms: -1 = block, 0 = immediate, >0 = ms.
 * single - returns revents mask, 0 on timeout, -1 on error.
 * multi  - returns count of ready handles, -1 on error, 
 *          revents_out filled per slot. 
 */

short pesma_poll_single(PHandle* handle, short event, int timeout);
int pesma_poll_multi(PHandle** handles, size_t count, short event, short* revents_out, int timeout);

/* ===============================================================
 * ===o===  HANDLE UTILITIES
 * ===============================================================
 *
 * get_type: NULL handle returns (PType)0.
 *
 * readable/writeable_bytes: bytes buffered / bytes free. Buffer
 * handles share a ring so they sum to capacity, socket/file handles
 * have two independent rings. NULL returns -1.
 *
 * handle_free: NULL is a no-op returning 0, safe in cleanup.
 * Closes fd (unless -1), frees path string, frees rings.
 *
 * buffer_clear: 'r' or 'w'. On buffer handles both are the same ring.
 */

PType   pesma_handle_get_type(PHandle* handle);
ssize_t pesma_readable_bytes(PHandle* handle);
ssize_t pesma_writeable_bytes(PHandle* handle);
int     pesma_handle_free(PHandle* handle);
int     pesma_buffer_clear(PHandle* handle, char type);

/* ===============================================================
 * ===o===  RAW BYTE I/O
 * ===============================================================
 *
 * Up to len bytes, ONE syscall per call. Returns bytes moved
 * (>=0), 0 for EOF / nothing available, -1 on error. Callers loop for
 * exactly-n.
 *
 * On connected UDP: len is ignored, sends the whole buffer, recieves one datagram.
 * On bound UDP: both return -1. Use udp_send_to / udp_recv_from.
 * On UDP in general: clears buffer before recv, sends before clearing buffer.
 * On buffer: send returns 0, recv returns -1.
 */

ssize_t pesma_send(PHandle* handle, size_t len);
ssize_t pesma_recv(PHandle* handle, size_t len);

/* ===============================================================
 * ===o===  TYPED I/O HELPERS
 * ===============================================================
 *
 * Write / read primitive values to / from the ring buffer with
 * big-endian order. Reads and writes are symmetric.
 *
 * Returns 0 on success, -1 if the buffer lacks room (write) or lacks
 * bytes (read). No partial reads/writes, buffer state unchanged on
 * failure.
 *
 * bytestream helpers handle raw byte ranges without endianness
 * conversion.
 */

/* Typed write helpers */
ssize_t pesma_write_int8(PHandle* handle, int8_t value);
ssize_t pesma_write_int16(PHandle* handle, int16_t value);
ssize_t pesma_write_int32(PHandle* handle, int32_t value);
ssize_t pesma_write_int64(PHandle* handle, int64_t value);

ssize_t pesma_write_uint8(PHandle* handle, uint8_t value);
ssize_t pesma_write_uint16(PHandle* handle, uint16_t value);
ssize_t pesma_write_uint32(PHandle* handle, uint32_t value);
ssize_t pesma_write_uint64(PHandle* handle, uint64_t value);

ssize_t pesma_write_float(PHandle* handle, float value);
ssize_t pesma_write_double(PHandle* handle, double value);

ssize_t pesma_write_char(PHandle* handle, char value);
ssize_t pesma_write_bytestream(PHandle* handle, const char* str, size_t length);

/* Typed read helpers */
ssize_t pesma_read_int8(PHandle* handle, int8_t* value);
ssize_t pesma_read_int16(PHandle* handle, int16_t* value);
ssize_t pesma_read_int32(PHandle* handle, int32_t* value);
ssize_t pesma_read_int64(PHandle* handle, int64_t* value);

ssize_t pesma_read_uint8(PHandle* handle, uint8_t* value);
ssize_t pesma_read_uint16(PHandle* handle, uint16_t* value);
ssize_t pesma_read_uint32(PHandle* handle, uint32_t* value);
ssize_t pesma_read_uint64(PHandle* handle, uint64_t* value);

ssize_t pesma_read_float(PHandle* handle, float* value);
ssize_t pesma_read_double(PHandle* handle, double* value);

ssize_t pesma_read_char(PHandle* handle, char* value);
ssize_t pesma_read_bytestream(PHandle* handle, char* dst, size_t length);

#ifdef __cplusplus
}
#endif

#endif
