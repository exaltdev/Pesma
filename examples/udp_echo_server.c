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
