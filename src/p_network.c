#include "pesma_internal.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

/* TCP */

PHandle* pesma_tcp_connect(const char* host, uint16_t port)
{
    PHandle* handle;
    int sockCli = -1;
    struct addrinfo hints, *servinfo, *p;
    int rv;
    char port_str[6];
    struct sockaddr_storage peer_addr;
    socklen_t peer_addr_len = 0;

    snprintf(port_str, sizeof(port_str), "%u", port);

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    if((rv = getaddrinfo(host, port_str, &hints, &servinfo)) != 0) {
        fprintf(stderr, "[PESMA] connect: getaddrinfo: %s\n", gai_strerror(rv));
        return NULL;
    }

    for(p = servinfo; p != NULL; p = p->ai_next) {
        if((sockCli = socket(p->ai_family, p->ai_socktype, p->ai_protocol)) == -1) {
            continue;
        }

        if(connect(sockCli, p->ai_addr, p->ai_addrlen) == -1) {
            fprintf(stderr, "[PESMA] connect: %s\n", strerror(errno));
            close(sockCli);
            sockCli = -1;
            continue;
        }

        memcpy(&peer_addr, p->ai_addr, p->ai_addrlen);
        peer_addr_len = p->ai_addrlen;
        break;
    }

    freeaddrinfo(servinfo);

    if(p == NULL || sockCli == -1) {
        fprintf(stderr, "[PESMA] connect: failed to connect to %s:%u\n", host, port);
        return NULL;
    }

    handle = pesma_internal_handle_create(P_TYPE_SOCKET, P_SOCKET_BUFFER_SIZE);

    if(!handle) {
        close(sockCli);
        return NULL;
    }

    handle->backend.socket.fd = sockCli;
    memcpy(&handle->backend.socket.addr, &peer_addr, peer_addr_len);
    handle->backend.socket.addr_len = peer_addr_len;
    handle->backend.socket.type = P_TCP_CLIENT;
    handle->backend.socket.is_connected = true;

    return handle;
}

PHandle* pesma_tcp_listen(uint16_t port)
{
    PHandle* handle;
    int sockServ = -1;
    struct addrinfo hints, *servinfo, *p;
    int yes = 1;
    int rv;
    char port_str[6];
    struct sockaddr_storage bound_addr;
    socklen_t bound_addr_len = 0;

    snprintf(port_str, sizeof(port_str), "%u", port);

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    if((rv = getaddrinfo(NULL, port_str, &hints, &servinfo)) != 0) {
        fprintf(stderr, "[PESMA] listen: getaddrinfo: %s\n", gai_strerror(rv));
        return NULL;
    }

    for(p = servinfo; p != NULL; p = p->ai_next) {
        if((sockServ = socket(p->ai_family, p->ai_socktype, p->ai_protocol)) == -1) {
            continue;
        }

        if(setsockopt(sockServ, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) == -1) {
            fprintf(stderr, "[PESMA] listen: setsockopt: %s\n", strerror(errno));
            close(sockServ);
            sockServ = -1;
            continue;
        }

        if(bind(sockServ, p->ai_addr, p->ai_addrlen) == -1) {
            fprintf(stderr, "[PESMA] listen: bind: %s\n", strerror(errno));
            close(sockServ);
            sockServ = -1;
            continue;
        }

        memcpy(&bound_addr, p->ai_addr, p->ai_addrlen);
        bound_addr_len = p->ai_addrlen;
        break;
    }

    freeaddrinfo(servinfo);

    if(p == NULL || sockServ == -1) {
        fprintf(stderr, "[PESMA] listen: failed to bind any address\n");
        return NULL;
    }

    if(listen(sockServ, P_SOCKET_MAX_LISTENERS) == -1) {
        fprintf(stderr, "[PESMA] listen: %s\n", strerror(errno));
        close(sockServ);
        return NULL;
    }

    handle = pesma_internal_handle_create(P_TYPE_SOCKET, P_SOCKET_BUFFER_SIZE);

    if(!handle) {
        close(sockServ);
        return NULL;
    }


    handle->backend.socket.fd = sockServ;
    memcpy(&handle->backend.socket.addr, &bound_addr, bound_addr_len);
    handle->backend.socket.addr_len = bound_addr_len;
    handle->backend.socket.type = P_TCP_SERVER;
    handle->backend.socket.is_connected = false;

    return handle;
}

