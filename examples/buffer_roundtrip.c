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
