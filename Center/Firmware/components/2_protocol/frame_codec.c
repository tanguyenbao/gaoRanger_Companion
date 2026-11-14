#include "frame_codec.h"

#include <string.h>

uint16_t frame_crc16(const uint8_t *data, size_t length)
{
    uint16_t crc = 0xFFFF;
    for (size_t index = 0; index < length; index++) {
        crc ^= (uint16_t)((uint16_t)data[index] << 8);
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

size_t frame_encode(const frame_t *frame, uint8_t *out, size_t out_capacity)
{
    if (frame->payload_length > FRAME_MAX_PAYLOAD) {
        return 0;
    }
    const size_t body_length = 3 + frame->payload_length;   /* ID + FLAGS + SEQ + payload */
    const size_t total_length = body_length + 4;            /* SOF + LEN + body + CRC16 */
    if (out_capacity < total_length) {
        return 0;
    }
    out[0] = FRAME_SOF;
    out[1] = (uint8_t)body_length;
    out[2] = frame->node_id;
    out[3] = frame->flags;
    out[4] = frame->sequence;
    memcpy(&out[5], frame->payload, frame->payload_length);
    const uint16_t crc = frame_crc16(&out[1], 1 + body_length);
    out[2 + body_length] = (uint8_t)(crc >> 8);
    out[3 + body_length] = (uint8_t)(crc & 0xFF);
    return total_length;
}

void frame_decoder_reset(frame_decoder_t *decoder)
{
    decoder->fill = 0;
}

static void drop_first_byte(frame_decoder_t *decoder)
{
    memmove(decoder->buffer, decoder->buffer + 1, decoder->fill - 1);
    decoder->fill--;
}

bool frame_decoder_feed_byte(frame_decoder_t *decoder, uint8_t byte, frame_t *frame)
{
    if (decoder->fill < sizeof(decoder->buffer)) {
        decoder->buffer[decoder->fill++] = byte;
    }
    for (;;) {
        size_t start = 0;
        while (start < decoder->fill && decoder->buffer[start] != FRAME_SOF) {
            start++;
        }
        if (start > 0) {
            memmove(decoder->buffer, decoder->buffer + start, decoder->fill - start);
            decoder->fill -= start;
        }
        if (decoder->fill < 2) {
            return false;
        }
        const size_t body_length = decoder->buffer[1];
        if (body_length < 3) {
            drop_first_byte(decoder);
            continue;
        }
        const size_t total_length = body_length + 4;
        if (decoder->fill < total_length) {
            return false;
        }
        const uint16_t received_crc = (uint16_t)(((uint16_t)decoder->buffer[2 + body_length] << 8) |
                                                  decoder->buffer[3 + body_length]);
        if (frame_crc16(&decoder->buffer[1], 1 + body_length) != received_crc) {
            drop_first_byte(decoder);
            continue;
        }
        frame->node_id = decoder->buffer[2];
        frame->flags = decoder->buffer[3];
        frame->sequence = decoder->buffer[4];
        frame->payload_length = body_length - 3;
        memcpy(frame->payload, &decoder->buffer[5], frame->payload_length);
        memmove(decoder->buffer, decoder->buffer + total_length, decoder->fill - total_length);
        decoder->fill -= total_length;
        return true;
    }
}
