#include "pesma_internal.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

/* Utilities */

PType pesma_handle_get_type(PHandle* handle)
{
    if(!handle) {
        fprintf(stderr, "[PESMA] file_size: NULL handle\n");
        return 0;
    }
    return handle->type;
}

PHandle* pesma_internal_handle_create(PType type, size_t buffer_size)
{
    PHandle* handle;
    PBuffer* buff;
    uint8_t* data;

    handle = calloc(sizeof(*handle), 1);
    if(!handle) {
        fprintf(stderr, "[PESMA] handle creation: calloc fail (handle)\n");
        return NULL;
    }
    handle->type = type;
    handle->backend.file.fd = -1;
    handle->backend.socket.fd = -1;

    buff = pesma_internal_get_wbuff(handle);
    data = calloc(buffer_size, 1);

    if(data == NULL) {
        fprintf(stderr, "[PESMA] handle creation: calloc fail (buffer)\n");
        pesma_handle_free(handle);
        return NULL;
    }
    buff->data = data;
    buff->size = buffer_size;
    buff->used = 0;
    buff->front = 0;
    buff->back = 0;

    if(type == P_TYPE_BUFFER)
        return handle;

    buff = pesma_internal_get_rbuff(handle);
    data = calloc(buffer_size, 1);
    if(data == NULL) {
        fprintf(stderr, "[PESMA] handle creation: calloc fail (buffer)\n");
        pesma_handle_free(handle);
        return NULL;
    }
    buff->data = data;
    buff->size = buffer_size;
    buff->used = 0;
    buff->front = 0;
    buff->back = 0;

    return handle;
}

int pesma_handle_free(PHandle* handle)
{
    if(!handle) {
        return -1;
    }

    if(handle->type == P_TYPE_FILE || handle->type == P_TYPE_FIFO) {
        free(handle->backend.file.path);
        if(handle->backend.file.fd != -1)
            close(handle->backend.file.fd);
    }
    if(handle->type == P_TYPE_SOCKET) {
        if(handle->backend.socket.fd != -1)
            close(handle->backend.socket.fd);
    }


    if(handle->type == P_TYPE_BUFFER)
        free(handle->buffs.ring.data);
    else {
        free(pesma_internal_get_rbuff(handle)->data);
        free(pesma_internal_get_wbuff(handle)->data);
    }

    free(handle);
    return 0;
}

int pesma_buffer_clear(PHandle* handle, char type)
{
    PBuffer* buff;

    if(!handle) {
        fprintf(stderr, "[PESMA] buffer_clear: NULL handle\n");
        return -1;
    }
    if(type == 'w')
        buff = pesma_internal_get_wbuff(handle);
    else if(type == 'r')
        buff = pesma_internal_get_rbuff(handle);
    else {
        fprintf(stderr, "[PESMA] Attempting to clear nonexistant buffer type\n");
        return -1;
    }

    buff->used = 0;
    buff->front = 0;
    buff->back = 0;
    return 0;
}

ssize_t pesma_readable_bytes(PHandle* handle)
{
    if(!handle) {
        fprintf(stderr, "[PESMA] readable_bytes: NULL handle\n");
        return -1;
    }
    return pesma_internal_get_rbuff(handle)->used;
}

ssize_t pesma_writeable_bytes(PHandle* handle)
{
    if(!handle) {
        fprintf(stderr, "[PESMA] writeable_bytes: NULL handle\n");
        return -1;
    }
    return pesma_internal_get_wbuff(handle)->size - pesma_internal_get_wbuff(handle)->used;
}

/* Memory buffer (FIFO) */

PHandle* pesma_buffer_create(size_t capacity)
{ return pesma_internal_handle_create(P_TYPE_BUFFER, capacity); }

/* Universal send/recv functions */

ssize_t pesma_send(PHandle* handle, size_t len)
{
    int fd;
    int is_socket;
    PBuffer* buff;
    size_t to_send, first;
    ssize_t total;

    if(!handle) {
        fprintf(stderr, "[PESMA] send: NULL handle\n");
        return -1;
    }

    if(handle->type == P_TYPE_BUFFER)
        //noop
        return 0;

    is_socket = 0;
    switch(handle->type) {
    case P_TYPE_FILE:
    case P_TYPE_FIFO: fd = handle->backend.file.fd; break;
    case P_TYPE_SOCKET:
        if(handle->backend.socket.type == P_UDP) {
            if(!handle->backend.socket.is_connected) {
                fprintf(stderr,
                    "[PESMA] send: UDP handle is bound, not connected. Use pesma_udp_send_to.\n");
                return -1;
            }
            return pesma_udp_send_to(handle, NULL, 0);
        }
        if(handle->backend.socket.type == P_TCP_SERVER) {
            fprintf(stderr, "[PESMA] Attempting i/o on listening socket\n");
            return -1;
        }
        fd = handle->backend.socket.fd;
        is_socket = 1;
        break;
    default: return -1;
    }

    buff = pesma_internal_get_wbuff(handle);
    to_send = len < buff->used ? len : buff->used;
    if(to_send == 0)
        return 0;

    first = buff->size - buff->back;
    if(first > to_send)
        first = to_send;

    total = is_socket ? send(fd, buff->data + buff->back, first, 0)
                      : write(fd, buff->data + buff->back, first);
    if(total <= 0)
        return total;

    buff->back = (buff->back + total) % buff->size;
    buff->used -= total;

    return total;
}

