#pragma once

#include <stddef.h>
#include <stdint.h>

/* BSD-socket wrapper (lwIP): one UDP request/reply, and a TCP client. File descriptors are plain ints, -1 = error. */

/* Broadcasts `request` on the UDP port and waits for one reply. Returns the reply length (0 = timeout, -1 = error).
 * sender_ip receives the dotted address of whoever answered (at least 16 bytes). */
int hal_net_udp_broadcast_request(uint16_t port, const void *request, size_t request_length,
                                  char *reply, size_t reply_capacity, char *sender_ip, uint32_t timeout_ms);

/* Connects to ip:port within timeout_ms. Returns the socket, or -1. */
int hal_net_tcp_connect(const char *ip, uint16_t port, uint32_t timeout_ms);

/* Reads up to capacity bytes, waiting at most timeout_ms. Returns bytes read (>0), 0 on timeout, -1 when the
 * connection is closed or failed. */
int hal_net_tcp_read(int socket_fd, uint8_t *buffer, size_t capacity, uint32_t timeout_ms);

/* Writes all bytes. Returns 0 on success, -1 on error. */
int hal_net_tcp_write(int socket_fd, const uint8_t *data, size_t length);

void hal_net_close(int socket_fd);
