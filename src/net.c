#include "net.h"
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <arpa/inet.h>
#include <sys/socket.h>

static bool set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return false;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

bool net_open_server(UdpSocket* sock, uint16_t port) {
    sock->fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock->fd < 0) return false;

    int opt = 1;
    setsockopt(sock->fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(sock->fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(sock->fd);
        return false;
    }
    return set_nonblocking(sock->fd);
}

bool net_open_client(UdpSocket* sock) {
    sock->fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock->fd < 0) return false;
    return set_nonblocking(sock->fd);
}

void net_close(UdpSocket* sock) {
    if (sock->fd >= 0) {
        close(sock->fd);
        sock->fd = -1;
    }
}

bool net_resolve_addr(const char* ip, uint16_t port, struct sockaddr_in* out_addr) {
    memset(out_addr, 0, sizeof(*out_addr));
    out_addr->sin_family = AF_INET;
    out_addr->sin_port = htons(port);
    return inet_pton(AF_INET, ip, &out_addr->sin_addr) == 1;
}

int net_send_to(UdpSocket* sock, const void* data, size_t len, const struct sockaddr_in* addr) {
    return (int)sendto(sock->fd, data, len, 0, (const struct sockaddr*)addr, sizeof(*addr));
}

int net_recv_from(UdpSocket* sock, void* buf, size_t max_len, struct sockaddr_in* out_from) {
    socklen_t from_len = sizeof(*out_from);
    return (int)recvfrom(sock->fd, buf, max_len, 0, (struct sockaddr*)out_from, &from_len);
}