ssize_t pesma_recv(PHandle* handle, size_t len)
{
    int fd;
    int is_socket;
    PBuffer* buff;
    size_t space, to_read, first;
    ssize_t total;

    if(!handle) {
        fprintf(stderr, "[PESMA] recv: NULL handle\n");
        return -1;
    }

    if(handle->type == P_TYPE_BUFFER) {
        fprintf(stderr, "[PESMA] recv: Attempting i/o on buffer handle\n");
        return -1;
    }

    is_socket = 0;
    switch(handle->type) {
    case P_TYPE_FILE:
    case P_TYPE_FIFO: fd = handle->backend.file.fd; break;
    case P_TYPE_SOCKET:
        if(handle->backend.socket.type == P_UDP) {
            if(!handle->backend.socket.is_connected) {
                fprintf(stderr,
                    "[PESMA] recv: UDP handle is bound, not connected. Use pesma_udp_recv_from.\n");
                return -1;
            }
            return pesma_udp_recv_from(handle, NULL, NULL, 0);
        }
        if(handle->backend.socket.type == P_TCP_SERVER) {
            fprintf(stderr, "[PESMA] Attempting i/o on listening socket\n");
            return -1;
        }
        fd = handle->backend.socket.fd;
        is_socket = 1;
        break;
    default: return -1;
    }

    buff = pesma_internal_get_rbuff(handle);
    space = buff->size - buff->used;
    to_read = len < space ? len : space;
    if(to_read == 0)
        return 0;

    first = buff->size - buff->front;
    if(first > to_read)
        first = to_read;

    total = is_socket ? recv(fd, buff->data + buff->front, first, 0)
                      : read(fd, buff->data + buff->front, first);
    if(total <= 0)
        return total;

    buff->front = (buff->front + total) % buff->size;
    buff->used += total;

    return total;
}

/* BE bytes -> native value */
void pesma_internal_be_to_value(const uint8_t* in, size_t size, void* value)
{
    static const uint16_t probe = 1;
    int host_is_le;
    uint8_t* bytes;


    host_is_le = *(const uint8_t*) &probe == 1;
    bytes = (uint8_t*) value;
    if(host_is_le) {
        for(size_t i = 0; i < size; i++) bytes[i] = in[size - 1 - i];
    }
    else {
        memcpy(bytes, in, size);
    }
}

/* Native value -> BE bytes */
void pesma_internal_value_to_be(uint8_t* out, size_t size, void* value)
{
    static const uint16_t probe = 1;
    int host_is_le;
    const uint8_t* bytes;

    host_is_le = *(const uint8_t*) &probe == 1;

    bytes = (const uint8_t*) value;
    if(host_is_le) {
        for(size_t i = 0; i < size; i++) out[i] = bytes[size - 1 - i];
    }
    else {
        memcpy(out, bytes, size);
    }
}

/* Typed write helpers */

ssize_t pesma_internal_write(PHandle* handle, size_t type_size, void* value, const char* message)
{
    uint8_t bytes[P_MAX_TYPE_SIZE] = {0};
    PBuffer* buff;
    uint8_t* data;

    if(!handle) {
        fprintf(stderr, "[PESMA] write_%s: NULL handle\n", message);
        return -1;
    }

    buff = pesma_internal_get_wbuff(handle);
    data = buff->data;

    if(buff->size - buff->used < type_size) {
        fprintf(stderr, "[PESMA] The write buffer size is too small to write %s\n", message);
        return -1;
    }

    pesma_internal_value_to_be(bytes, type_size, value);

    for(size_t i = 0; i < type_size; i++) {
        data[buff->front++] = bytes[i];
        buff->front %= buff->size;
        buff->used++;
    }

    return 0;
}

ssize_t pesma_write_int8(PHandle* handle, int8_t value)
{ return pesma_internal_write(handle, sizeof(value), &value, "int8_t"); }

ssize_t pesma_write_int16(PHandle* handle, int16_t value)
{ return pesma_internal_write(handle, sizeof(value), &value, "int16_t"); }

ssize_t pesma_write_int32(PHandle* handle, int32_t value)
{ return pesma_internal_write(handle, sizeof(value), &value, "int32_t"); }

ssize_t pesma_write_int64(PHandle* handle, int64_t value)
{ return pesma_internal_write(handle, sizeof(value), &value, "int64_t"); }

ssize_t pesma_write_uint8(PHandle* handle, uint8_t value)
{ return pesma_internal_write(handle, sizeof(value), &value, "uint8_t"); }

