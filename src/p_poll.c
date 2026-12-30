#include "pesma_internal.h"
#include <errno.h>
#include <string.h>

#include <poll.h>

short pesma_poll_single(PHandle* handle, short event, int timeout)
{
    short revent;
    int ret;

    if(!handle) {
        fprintf(stderr, "[PESMA] poll_single: NULL handle\n");
        return -1;
    }

    ret = pesma_poll_multi(&handle, 1, event, &revent, timeout);
    if(ret <= 0)
        return ret;
    return revent;
}

int pesma_poll_multi(PHandle** handles, size_t count, short event, short* revents_out, int timeout)
{
    struct pollfd* pfds;
    int ready;

    if(!revents_out) {
        fprintf(stderr, "[PESMA] poll: revents_out is NULL\n");
        return -1;
    }

    memset(revents_out, 0, sizeof(short) * count);

    if(!handles) {
        fprintf(stderr, "[PESMA] poll: handles is NULL\n");
        return -1;
    }
    if(count == 0) {
        fprintf(stderr, "[PESMA] poll: count is 0\n");
        return -1;
    }

    pfds = malloc(count * sizeof(struct pollfd));

    if(!pfds)
        return -1;

    for(size_t i = 0; i < count; i++) {
        if(!handles[i]) {
            fprintf(stderr, "[PESMA] poll: handles[%zu] is NULL\n", i);
            free(pfds);
            return -1;
        }
        switch(handles[i]->type) {
        case P_TYPE_SOCKET: pfds[i].fd = handles[i]->backend.socket.fd; break;
        case P_TYPE_FILE  :
        case P_TYPE_FIFO  : pfds[i].fd = handles[i]->backend.file.fd; break;
        default:
            fprintf(stderr, "[PESMA] poll: handle %zu is not fd-backed\n", i);
            free(pfds);
            return -1;
        }
        pfds[i].events = event;
        pfds[i].revents = 0;
    }

    ready = poll(pfds, count, timeout);

    if(ready == -1) {
        int saved = errno;
        free(pfds);
        errno = saved;
        return -1;
    }

    for(size_t i = 0; i < count; i++) revents_out[i] = pfds[i].revents;
    free(pfds);

    return ready;
}
