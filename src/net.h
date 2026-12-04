#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <netinet/in.h>

typedef struct {
    int fd;
} UdpSocket;

bool net_open_server(UdpSocket* sock, uint16_t port);
bool net_open_client(UdpSocket* sock);
void net_close(UdpSocket* sock);

bool net_resolve_addr(const char* ip, uint16_t port, struct sockaddr_in* out_addr);
int net_send_to(UdpSocket* sock, const void* data, size_t len, const struct sockaddr_in* addr);
int net_recv_from(UdpSocket* sock, void* buf, size_t max_len, struct sockaddr_in* out_from);

