"""Smart-home simulator: a fake Node on the Center's serial port, plus a local test-command box."""
from __future__ import annotations

import queue
import time
from collections.abc import Callable
from typing import Protocol

from adapters.serial_link import SerialLink, available_ports
from adapters.tcp_link import TcpServerLink, local_addresses
from core.codebook import CodebookCommand, decode_payload, encode_text_command, parse_help, split_batch_text, state_word
from core.frame_codec import (
    FLAG_ERROR,
    FLAG_RESPONSE,
    KIND_COMMAND,
    KIND_EVENT,
    KIND_HELLO,
    KIND_HELLO_ACK,
    KIND_HELP_DATA,
    KIND_HELP_REQUEST,
    KIND_PING,
    Frame,
    FrameDecoder,
    crc16_ccitt_false,
    encode_frame,
)
from core.home_model import HOME_HELP, HomeModel
from core.models import StreamControl
from core.wifi_link_protocol import TCP_PORT

HELLO_INTERVAL_SECONDS = 2.0
HELP_CHUNK_BYTES = 120
EVENT_MAX_BYTES = 200
PROTOCOL_VERSION = 1
FIRMWARE_VERSION = 1


class NodeLink(Protocol):
    def read_available(self) -> bytes: ...
    def write(self, data: bytes) -> None: ...
    def poll_connection(self) -> str | None: ...
    def close(self) -> None: ...


def list_serial_ports() -> list[str]:
    return available_ports()


def list_local_addresses() -> list[str]:
    return local_addresses()


def default_wifi_port() -> int:
    return TCP_PORT


def open_wifi_link(tcp_port: int) -> NodeLink:
    return TcpServerLink(tcp_port)


def open_serial_link(port_name: str, baud_rate: int) -> NodeLink:
    return SerialLink(port_name, baud_rate)


def apply_text_command(home: HomeModel, text: str) -> str:
    """Runs typed commands through the real codebook path (text -> bytes -> decode -> execute).

    Several commands may be typed at once, separated by `;` (or newlines): `LIGHT LIVING ON; FAN LIVING ON; LIGHT BEDROOM`.
    Returns one log line per command."""
    results = []
    for single_text in split_batch_text(text):
        try:
            results.append(_apply_one_text_command(home, single_text))
        except (ValueError, KeyError) as error:
            results.append(f"{single_text.upper()} -> lỗi: {error}")
    if not results:
        raise ValueError("Lệnh rỗng")
    return "\n".join(results)


def _apply_one_text_command(home: HomeModel, text: str) -> str:
    commands = parse_help(HOME_HELP)
    payload = encode_text_command(commands, text)
    command, arguments = decode_payload(commands, payload)
    reply = home.execute(command.name, arguments)
    result = f"{text.upper()} -> {payload.hex(' ')}"
    if command.name == "TEMP":
        result += f" = {int.from_bytes(reply, 'big', signed=True) / 10:.1f} °C"
    elif len(reply) == 1:
        result += f" = {state_word(command.name, reply[0])}"
    return result


def run_fake_node(open_link: Callable[[], NodeLink], link_name: str, node_id: int, home,
                  on_event: Callable[[str], None], on_state: Callable[[dict], None], control: StreamControl,
                  help_text: str = HOME_HELP, events: queue.Queue | None = None) -> None:
    commands = parse_help(help_text)
    help_bytes = help_text.encode("utf-8")
    help_hash = crc16_ccitt_false(help_bytes)
    link = open_link()
    decoder = FrameDecoder()
    sequence = 0
    acked = False
    last_hello = 0.0
    on_event(f"Node giả ID{node_id:02X} chạy trên {link_name}")
    try:
        while not control.stop.is_set():
            connection_event = link.poll_connection()
            if connection_event:
                on_event(connection_event)
                acked = False
                last_hello = 0.0
            if not acked and time.monotonic() - last_hello >= HELLO_INTERVAL_SECONDS:
                hello = (bytes([KIND_HELLO, PROTOCOL_VERSION, FIRMWARE_VERSION])
                         + help_hash.to_bytes(2, "big") + b"\x00\x00\x00\x01")
                link.write(encode_frame(Frame(node_id, 0, sequence, hello)))
                sequence = (sequence + 1) & 0xFF
                last_hello = time.monotonic()
                on_event("Gửi HELLO, chờ Center")
            if events is not None:
                while not events.empty():   # texts the Node reports by itself; before the handshake there is nobody to tell
                    text = events.get_nowait()
                    if acked:
                        payload = bytes([KIND_EVENT]) + text.encode("utf-8")[:EVENT_MAX_BYTES]
                        link.write(encode_frame(Frame(node_id, 0, sequence, payload)))
                        sequence = (sequence + 1) & 0xFF
            for frame in decoder.feed(link.read_available()):
                if frame.node_id != node_id or not frame.payload:
                    continue
                if frame.payload[0] == KIND_HELLO_ACK and not acked:
                    acked = True
                    on_event("Center đã bắt tay (HELLO_ACK)")
                reply = _handle_frame(frame, commands, help_bytes, home, on_event)
                if reply is not None:
                    link.write(encode_frame(reply))
                    on_state(home.snapshot())
    finally:
        link.close()
        on_event("Node giả đã dừng")


def _handle_frame(frame: Frame, commands: list[CodebookCommand], help_bytes: bytes, home,
                  on_event: Callable[[str], None]) -> Frame | None:
    kind = frame.payload[0]
    if kind == KIND_PING:
        return Frame(frame.node_id, FLAG_RESPONSE, frame.sequence, bytes([KIND_PING]))
    if kind == KIND_HELP_REQUEST and len(frame.payload) >= 3:
        offset = int.from_bytes(frame.payload[1:3], "big")
        chunk = help_bytes[offset:offset + HELP_CHUNK_BYTES]
        more = 1 if offset + len(chunk) < len(help_bytes) else 0
        return Frame(frame.node_id, FLAG_RESPONSE, frame.sequence, bytes([KIND_HELP_DATA, more]) + chunk)
    if kind == KIND_COMMAND:
        try:
            command, arguments = decode_payload(commands, frame.payload[1:])
            data = home.execute(command.name, arguments)
        except ValueError as error:
            on_event(f"Lệnh lỗi: {error}")
            return Frame(frame.node_id, FLAG_RESPONSE | FLAG_ERROR, frame.sequence, bytes([KIND_COMMAND]))
        on_event(f"Nhận lệnh {command.name} {' '.join(arguments)}".rstrip())
        return Frame(frame.node_id, FLAG_RESPONSE, frame.sequence, bytes([KIND_COMMAND, command.index]) + data)
    return None