PHandle* pesma_tcp_accept(PHandle* handle)
{
    PHandle* client_handle;
    int sockCli;
    socklen_t addr_size;
    struct sockaddr_in client_addr;

    if(!handle) {
        fprintf(stderr, "[PESMA] accept: NULL handle\n");
        return NULL;
    }

    if(handle->type != P_TYPE_SOCKET || handle->backend.socket.type != P_TCP_SERVER) {
        fprintf(stderr, "[PESMA] accept: handle isn't a listening socket\n");
        return NULL;
    }

    addr_size = sizeof(client_addr);
    sockCli = accept(handle->backend.socket.fd, (struct sockaddr*) &client_addr, &addr_size);
    if(sockCli == -1) {
        // EINVAL from shutdown(SHUT_RDWR)
        if(errno != EINVAL) {
            /* shutdown(SHUT_RDWR) on the listener makes accept return EINVAL */
            fprintf(stderr, "[PESMA] accept: %s\n", strerror(errno));
        }
        return NULL;
    }

    client_handle = pesma_internal_handle_create(P_TYPE_SOCKET, P_SOCKET_BUFFER_SIZE);

    if(!client_handle) {
        close(sockCli);
        return NULL;
    }

    memcpy(&client_handle->backend.socket.addr, &client_addr, addr_size);
    client_handle->backend.socket.addr_len = addr_size;

    client_handle->backend.socket.type = P_TCP_CONNECTION;
    client_handle->backend.socket.fd = sockCli;
    client_handle->backend.socket.is_connected = true;

    return client_handle;
}

/* UDP */

PHandle* pesma_udp_connect(const char* host, uint16_t port)
{
    PHandle* handle;
    int sockCli = -1;
    struct addrinfo hints, *peerinfo, *p;
    int rv;
    char port_str[6];
    struct sockaddr_storage peer_addr;
    socklen_t peer_addr_len = 0;

    snprintf(port_str, sizeof(port_str), "%u", port);

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;

    if((rv = getaddrinfo(host, port_str, &hints, &peerinfo)) != 0) {
        fprintf(stderr, "[PESMA] connect: getaddrinfo: %s\n", gai_strerror(rv));
        return NULL;
    }

    for(p = peerinfo; p != NULL; p = p->ai_next) {
        if((sockCli = socket(p->ai_family, p->ai_socktype, p->ai_protocol)) == -1) {
            continue;
        }

        if(connect(sockCli, p->ai_addr, p->ai_addrlen) == -1) {
            fprintf(stderr, "[PESMA] connect: %s\n", strerror(errno));
            close(sockCli);
            sockCli = -1;
            continue;
        }

        memcpy(&peer_addr, p->ai_addr, p->ai_addrlen);
        peer_addr_len = p->ai_addrlen;
        break;
    }

    freeaddrinfo(peerinfo);

    if(p == NULL || sockCli == -1) {
        fprintf(stderr, "[PESMA] connect: failed to connect to %s:%u\n", host, port);
        return NULL;
    }

    handle = pesma_internal_handle_create(P_TYPE_SOCKET, P_SOCKET_BUFFER_SIZE);

    if(!handle) {
        close(sockCli);
        return NULL;
    }

    handle->backend.socket.fd = sockCli;
    memcpy(&handle->backend.socket.addr, &peer_addr, peer_addr_len);
    handle->backend.socket.addr_len = peer_addr_len;
    handle->backend.socket.type = P_UDP;
    handle->backend.socket.is_connected = true;

    return handle;
}

