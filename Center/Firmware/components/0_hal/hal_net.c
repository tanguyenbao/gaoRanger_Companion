#include "hal_net.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>

#include "arpa/inet.h"
#include "lwip/sockets.h"

static struct timeval milliseconds_to_timeval(uint32_t milliseconds)
{
    struct timeval value;
    value.tv_sec = (time_t)(milliseconds / 1000);
    value.tv_usec = (suseconds_t)((milliseconds % 1000) * 1000);
    return value;
}

int hal_net_udp_broadcast_request(uint16_t port, const void *request, size_t request_length,
                                  char *reply, size_t reply_capacity, char *sender_ip, uint32_t timeout_ms)
{
    const int socket_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (socket_fd < 0) {
        return -1;
    }
    const int enable = 1;
    setsockopt(socket_fd, SOL_SOCKET, SO_BROADCAST, &enable, sizeof(enable));
    const struct timeval timeout = milliseconds_to_timeval(timeout_ms);
    setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    struct sockaddr_in destination;
    memset(&destination, 0, sizeof(destination));
    destination.sin_family = AF_INET;
    destination.sin_port = htons(port);
    destination.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    if (sendto(socket_fd, request, request_length, 0, (struct sockaddr *)&destination, sizeof(destination)) < 0) {
        close(socket_fd);
        return -1;
    }

    struct sockaddr_in sender;
    socklen_t sender_length = sizeof(sender);
    const int received = recvfrom(socket_fd, reply, reply_capacity, 0, (struct sockaddr *)&sender, &sender_length);
    int result = 0;
    if (received > 0) {
        inet_ntoa_r(sender.sin_addr, sender_ip, 16);
        result = received;
    } else if (received < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
        result = -1;
    }
    close(socket_fd);
    return result;
}

int hal_net_tcp_connect(const char *ip, uint16_t port, uint32_t timeout_ms)
{
    const int socket_fd = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (socket_fd < 0) {
        return -1;
    }
    struct sockaddr_in destination;
    memset(&destination, 0, sizeof(destination));
    destination.sin_family = AF_INET;
    destination.sin_port = htons(port);
    if (inet_pton(AF_INET, ip, &destination.sin_addr) != 1) {
        close(socket_fd);
        return -1;
    }

    const int flags = fcntl(socket_fd, F_GETFL, 0);
    fcntl(socket_fd, F_SETFL, flags | O_NONBLOCK);
    int status = connect(socket_fd, (struct sockaddr *)&destination, sizeof(destination));
    if (status < 0 && errno == EINPROGRESS) {
        fd_set write_set;
        FD_ZERO(&write_set);
        FD_SET(socket_fd, &write_set);
        struct timeval timeout = milliseconds_to_timeval(timeout_ms);
        if (select(socket_fd + 1, NULL, &write_set, NULL, &timeout) > 0) {
            int socket_error = 0;
            socklen_t error_length = sizeof(socket_error);
            getsockopt(socket_fd, SOL_SOCKET, SO_ERROR, &socket_error, &error_length);
            status = socket_error == 0 ? 0 : -1;
        } else {
            status = -1;
        }
    }
    if (status != 0) {
        close(socket_fd);
        return -1;
    }
    fcntl(socket_fd, F_SETFL, flags);   /* back to blocking, reads use SO_RCVTIMEO */
    const int no_delay = 1;
    setsockopt(socket_fd, IPPROTO_TCP, TCP_NODELAY, &no_delay, sizeof(no_delay));
    return socket_fd;
}

int hal_net_tcp_read(int socket_fd, uint8_t *buffer, size_t capacity, uint32_t timeout_ms)
{
    const struct timeval timeout = milliseconds_to_timeval(timeout_ms);
    setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    const int received = recv(socket_fd, buffer, capacity, 0);
    if (received > 0) {
        return received;
    }
    if (received < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        return 0;
    }
    return -1;   /* 0 bytes = peer closed, other errors = broken */
}

int hal_net_tcp_write(int socket_fd, const uint8_t *data, size_t length)
{
    size_t sent_total = 0;
    while (sent_total < length) {
        const int sent = send(socket_fd, data + sent_total, length - sent_total, 0);
        if (sent < 0) {
            return -1;
        }
        sent_total += (size_t)sent;
    }
    return 0;
}

void hal_net_close(int socket_fd)
{
    close(socket_fd);
}
