#include "net.h"
#include <string.h>
#include <stdio.h>

#ifdef __EMSCRIPTEN__
#include <emscripten/websocket.h>
#include <emscripten/emscripten.h>

#define WS_QUEUE_SIZE 16
#define WS_MAX_PKT_SIZE 16384

typedef struct {
    uint8_t data[WS_MAX_PKT_SIZE];
    int len;
} WsPacket;

static EMSCRIPTEN_WEBSOCKET_T g_ws = 0;
static bool g_ws_open = false;
static WsPacket g_ws_queue[WS_QUEUE_SIZE];
static int g_ws_head = 0;
static int g_ws_tail = 0;

static EM_BOOL on_ws_open(int eventType, const EmscriptenWebSocketOpenEvent* e, void* userData) {
    (void)eventType;
    (void)e;
    (void)userData;
    g_ws_open = true;
    printf("[WEB] WebSocket connected!\n");
    return EM_TRUE;
}

static EM_BOOL on_ws_close(int eventType, const EmscriptenWebSocketCloseEvent* e, void* userData) {
    (void)eventType;
    (void)e;
    (void)userData;
    g_ws_open = false;
    return EM_TRUE;
}

static EM_BOOL on_ws_message(int eventType, const EmscriptenWebSocketMessageEvent* e, void* userData) {
    (void)eventType;
    (void)userData;
    if (!e->isText && e->numBytes > 0 && e->numBytes <= WS_MAX_PKT_SIZE) {
        int next = (g_ws_head + 1) % WS_QUEUE_SIZE;
        if (next != g_ws_tail) {
            memcpy(g_ws_queue[g_ws_head].data, e->data, (size_t)e->numBytes);
            g_ws_queue[g_ws_head].len = (int)e->numBytes;
            g_ws_head = next;
        }
    }
    return EM_TRUE;
}

bool net_open_server(UdpSocket* sock, uint16_t port) {
    (void)sock;
    (void)port;
    return false;
}

bool net_open_client(UdpSocket* sock) {
    sock->fd = 1;
    sock->ws_listen_fd = -1;
    g_ws_head = g_ws_tail = 0;
    g_ws_open = false;

    char url[256];
    char* host = (char*)EM_ASM_PTR({
        var h = window.location.hostname || "127.0.0.1";
        var len = lengthBytesUTF8(h) + 1;
        var ptr = _malloc(len);
        stringToUTF8(h, ptr, len);
        return ptr;
    });
    snprintf(url, sizeof(url), "ws://%s:8080", host);
    free(host);

    EmscriptenWebSocketCreateAttributes attr;
    emscripten_websocket_init_create_attributes(&attr);
    attr.url = url;
    attr.protocols = "binary";

    g_ws = emscripten_websocket_new(&attr);
    if (g_ws <= 0) return false;

    emscripten_websocket_set_onopen_callback(g_ws, NULL, on_ws_open);
    emscripten_websocket_set_onclose_callback(g_ws, NULL, on_ws_close);
    emscripten_websocket_set_onmessage_callback(g_ws, NULL, on_ws_message);
    return true;
}

void net_close(UdpSocket* sock) {
    (void)sock;
    if (g_ws > 0) {
        emscripten_websocket_close(g_ws, 1000, "bye");
        emscripten_websocket_delete(g_ws);
        g_ws = 0;
    }
}

bool net_resolve_addr(const char* ip, uint16_t port, struct sockaddr_in* out_addr) {
    (void)ip;
    (void)port;
    memset(out_addr, 0, sizeof(*out_addr));
    return true;
}

int net_send_to(UdpSocket* sock, const void* data, size_t len, const struct sockaddr_in* addr) {
    (void)sock;
    (void)addr;
    if (!g_ws_open || g_ws <= 0) return -1;
    emscripten_websocket_send_binary(g_ws, (void*)data, (uint32_t)len);
    return (int)len;
}