ssize_t pesma_write_uint16(PHandle* handle, uint16_t value)
{ return pesma_internal_write(handle, sizeof(value), &value, "uint16_t"); }

ssize_t pesma_write_uint32(PHandle* handle, uint32_t value)
{ return pesma_internal_write(handle, sizeof(value), &value, "uint32_t"); }

ssize_t pesma_write_uint64(PHandle* handle, uint64_t value)
{ return pesma_internal_write(handle, sizeof(value), &value, "uint64_t"); }

ssize_t pesma_write_float(PHandle* handle, float value)
{ return pesma_internal_write(handle, sizeof(value), &value, "float"); }

ssize_t pesma_write_double(PHandle* handle, double value)
{ return pesma_internal_write(handle, sizeof(value), &value, "double"); }

ssize_t pesma_write_char(PHandle* handle, char value)
{ return pesma_internal_write(handle, sizeof(value), &value, "char"); }

ssize_t pesma_write_bytestream(PHandle* handle, const char* str, size_t length)
{
    PBuffer* buff;
    uint8_t* data;

    if(!handle) {
        fprintf(stderr, "[PESMA] write_bytestream: NULL handle\n");
        return -1;
    }

    buff = pesma_internal_get_wbuff(handle);
    data = buff->data;

    if(buff->size - buff->used < length) {
        fprintf(stderr,
            "[PESMA] The write buffer size is too small to write string length %zu\n",
            length);
        return -1;
    }

    for(size_t i = 0; i < length; i++) {
        data[buff->front++] = str[i];
        buff->front %= buff->size;
        buff->used++;
    }

    return 0;
}

/* Typed read helpers */

ssize_t pesma_internal_read(PHandle* handle, size_t type_size, void* value, const char* message)
{
    PBuffer* buff;
    uint8_t* data;
    uint8_t bytes[P_MAX_TYPE_SIZE] = {0};

    if(!handle) {
        fprintf(stderr, "[PESMA] read_%s: NULL handle\n", message);
        return -1;
    }

    buff = pesma_internal_get_rbuff(handle);
    data = buff->data;
    if(type_size > buff->used) {
        fprintf(stderr,
            "[PESMA] Attempting to read %s while there is not enough space in buffer\n",
            message);
        return -1;
    }
    for(size_t i = 0; i < type_size; i++) {
        bytes[i] = data[buff->back++];
        buff->back %= buff->size;
        buff->used--;
    }

    pesma_internal_be_to_value(bytes, type_size, value);

    return 0;
}

ssize_t pesma_read_int8(PHandle* handle, int8_t* value)
{ return pesma_internal_read(handle, sizeof(int8_t), value, "int8_t"); }

ssize_t pesma_read_int16(PHandle* handle, int16_t* value)
{ return pesma_internal_read(handle, sizeof(int16_t), value, "int16_t"); }

ssize_t pesma_read_int32(PHandle* handle, int32_t* value)
{ return pesma_internal_read(handle, sizeof(int32_t), value, "int32_t"); }

ssize_t pesma_read_int64(PHandle* handle, int64_t* value)
{ return pesma_internal_read(handle, sizeof(int64_t), value, "int64_t"); }

ssize_t pesma_read_uint8(PHandle* handle, uint8_t* value)
{ return pesma_internal_read(handle, sizeof(uint8_t), value, "uint8_t"); }

ssize_t pesma_read_uint16(PHandle* handle, uint16_t* value)
{ return pesma_internal_read(handle, sizeof(uint16_t), value, "uint16_t"); }

ssize_t pesma_read_uint32(PHandle* handle, uint32_t* value)
{ return pesma_internal_read(handle, sizeof(uint32_t), value, "uint32_t"); }

ssize_t pesma_read_uint64(PHandle* handle, uint64_t* value)
{ return pesma_internal_read(handle, sizeof(uint64_t), value, "uint64_t"); }

ssize_t pesma_read_float(PHandle* handle, float* value)
{ return pesma_internal_read(handle, sizeof(float), value, "float"); }

ssize_t pesma_read_double(PHandle* handle, double* value)
{ return pesma_internal_read(handle, sizeof(double), value, "double"); }

ssize_t pesma_read_char(PHandle* handle, char* value)
{ return pesma_internal_read(handle, sizeof(char), value, "char"); }

ssize_t pesma_read_bytestream(PHandle* handle, char* dst, size_t length)
{
    PBuffer* buff;
    uint8_t* data;

    if(!handle) {
        fprintf(stderr, "[PESMA] read_bytestream: NULL handle\n");
        return -1;
    }

    buff = pesma_internal_get_rbuff(handle);
    data = buff->data;

    if(buff->used < length) {
        fprintf(stderr, "[PESMA] Not enough space in buffer for %zu byte read\n", length);
        return -1;
    }

    for(size_t i = 0; i < length; i++) {
        dst[i] = data[buff->back++];
        buff->back %= buff->size;
        buff->used--;
    }

    return 0;
}
