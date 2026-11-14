#include "config_link_service.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

#define LINK_TASK_STACK       4096
#define LINK_TASK_PRIORITY    3
#define RETRY_DELAY_MS        2000
#define RECEIVE_TIMEOUT_MS    200
#define IDLE_DROP_MS          120000   /* a client that sends nothing for two minutes is dropped */

static const char *TAG = "config_link";

static config_link_handler_t command_handler;

static void write_to_client(void *context, const char *line)
{
    const int client = *(const int *)context;
    send(client, line, strlen(line), 0);
    send(client, "\n", 1, 0);
}

static int open_listening_socket(void)
{
    const int server = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (server < 0) {
        return -1;
    }
    const int enable = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable));
    struct sockaddr_in address = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_port = htons(CONFIG_LINK_TCP_PORT),
    };
    if (bind(server, (struct sockaddr *)&address, sizeof(address)) != 0 || listen(server, 1) != 0) {
        close(server);
        return -1;
    }
    return server;
}

/* Reads command lines until the client goes away; answers each through the handler. */
static void serve_client(int client)
{
    const struct timeval timeout = { .tv_sec = 0, .tv_usec = RECEIVE_TIMEOUT_MS * 1000 };
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    char line[CONFIG_LINK_LINE_MAX];
    size_t length = 0;
    uint32_t idle_ms = 0;
    for (;;) {
        char buffer[64];
        const int received = recv(client, buffer, sizeof(buffer), 0);
        if (received == 0) {
            return;
        }
        if (received < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                return;
            }
            idle_ms += RECEIVE_TIMEOUT_MS;
            if (idle_ms >= IDLE_DROP_MS) {
                return;
            }
            continue;
        }
        idle_ms = 0;
        for (int index = 0; index < received; index++) {
            const char character = buffer[index];
            if (character == '\r') {
                continue;
            }
            if (character == '\n') {
                line[length] = '\0';
                length = 0;
                if (line[0] != '\0') {
                    int client_copy = client;
                    command_handler(line, write_to_client, &client_copy);
                }
            } else if (length < sizeof(line) - 1) {
                line[length++] = character;
            }
        }
    }
}

static void tcp_task(void *parameter)
{
    (void)parameter;
    for (;;) {
        const int server = open_listening_socket();
        if (server < 0) {
            vTaskDelay(pdMS_TO_TICKS(RETRY_DELAY_MS));   /* no network stack up yet: try again */
            continue;
        }
        ESP_LOGI(TAG, "config link listening on TCP %d", CONFIG_LINK_TCP_PORT);
        for (;;) {
            const int client = accept(server, NULL, NULL);
            if (client < 0) {
                break;
            }
            serve_client(client);
            close(client);
        }
        close(server);
    }
}

static void discovery_task(void *parameter)
{
    (void)parameter;
    for (;;) {
        const int udp_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
        struct sockaddr_in address = {
            .sin_family = AF_INET,
            .sin_addr.s_addr = htonl(INADDR_ANY),
            .sin_port = htons(CONFIG_LINK_DISCOVERY_PORT),
        };
        if (udp_socket < 0 || bind(udp_socket, (struct sockaddr *)&address, sizeof(address)) != 0) {
            if (udp_socket >= 0) {
                close(udp_socket);
            }
            vTaskDelay(pdMS_TO_TICKS(RETRY_DELAY_MS));
            continue;
        }
        for (;;) {
            char query[32];
            struct sockaddr_in sender;
            socklen_t sender_length = sizeof(sender);
            const int received = recvfrom(udp_socket, query, sizeof(query) - 1, 0, (struct sockaddr *)&sender, &sender_length);
            if (received < 0) {
                break;
            }
            query[received] = '\0';
            if (strcmp(query, "GAORANGER-CENTER?") == 0) {
                char reply[48];
                const int reply_length = snprintf(reply, sizeof(reply), "GAORANGER-CENTER tcp=%d", CONFIG_LINK_TCP_PORT);
                sendto(udp_socket, reply, reply_length, 0, (struct sockaddr *)&sender, sender_length);
            }
        }
        close(udp_socket);
    }
}

esp_err_t config_link_service_start(config_link_handler_t handler)
{
    if (handler == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    command_handler = handler;
    if (xTaskCreate(tcp_task, "config_tcp", LINK_TASK_STACK, NULL, LINK_TASK_PRIORITY, NULL) != pdPASS ||
        xTaskCreate(discovery_task, "config_udp", LINK_TASK_STACK, NULL, LINK_TASK_PRIORITY, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