int net_recv_from(UdpSocket* sock, void* buf, size_t max_len, struct sockaddr_in* out_from) {
    (void)sock;
    (void)out_from;
    if (g_ws_tail == g_ws_head) return -1;
    int len = g_ws_queue[g_ws_tail].len;
    if ((size_t)len > max_len) len = (int)max_len;
    memcpy(buf, g_ws_queue[g_ws_tail].data, (size_t)len);
    g_ws_tail = (g_ws_tail + 1) % WS_QUEUE_SIZE;
    return len;
}

#else // ==================== NATIVE (LINUX + WEBSOCKET SERVER / WINDOWS) ====================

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
#include <netinet/tcp.h>
static void ensure_wsa(void) {}
static bool set_nonblocking(SocketHandle fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    return (flags >= 0) && (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0);
}

// Компактный SHA-1 + Base64 для WebSocket-рукопожатия на сервере
static void sha1_digest(const uint8_t* data, size_t len, uint8_t out[20]) {
    uint32_t h0 = 0x67452301, h1 = 0xEFCDAB89, h2 = 0x98BADCFE, h3 = 0x10325476, h4 = 0xC3D2E1F0;
    size_t new_len = ((len + 8) / 64 + 1) * 64;
    uint8_t msg[512] = {0};
    if (new_len > sizeof(msg)) return;
    memcpy(msg, data, len);
    msg[len] = 0x80;
    uint64_t bits = (uint64_t)len * 8;
    for (int i = 0; i < 8; i++)
        msg[new_len - 1 - i] = (uint8_t)(bits >> (i * 8));

    for (size_t offset = 0; offset < new_len; offset += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++)
            w[i] = ((uint32_t)msg[offset + i * 4] << 24) | ((uint32_t)msg[offset + i * 4 + 1] << 16) |
                   ((uint32_t)msg[offset + i * 4 + 2] << 8) | (uint32_t)msg[offset + i * 4 + 3];
        for (int i = 16; i < 80; i++) {
            uint32_t v = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
            w[i] = (v << 1) | (v >> 31);
        }
        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDC;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6;
            }
            uint32_t temp = ((a << 5) | (a >> 27)) + f + e + k + w[i];
            e = d;
            d = c;
            c = (b << 30) | (b >> 2);
            b = a;
            a = temp;
        }
        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
        h4 += e;
    }
    uint32_t hs[5] = {h0, h1, h2, h3, h4};
    for (int i = 0; i < 5; i++)
        for (int j = 0; j < 4; j++)
            out[i * 4 + j] = (uint8_t)(hs[i] >> ((3 - j) * 8));
}

static void base64_encode20(const uint8_t in[20], char out[32]) {
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int j = 0;
    for (int i = 0; i < 20; i += 3) {
        uint32_t v =
            ((uint32_t)in[i] << 16) | ((i + 1 < 20 ? in[i + 1] : 0) << 8) | (i + 2 < 20 ? in[i + 2] : 0);
        out[j++] = tbl[(v >> 18) & 0x3F];
        out[j++] = tbl[(v >> 12) & 0x3F];
        out[j++] = (i + 1 < 20) ? tbl[(v >> 6) & 0x3F] : '=';
        out[j++] = (i + 2 < 20) ? tbl[v & 0x3F] : '=';
    }
    out[j] = '\0';
}

