#include "pesma.h"

int main(void) {
    PHandle* h = pesma_tcp_connect("127.0.0.1", 8080);
    if (!h) return 1;

    pesma_write_bytestream(h, "hello", 5);
    pesma_send(h, 5);

    pesma_handle_free(h);
    return 0;
}

