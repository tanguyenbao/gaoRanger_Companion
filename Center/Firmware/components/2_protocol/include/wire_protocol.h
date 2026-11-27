#pragma once

/* Center<->Node wire constants. DRAFT message kinds (first payload byte), the same values as the PC simulator
 * (Tools/hub/core/frame_codec.py). Not final until written into .agent/architecture.md. */

#define WIRE_KIND_HELLO          0x01   /* Node -> Center: {kind, proto, fw, help_hash(2, BE), node_nonce(4)} */
#define WIRE_KIND_HELLO_ACK      0x02   /* Center -> Node: {kind, center_nonce(4)} */
#define WIRE_KIND_PING           0x03
#define WIRE_KIND_HELP_REQUEST   0x04   /* Center -> Node: {kind, offset(2, BE)} */
#define WIRE_KIND_HELP_DATA      0x05   /* Node -> Center: {kind, more(1), chunk...} */
#define WIRE_KIND_COMMAND        0x10   /* Center -> Node: {kind, command id, args...}; reply: {kind, command id, data...} */
#define WIRE_KIND_EVENT          0x11   /* Node -> Center: {kind, utf-8 text}; the Node reports something that happened on its own */

#define WIRE_FLAG_RESPONSE       0x01
#define WIRE_FLAG_ERROR          0x02

#define WIRE_HELLO_PAYLOAD_LENGTH 9
