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
