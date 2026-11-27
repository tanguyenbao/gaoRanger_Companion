"""Center<->Node wire frame (approved MVP, see .agent/architecture.md).

SOF(0xA5) | LEN | ID | FLAGS | SEQ | PAYLOAD | CRC16
LEN = bytes of ID+FLAGS+SEQ+PAYLOAD. CRC-16/CCITT-FALSE over LEN..PAYLOAD, big-endian. No byte stuffing.

The message kinds below (first payload byte) are a DRAFT used by the simulator; they are not yet in architecture.md.
"""
from __future__ import annotations

from dataclasses import dataclass

SOF = 0xA5
MAX_BODY = 255

FLAG_RESPONSE = 0x01
FLAG_ERROR = 0x02

KIND_HELLO = 0x01
KIND_HELLO_ACK = 0x02
KIND_PING = 0x03
KIND_HELP_REQUEST = 0x04
KIND_HELP_DATA = 0x05
KIND_COMMAND = 0x10
KIND_EVENT = 0x11          # Node -> Center: {kind, utf-8 text}, something the Node did or saw by itself


@dataclass(frozen=True)
class Frame:
    node_id: int
    flags: int
    sequence: int
    payload: bytes


def crc16_ccitt_false(data: bytes) -> int:
    crc = 0xFFFF
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def encode_frame(frame: Frame) -> bytes:
    body_length = 3 + len(frame.payload)
    if body_length > MAX_BODY:
        raise ValueError("Payload quá dài cho một frame")
    core = bytes([body_length, frame.node_id, frame.flags, frame.sequence]) + frame.payload
    return bytes([SOF]) + core + crc16_ccitt_false(core).to_bytes(2, "big")


class FrameDecoder:
    """Feeds raw bytes, returns the complete valid frames; resyncs on SOF after noise or a bad CRC."""

    def __init__(self) -> None:
        self._buffer = bytearray()

    def feed(self, data: bytes) -> list[Frame]:
        self._buffer.extend(data)
        frames: list[Frame] = []
        while True:
            start = self._buffer.find(bytes([SOF]))
            if start < 0:
                self._buffer.clear()
                return frames
            del self._buffer[:start]
            if len(self._buffer) < 2:
                return frames
            body_length = self._buffer[1]
            total = 2 + body_length + 2
            if body_length < 3:
                del self._buffer[0]
                continue
            if len(self._buffer) < total:
                return frames
            core = bytes(self._buffer[1:2 + body_length])
            received_crc = int.from_bytes(self._buffer[2 + body_length:total], "big")
            if crc16_ccitt_false(core) != received_crc:
                del self._buffer[0]
                continue
            frames.append(Frame(core[1], core[2], core[3], core[4:]))
            del self._buffer[:total]
