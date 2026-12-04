#include "net.h"
#include <string.h>

#ifdef _WIN32
    static bool wsa_initialized = false;
    static void ensure_wsa(void) {
        if (!wsa_initialized) {
            WSADATA wsa;
            WSAStartup(MAKEWORD(2, 2), &wsa);
            wsa_initialized = true;
        }
    }
    static bool set_nonblocking(SocketHandle fd) {
        u_long mode = 1;
        return ioctlsocket(fd, FIONBIO, &mode) == 0;
    }
#else
    #include <unistd.h>
    #include <fcntl.h>
    #include <arpa/inet.h>
    #include <sys/socket.h>
    static void ensure_wsa(void) {}
    static bool set_nonblocking(SocketHandle fd) {
        int flags = fcntl(fd, F_GETFL, 0);
        if (flags < 0) return false;
        return fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
    }
#endif

bool net_open_server(UdpSocket* sock, uint16_t port) {
    ensure_wsa();
    sock->fd = socket(AF_INET, SOCK_DGRAM, 0);
#ifdef _WIN32
    if (sock->fd == INVALID_SOCKET) return false;
#else
    if (sock->fd < 0) return false;
#endif

    int opt = 1;
    setsockopt(sock->fd, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(sock->fd, (struct sockaddr*)&addr, sizeof(addr)) != 0) {
        net_close(sock);
        return false;
    }
    return set_nonblocking(sock->fd);
}

bool net_open_client(UdpSocket* sock) {
    ensure_wsa();
    sock->fd = socket(AF_INET, SOCK_DGRAM, 0);
#ifdef _WIN32
    if (sock->fd == INVALID_SOCKET) return false;
#else
    if (sock->fd < 0) return false;
#endif
    return set_nonblocking(sock->fd);
}

void net_close(UdpSocket* sock) {
#ifdef _WIN32
    if (sock->fd != INVALID_SOCKET) {
        closesocket(sock->fd);
        sock->fd = INVALID_SOCKET;
    }
#else
    if (sock->fd >= 0) {
        close(sock->fd);
        sock->fd = -1;
    }
#endif
}

bool net_resolve_addr(const char* ip, uint16_t port, struct sockaddr_in* out_addr) {
    ensure_wsa();
    memset(out_addr, 0, sizeof(*out_addr));
    out_addr->sin_family = AF_INET;
    out_addr->sin_port = htons(port);
    return inet_pton(AF_INET, ip, &out_addr->sin_addr) == 1;
}

int net_send_to(UdpSocket* sock, const void* data, size_t len, const struct sockaddr_in* addr) {
    return (int)sendto(sock->fd, (const char*)data, (int)len, 0, (const struct sockaddr*)addr, sizeof(*addr));
}

int net_recv_from(UdpSocket* sock, void* buf, size_t max_len, struct sockaddr_in* out_from) {
#ifdef _WIN32
    int from_len = sizeof(*out_from);
#else
    socklen_t from_len = sizeof(*out_from);
#endif
    return (int)recvfrom(sock->fd, (char*)buf, (int)max_len, 0, (struct sockaddr*)out_from, &from_len);
}

