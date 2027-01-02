#include "pesma.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int send_msg(PHandle* h, const char* payload, size_t len);
static ssize_t recv_msg(PHandle* h, char* dst, size_t max);

int main(void)
{
    const uint16_t PORT = 9090;
    const char* MESSAGE = "hello world";
    size_t len = strlen(MESSAGE);

    pid_t pid = fork();
    if(pid == 0) {
        /* child — client. sleep so parent's bind completes first */
        struct timespec ts = {0, 50000000};
        nanosleep(&ts, NULL);

        PHandle* h = pesma_tcp_connect("127.0.0.1", PORT);
        if(!h) { perror("connect"); exit(1); }

        int ret = send_msg(h, MESSAGE, len);
        pesma_handle_free(h);
        exit(ret == 0 ? 0 : 1);
    }

    /* parent — server */
    PHandle* serv = pesma_tcp_listen(PORT);
    if(!serv) { perror("listen"); waitpid(pid, NULL, 0); return 1; }

    PHandle* client = pesma_tcp_accept(serv);
    if(!client) {
        pesma_handle_free(serv);
        waitpid(pid, NULL, 0);
        return 1;
    }

    char buf[64] = {0};
    ssize_t n = recv_msg(client, buf, sizeof(buf));
    if(n < 0) {
        fprintf(stderr, "recv_msg failed\n");
        pesma_handle_free(client);
        pesma_handle_free(serv);
        waitpid(pid, NULL, 0);
        return 1;
    }

    printf("received (%zd bytes): %.*s\n", n, (int)n, buf);

    pesma_handle_free(client);
    pesma_handle_free(serv);

    int status = 0;
    waitpid(pid, &status, 0);
    return (WIFEXITED(status) && WEXITSTATUS(status) == 0) ? 0 : 1;
}

/* Send: 4-byte length header + payload. Returns 0 on success, -1 on error. */
static int send_msg(PHandle* h, const char* payload, size_t len)
{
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

/* Receive: 4-byte length + payload. dst must hold at least `max` bytes.
 * Returns payload size, -1 on error or oversize message. */
static ssize_t recv_msg(PHandle* h, char* dst, size_t max)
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