#define MAX_WS_CLIENTS 8
typedef struct {
    int fd;
    bool handshake_done;
    uint8_t rx[16384];
    size_t rx_len;
} WsServerPeer;
static WsServerPeer g_ws_peers[MAX_WS_CLIENTS];
#endif
bool net_open_server(UdpSocket* sock, uint16_t port) {
    ensure_wsa();
    sock->ws_listen_fd = -1;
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
    if (!set_nonblocking(sock->fd)) return false;

#ifndef _WIN32
    // Открываем также TCP-порт 8080 для прямого подключения браузера по WebSocket
    memset(g_ws_peers, 0, sizeof(g_ws_peers));
    for (int i = 0; i < MAX_WS_CLIENTS; i++)
        g_ws_peers[i].fd = -1;

    sock->ws_listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock->ws_listen_fd >= 0) {
        setsockopt(sock->ws_listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
        struct sockaddr_in ws_addr = {0};
        ws_addr.sin_family = AF_INET;
        ws_addr.sin_addr.s_addr = INADDR_ANY;
        ws_addr.sin_port = htons(8080);
        if (bind(sock->ws_listen_fd, (struct sockaddr*)&ws_addr, sizeof(ws_addr)) == 0 &&
            listen(sock->ws_listen_fd, 4) == 0) {
            set_nonblocking(sock->ws_listen_fd);
            printf("[SERVER] WebSocket listener active on TCP 0.0.0.0:8080\n");
        } else {
            close(sock->ws_listen_fd);
            sock->ws_listen_fd = -1;
        }
    }
#endif
    return true;
}

