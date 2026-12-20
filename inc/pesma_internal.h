#ifndef PESMA_INTERNAL_H
#define PESMA_INTERNAL_H

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <sys/socket.h>

#ifndef PESMA_TYPES
    #define PType       uint8_t
    #define PSocketType uint8_t // shutting up the IDE (internal include remedy)
#endif

#define P_SOCKET_BUFFER_SIZE   65536
#define FILE_BUFFER_SIZE       65536
#define P_SOCKET_MAX_LISTENERS 10
#define P_MAX_TYPE_SIZE        8

/* Shared read/write buffer */
typedef struct {
    uint8_t* data;
    size_t   size;
    size_t   used;
    size_t   front;
    size_t   back;
} PBuffer;

/* Stream read/write buffer struct */
typedef struct {
    PBuffer read_buffer;
    PBuffer write_buffer;
} PStreamBuffer;

/* Socket backend */
typedef struct {
    int                     fd;
    struct sockaddr_storage addr; // replaces ip_address + port
    socklen_t               addr_len;
    PSocketType             type;
    bool                    is_connected;
} PSocketInternal;

/* File backend */
typedef struct {
    int   fd;
    char* path;
} PFileInternal;

/* Handle struct */
struct PHandle {
    PType type;
    union {
        PStreamBuffer stream;
        PBuffer       ring;
    } buffs;
    union {
        PSocketInternal socket;
        PFileInternal   file;
    } backend;
};

typedef struct PHandle PHandle;

#ifdef __cplusplus
extern "C" {
#endif

/* Internal helper functions */
PHandle* pesma_internal_handle_create (PType type, size_t buffer_size);

PBuffer* pesma_internal_get_rbuff (PHandle* handle);
PBuffer* pesma_internal_get_wbuff (PHandle* handle);

ssize_t pesma_internal_write (PHandle* handle, size_t type_size, void* value, const char* message);
ssize_t pesma_internal_read (PHandle* handle, size_t type_size, void* value, const char* message);

void pesma_internal_be_to_value (const uint8_t* in, size_t size, void* value);
void pesma_internal_value_to_be (uint8_t* out, size_t size, void* value);

#ifdef __cplusplus
}
#endif

#endif
