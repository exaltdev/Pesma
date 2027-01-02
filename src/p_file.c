#include "pesma_internal.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* File operations */

PHandle* pesma_file_open(const char* path, int flags, mode_t mode)
{
    int fd;
    PHandle* handle;

    fd = open(path, flags, mode);
    if(fd == -1) {
        return NULL;
    }

    handle = pesma_internal_handle_create(P_TYPE_FILE, FILE_BUFFER_SIZE);

    if(!handle) {
        close(fd);
        return NULL;
    }

    handle->backend.file.fd = fd;
    handle->backend.file.path = strdup(path);
    if(!handle->backend.file.path) {
        fprintf(stderr, "[PESMA] malloc fail\n");
        pesma_handle_free(handle);
        return NULL;
    }
    return handle;
}

PHandle* pesma_fifo_open(const char* path, int flags, mode_t mode)
{
    int fd;
    PHandle* handle;
    struct stat buff;

    if(mkfifo(path, mode) == -1 && errno != EEXIST) {
        return NULL;  //EACCES, ENOENT, etc.
    }

    fd = open(path, flags);

    if(fd == -1)
        return NULL;

    if(fstat(fd, &buff) == -1) {
        close(fd);
        return NULL;
    }
    if(!S_ISFIFO(buff.st_mode)) {
        fprintf(stderr, "[PESMA] fifo_open: path is not a FIFO\n");
        close(fd);
        return NULL;
    }

    handle = pesma_internal_handle_create(P_TYPE_FIFO, FILE_BUFFER_SIZE);

    if(!handle) {
        close(fd);
        return NULL;
    }

    handle->backend.file.fd = fd;
    handle->backend.file.path = strdup(path);
    if(!handle->backend.file.path) {
        fprintf(stderr, "[PESMA] malloc fail\n");
        pesma_handle_free(handle);
        return NULL;
    }
    return handle;
}

off_t pesma_file_size(PHandle* handle)
{
    if(!handle) {
        fprintf(stderr, "[PESMA] file_size: NULL handle\n");
        return -1;
    }

    if(handle->type != P_TYPE_FILE) {
        fprintf(stderr, "[PESMA] file_size: non file handle\n");
        return -1;
    }

    off_t current = lseek(handle->backend.file.fd, 0, SEEK_CUR);
    if(current == -1)
        return -1;

    off_t size = lseek(handle->backend.file.fd, 0, SEEK_END);
    if(size == -1) {
        lseek(handle->backend.file.fd, current, SEEK_SET);
        return -1;
    }

    lseek(handle->backend.file.fd, current, SEEK_SET);
    return size;
}

off_t pesma_file_seek(PHandle* handle, off_t offset, int whence)
{
    if(!handle) {
        fprintf(stderr, "[PESMA] file_seek: NULL handle\n");
        return -1;
    }

    if(handle->type != P_TYPE_FILE) {
        fprintf(stderr, "[PESMA] file_size: non file handle\n");
        return -1;
    }

    return lseek(handle->backend.file.fd, offset, whence);
}

off_t pesma_file_tell(PHandle* handle)
{
    if(!handle) {
        fprintf(stderr, "[PESMA] file_tell: NULL handle\n");
        return -1;
    }

    if(handle->type != P_TYPE_FILE) {
        fprintf(stderr, "[PESMA] file_size: non file handle\n");
        return -1;
    }

    return lseek(handle->backend.file.fd, 0, SEEK_CUR);
}