bool net_open_client(UdpSocket* sock) {
    ensure_wsa();
    sock->ws_listen_fd = -1;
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
    if (sock->ws_listen_fd >= 0) {
        close(sock->ws_listen_fd);
        sock->ws_listen_fd = -1;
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
#ifndef _WIN32
    // Если адрес имеет виртуальный маркер WebSocket (127.254.0.X), шлем через WebSocket-фрейм
    uint32_t ip_host = ntohl(addr->sin_addr.s_addr);
    if ((ip_host & 0xFFFFFF00u) == 0x7FFE0000u) {
        int idx = (int)(ip_host & 0xFFu);
        if (idx >= 0 && idx < MAX_WS_CLIENTS && g_ws_peers[idx].fd >= 0 && g_ws_peers[idx].handshake_done) {
            uint8_t hdr[4];
            size_t hdr_len = 0;
            hdr[0] = 0x82; // FIN + Binary frame
            if (len <= 125) {
                hdr[1] = (uint8_t)len;
                hdr_len = 2;
            } else {
                hdr[1] = 126;
                hdr[2] = (uint8_t)((len >> 8) & 0xFF);
                hdr[3] = (uint8_t)(len & 0xFF);
                hdr_len = 4;
            }
            send(g_ws_peers[idx].fd, hdr, hdr_len, MSG_NOSIGNAL);
            return (int)send(g_ws_peers[idx].fd, data, len, MSG_NOSIGNAL);
        }
        return -1;
    }
#endif
    return (int)sendto(sock->fd, (const char*)data, (int)len, 0, (const struct sockaddr*)addr, sizeof(*addr));
}

int net_recv_from(UdpSocket* sock, void* buf, size_t max_len, struct sockaddr_in* out_from) {
#ifdef _WIN32
    int from_len = sizeof(*out_from);
    return (int)recvfrom(sock->fd, (char*)buf, (int)max_len, 0, (struct sockaddr*)out_from, &from_len);
#else
    socklen_t from_len = sizeof(*out_from);
    int udp_bytes = (int)recvfrom(sock->fd, buf, max_len, 0, (struct sockaddr*)out_from, &from_len);
    if (udp_bytes > 0) return udp_bytes;

    if (sock->ws_listen_fd < 0) return -1;

    // 1. Принимаем новые TCP-подключения на порт 8080
    int new_fd = accept(sock->ws_listen_fd, NULL, NULL);
    if (new_fd >= 0) {
        set_nonblocking(new_fd);
        int nodelay = 1;
        setsockopt(new_fd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));
        bool placed = false;
        for (int i = 0; i < MAX_WS_CLIENTS; i++) {
            if (g_ws_peers[i].fd < 0) {
                g_ws_peers[i] = (WsServerPeer){.fd = new_fd, .handshake_done = false, .rx_len = 0};
                placed = true;
                break;
            }
        }
        if (!placed) close(new_fd);
    }

    // 2. Обрабатываем рукопожатия и входящие WebSocket-фреймы от браузеров
    for (int i = 0; i < MAX_WS_CLIENTS; i++) {
        WsServerPeer* p = &g_ws_peers[i];
        if (p->fd < 0) continue;

        int r = (int)recv(p->fd, p->rx + p->rx_len, sizeof(p->rx) - p->rx_len - 1, 0);
        if (r == 0) {
            close(p->fd);
            p->fd = -1;
            continue;
        }
        if (r > 0) p->rx_len += (size_t)r;
        if (p->rx_len == 0) continue;

        if (!p->handshake_done) {
            p->rx[p->rx_len] = '\0';
            char* end_hdr = strstr((char*)p->rx, "\r\n\r\n");
            if (!end_hdr) continue;

            char* key_hdr = strstr((char*)p->rx, "Sec-WebSocket-Key:");
            if (!key_hdr) {
                close(p->fd);
                p->fd = -1;
                continue;
            }
            key_hdr += 18;
            while (*key_hdr == ' ')
                key_hdr++;
            char* key_end = strstr(key_hdr, "\r\n");
            if (!key_end) {
                close(p->fd);
                p->fd = -1;
                continue;
            }

            char concat[128] = {0};
            size_t klen = (size_t)(key_end - key_hdr);
            if (klen > 64) {
                close(p->fd);
                p->fd = -1;
                continue;
            }
            memcpy(concat, key_hdr, klen);
            strcat(concat, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");

            uint8_t digest[20];
            char accept_b64[32];
            sha1_digest((uint8_t*)concat, strlen(concat), digest);
            base64_encode20(digest, accept_b64);

            char resp[256];
            int resp_len = snprintf(resp, sizeof(resp),
                                    "HTTP/1.1 101 Switching Protocols\r\n"
                                    "Upgrade: websocket\r\n"
                                    "Connection: Upgrade\r\n"
                                    "Sec-WebSocket-Accept: %s\r\n\r\n",
                                    accept_b64);
            send(p->fd, resp, (size_t)resp_len, MSG_NOSIGNAL);

            p->handshake_done = true;
            size_t consumed = (size_t)((end_hdr + 4) - (char*)p->rx);
            memmove(p->rx, p->rx + consumed, p->rx_len - consumed);
            p->rx_len -= consumed;
        }

        if (p->handshake_done && p->rx_len >= 2) {
            uint8_t opcode = p->rx[0] & 0x0F;
            bool masked = (p->rx[1] & 0x80) != 0;
            uint64_t plen = p->rx[1] & 0x7F;
            size_t pos = 2;

            if (plen == 126) {
                if (p->rx_len < 4) continue;
                plen = ((uint64_t)p->rx[2] << 8) | p->rx[3];
                pos = 4;
            } else if (plen == 127) {
                close(p->fd);
                p->fd = -1;
                continue;
            }

            size_t total_frame = pos + (masked ? 4 : 0) + (size_t)plen;
            if (p->rx_len < total_frame) continue;

            if (opcode == 8) { // Close frame
                close(p->fd);
                p->fd = -1;
                continue;
            }

            uint8_t mask[4] = {0};
            if (masked) {
                memcpy(mask, p->rx + pos, 4);
                pos += 4;
            }

            size_t copy_len = ((size_t)plen < max_len) ? (size_t)plen : max_len;
            uint8_t* dst = (uint8_t*)buf;
            for (size_t k = 0; k < copy_len; k++) {
                dst[k] = masked ? (p->rx[pos + k] ^ mask[k % 4]) : p->rx[pos + k];
            }

            memmove(p->rx, p->rx + total_frame, p->rx_len - total_frame);
            p->rx_len -= total_frame;

            if (opcode == 2 && copy_len > 0) {
                memset(out_from, 0, sizeof(*out_from));
                out_from->sin_family = AF_INET;
                out_from->sin_addr.s_addr = htonl(0x7FFE0000u | (uint32_t)i);
                out_from->sin_port = htons((uint16_t)(9000 + i));
                return (int)copy_len;
            }
        }
    }
    return -1;
#endif
}

#endif