PHandle* pesma_udp_bind(uint16_t port)
{
    PHandle* handle;
    int sockServ = -1;
    struct addrinfo hints, *servinfo, *p;
    int yes = 1;
    int rv;
    char port_str[6];
    struct sockaddr_storage bound_addr;
    socklen_t bound_addr_len = 0;

    snprintf(port_str, sizeof(port_str), "%u", port);

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_flags = AI_PASSIVE;

    if((rv = getaddrinfo(NULL, port_str, &hints, &servinfo)) != 0) {
        fprintf(stderr, "[PESMA] listen: getaddrinfo: %s\n", gai_strerror(rv));
        return NULL;
    }

    for(p = servinfo; p != NULL; p = p->ai_next) {
        if((sockServ = socket(p->ai_family, p->ai_socktype, p->ai_protocol)) == -1) {
            continue;
        }

        if(setsockopt(sockServ, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) == -1) {
            fprintf(stderr, "[PESMA] listen: setsockopt: %s\n", strerror(errno));
            close(sockServ);
            sockServ = -1;
            continue;
        }

        if(bind(sockServ, p->ai_addr, p->ai_addrlen) == -1) {
            fprintf(stderr, "[PESMA] listen: bind: %s\n", strerror(errno));
            close(sockServ);
            sockServ = -1;
            continue;
        }

        memcpy(&bound_addr, p->ai_addr, p->ai_addrlen);
        bound_addr_len = p->ai_addrlen;
        break;
    }

    freeaddrinfo(servinfo);

    if(p == NULL || sockServ == -1) {
        fprintf(stderr, "[PESMA] listen: failed to bind any address\n");
        return NULL;
    }

    handle = pesma_internal_handle_create(P_TYPE_SOCKET, P_SOCKET_BUFFER_SIZE);

    if(!handle) {
        close(sockServ);
        return NULL;
    }

    handle->backend.socket.fd = sockServ;
    memcpy(&handle->backend.socket.addr, &bound_addr, bound_addr_len);
    handle->backend.socket.addr_len = bound_addr_len;
    handle->backend.socket.type = P_UDP;
    handle->backend.socket.is_connected = false;

    return handle;
}

ssize_t pesma_udp_send_to(PHandle* handle, const char* host, uint16_t port)
{
    PBuffer* buff;
    int fd;
    ssize_t total = -1;
    struct addrinfo hints, *peerinfo, *p;
    int rv;
    char port_str[6];

    if(!handle) {
        fprintf(stderr, "[PESMA] send_to: NULL handle\n");
        return -1;
    }

    if(handle->type != P_TYPE_SOCKET) {
        fprintf(stderr, "[PESMA] send_to: Attempting i/o on non socket handle\n");
        return -1;
    }

    if(handle->backend.socket.type != P_UDP) {
        fprintf(stderr, "[PESMA] send_to: Attempting i/o on TCP socket handle\n");
        return -1;
    }

    buff = pesma_internal_get_wbuff(handle);
    fd = handle->backend.socket.fd;

    if(!host) {
        if(!handle->backend.socket.is_connected) {
            fprintf(stderr, "[PESMA] send_to: bound handle needs explicit host:port\n");
            return -1;
        }
        total = sendto(fd, buff->data, buff->used, 0, NULL, 0);
    }
    else {
        snprintf(port_str, sizeof(port_str), "%u", port);

        memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;

        if((rv = getaddrinfo(host, port_str, &hints, &peerinfo)) != 0) {
            fprintf(stderr, "[PESMA] send_to: getaddrinfo: %s\n", gai_strerror(rv));
            return -1;
        }

        for(p = peerinfo; p != NULL; p = p->ai_next) {
            total = sendto(fd, buff->data, buff->used, 0, p->ai_addr, p->ai_addrlen);
            if(total != -1)
                break;
        }
        freeaddrinfo(peerinfo);
    }

    if(total < 0)
        return total;

    pesma_buffer_clear(handle, 'w');

    return total;
}

ssize_t pesma_udp_recv_from(PHandle* handle, char* out_host, uint16_t* out_port, size_t out_len)
{
    PBuffer* buff;
    struct sockaddr_storage src;
    socklen_t src_len = sizeof(src);
    ssize_t total;

    if(!handle) {
        fprintf(stderr, "[PESMA] recv_from: NULL handle\n");
        return -1;
    }

    if(handle->type != P_TYPE_SOCKET) {
        fprintf(stderr, "[PESMA] recv_from: Attempting i/o on non socket handle\n");
        return -1;
    }

    if(handle->backend.socket.type != P_UDP) {
        fprintf(stderr, "[PESMA] recv_from: Attempting i/o on TCP socket handle\n");
        return -1;
    }


    buff = pesma_internal_get_rbuff(handle);
    pesma_buffer_clear(handle, 'r');

    total = recvfrom(
        handle->backend.socket.fd, buff->data, buff->size, 0, (struct sockaddr*) &src, &src_len);
    if(total < 0)
        return total;

    if(out_host && out_len > 0)
        inet_ntop(AF_INET, &((struct sockaddr_in*) &src)->sin_addr, out_host, out_len);
    if(out_port)
        *out_port = ntohs(((struct sockaddr_in*) &src)->sin_port);

    buff->front = (size_t) total;
    buff->used = (size_t) total;
    return total;
}

/* Socket utils */

