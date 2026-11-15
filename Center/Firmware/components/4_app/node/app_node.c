#include "app_node.h"

#include <stdio.h>
#include <string.h>

#include "esp_console.h"
#include "home_link_service.h"

#define COMMAND_TIMEOUT_MS   2000
#define LAST_NODE_ID         4

static void print_reply(const home_link_reply_t *reply)
{
    printf("%s", reply->is_error ? "node error" : "ok");
    if (reply->data_length > 0) {
        printf(" data=");
        for (size_t index = 0; index < reply->data_length; index++) {
            printf("%02X%s", reply->data[index], index + 1 < reply->data_length ? " " : "");
        }
        if (reply->data_length == 1) {   /* a state: 1 = on / locked / open */
            printf(" (state %u)", reply->data[0]);
        } else if (reply->data_length == 2) {   /* sensor values are int16 big-endian */
            printf(" (int16 %d)", (int16_t)(((uint16_t)reply->data[0] << 8) | reply->data[1]));
        }
    }
    printf("\n");
}

static int node_command(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "status") == 0) {
        char status[96];
        home_link_service_get_status_text(status, sizeof(status));
        printf("node: %s\n", status);
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "help") == 0) {
        char help[HOME_LINK_HELP_MAX + 1];
        if (!home_link_service_copy_help(help, sizeof(help))) {
            printf("node: no help cached yet (link not ready)\n");
            return 1;
        }
        printf("%s", help);
        return 0;
    }
    printf("usage: node status | node help\n");
    return 1;
}

/* One handler for ID01..ID04: argv[0] is the command name, e.g. "ID02". Everything after it is the text command. */
static int node_id_command(int argc, char **argv)
{
    unsigned int node_id = 0;
    if (sscanf(argv[0], "ID%2x", &node_id) != 1) {
        return 1;
    }
    if (argc < 2) {
        printf("usage: %s <command> [arguments]   (see `node help`)\n", argv[0]);
        return 1;
    }
    char line[200] = "";
    for (int position = 1; position < argc; position++) {
        strlcat(line, argv[position], sizeof(line));
        if (position + 1 < argc) {
            strlcat(line, " ", sizeof(line));
        }
    }
    if (strchr(line, ';') != NULL) {   /* several commands: LIGHT LIVING ON ; FAN LIVING ON */
        char summary[512];
        const esp_err_t status = home_link_service_run_batch((uint8_t)node_id, line, summary, sizeof(summary), COMMAND_TIMEOUT_MS);
        printf("%s", summary);
        return status == ESP_OK ? 0 : 1;
    }
    home_link_reply_t reply;
    const esp_err_t result = home_link_service_send_command((uint8_t)node_id, line, &reply, COMMAND_TIMEOUT_MS);
    if (result != ESP_OK) {
        printf("%s: %s\n", argv[0], reply.message[0] ? reply.message : esp_err_to_name(result));
        return 1;
    }
    print_reply(&reply);
    return reply.is_error ? 1 : 0;
}

esp_err_t app_node_register(void)
{
    const esp_console_cmd_t status_command = {
        .command = "node",
        .help = "Node link: status | help (the cached Node help text = the codebook)",
        .hint = NULL,
        .func = node_command,
    };
    esp_err_t result = esp_console_cmd_register(&status_command);
    if (result != ESP_OK) {
        return result;
    }
    static const char *const names[LAST_NODE_ID] = {"ID01", "ID02", "ID03", "ID04"};
    for (int index = 0; index < LAST_NODE_ID; index++) {
        const esp_console_cmd_t id_command = {
            .command = names[index],
            .help = "Send text command(s) to that Node, e.g. ID02 LIGHT BEDROOM ON ; FAN LIVING ON",
            .hint = NULL,
            .func = node_id_command,
        };
        result = esp_console_cmd_register(&id_command);
        if (result != ESP_OK) {
            return result;
        }
    }
    return ESP_OK;
}
