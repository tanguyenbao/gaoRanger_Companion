#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Frame: SOF(0xA5) | LEN | ID | FLAGS | SEQ | PAYLOAD | CRC16.
 * LEN = bytes of ID+FLAGS+SEQ+PAYLOAD. CRC-16/CCITT-FALSE over LEN..PAYLOAD, big-endian. No byte stuffing. */

#define FRAME_SOF                0xA5
#define FRAME_MAX_PAYLOAD        252
#define FRAME_MAX_TOTAL          259   /* SOF + LEN + 255 body bytes + CRC16 */

typedef struct {
    uint8_t node_id;
    uint8_t flags;
    uint8_t sequence;
    uint8_t payload[FRAME_MAX_PAYLOAD];
    size_t payload_length;
} frame_t;

typedef struct {
    uint8_t buffer[FRAME_MAX_TOTAL];
    size_t fill;
} frame_decoder_t;

/* CRC-16/CCITT-FALSE (init 0xFFFF, poly 0x1021). crc16("123456789") == 0x29B1. */
uint16_t frame_crc16(const uint8_t *data, size_t length);

/* Writes the frame to out. Returns the number of bytes written, 0 when the payload is too long or out is too small. */
size_t frame_encode(const frame_t *frame, uint8_t *out, size_t out_capacity);

void frame_decoder_reset(frame_decoder_t *decoder);

/* Feeds one received byte. Returns true when a complete frame with a valid CRC is stored in *frame.
 * Noise and bad frames are skipped; the decoder resynchronises on the next SOF. */
bool frame_decoder_feed_byte(frame_decoder_t *decoder, uint8_t byte, frame_t *frame);