int pesma_socket_shutdown(PHandle* handle, int how)
{
    if(!handle || handle->type != P_TYPE_SOCKET) {
        fprintf(stderr, "[PESMA] shutdown: handle isn't a socket\n");
        return -1;
    }
    return shutdown(handle->backend.socket.fd, how);
}

int pesma_socket_set_reuseaddr(PHandle* handle, bool enable)
{
    int optval = enable;
    int ret;

    if(!handle || handle->type != P_TYPE_SOCKET) {
        fprintf(stderr, "[PESMA] set_reuseaddr: handle isn't a socket\n");
        return -1;
    }

    ret = setsockopt(handle->backend.socket.fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));
    if(ret != 0)
        fprintf(stderr, "[PESMA] reuseaddr: set/reset error\n");
    return ret;
}

int pesma_socket_set_keepalive(PHandle* handle, bool enable)
{
    int optval;

    if(!handle || handle->type != P_TYPE_SOCKET) {
        fprintf(stderr, "[PESMA] keepalive: handle isn't a socket\n");
        return -1;
    }

    if(handle->backend.socket.type == P_UDP) {
        fprintf(stderr, "[PESMA] keepalive: Cannot enable KEEPALIVE on UDP socket\n");
        return -1;
    }
    optval = enable;
    return setsockopt(handle->backend.socket.fd, SOL_SOCKET, SO_KEEPALIVE, &optval, sizeof(optval));
}

int pesma_socket_set_nonblock(PHandle* handle, bool enable)
{
    int flags;
    int new_flags;

    if(!handle || handle->type != P_TYPE_SOCKET) {
        fprintf(stderr, "[PESMA] set_nonblock: handle isn't a socket\n");
        return -1;
    }

    flags = fcntl(handle->backend.socket.fd, F_GETFL, 0);
    if(flags == -1)
        return -1;
    new_flags = enable ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
    return fcntl(handle->backend.socket.fd, F_SETFL, new_flags) == -1 ? -1 : 0;
}

int pesma_socket_set_nodelay(PHandle* handle, bool enable)
{
    int optval;

    if(!handle || handle->type != P_TYPE_SOCKET) {
        fprintf(stderr, "[PESMA] set_nodelay: handle isn't a socket\n");
        return -1;
    }

    if(handle->backend.socket.type == P_UDP) {
        fprintf(stderr, "[PESMA] set_nodelay: Cannot enable TCP_NODELAY on UDP socket\n");
        return -1;
    }
    optval = enable;
    return setsockopt(handle->backend.socket.fd, IPPROTO_TCP, TCP_NODELAY, &optval, sizeof(optval));
}

int pesma_socket_get_peer(PHandle* handle, char* ip_str, size_t ip_len, uint16_t* port)
{
    struct sockaddr_in* addr;

    if(!handle || handle->type != P_TYPE_SOCKET) {
        fprintf(stderr, "[PESMA] get_peer: handle isn't a socket\n");
        return -1;
    }

    addr = (struct sockaddr_in*) &handle->backend.socket.addr;
    inet_ntop(AF_INET, &addr->sin_addr, ip_str, ip_len);
    if(port)
        *port = ntohs(addr->sin_port);
    return 0;
}

int pesma_socket_get_local(PHandle* handle, char* ip_str, size_t ip_len, uint16_t* port)
{
    struct sockaddr_storage addr;
    socklen_t addr_len = sizeof(addr);
    struct sockaddr_in* addr_in;

    if(!handle || handle->type != P_TYPE_SOCKET) {
        fprintf(stderr, "[PESMA] get_local: handle isn't a socket\n");
        return -1;
    }

    addr_len = sizeof(addr);
    if(getsockname(handle->backend.socket.fd, (struct sockaddr*) &addr, &addr_len) == -1)
        return -1;

    addr_in = (struct sockaddr_in*) &addr;
    inet_ntop(AF_INET, &addr_in->sin_addr, ip_str, ip_len);
    if(port)
        *port = ntohs(addr_in->sin_port);
    return 0;
}

int pesma_socket_get_error(PHandle* handle)
{
    int err = 0;
    socklen_t len;

    if(!handle || handle->type != P_TYPE_SOCKET) {
        fprintf(stderr, "[PESMA] get_error: handle isn't a socket\n");
        return -1;
    }

    err = 0;
    len = sizeof(err);
    if(getsockopt(handle->backend.socket.fd, SOL_SOCKET, SO_ERROR, &err, &len) == -1)
        return -1;

    return err; /* 0 = no pending error, >0 = pending errno value */
}
