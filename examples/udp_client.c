#include "pesma.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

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
