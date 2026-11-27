"""Send console commands to the board and read the answer: over its USB Serial/JTAG COM port, or over the Wi-Fi link."""
from __future__ import annotations

import queue
import re
import time
from collections.abc import Callable

from adapters.center_link import find_center, send_command
from adapters.serial_console import SerialConsole, available_ports
from core.models import StreamControl

BAUD_RATE = 115200
DISCOVERY_SECONDS = 2.0
WIFI_ANSWER_TIMEOUT_SECONDS = 20.0   # `audio level 10` alone takes 10 s
PARTIAL_LINE_SECONDS = 0.3      # the prompt `center> ` has no newline: show it after this much silence
ANSI_COLOUR = re.compile(r"\x1b\[[0-9;]*m")


def list_console_ports() -> list[str]:
    return available_ports()


def find_console_boards() -> list[str]:
    """IP addresses of the boards that answered the UDP discovery broadcast."""
    return find_center(DISCOVERY_SECONDS)


def send_wifi_line(host: str, line: str) -> list[str]:
    """Sends one command over the Wi-Fi link and returns the answer lines (the last one starts with ok or error).
    The link knows `gemini ...`, `audio ...` and `wake ...` lines only."""
    if not line.strip():
        raise ValueError("Lệnh rỗng")
    return send_command(host, line.strip(), WIFI_ANSWER_TIMEOUT_SECONDS)


def run_console_session(port_name: str, outgoing: "queue.Queue[str]", on_line: Callable[[str], None],
                        control: StreamControl) -> None:
    """Blocks until `control.stop` is set. Lines put into `outgoing` are sent to the board; every line the board prints
    (colour codes removed) goes to `on_line`. Raises when the port cannot be opened."""
    link = SerialConsole(port_name, BAUD_RATE)
    on_line(f"-- đã mở {port_name} @ {BAUD_RATE}")
    pending = b""
    last_data_time = time.monotonic()
    try:
        while not control.stop.is_set():
            try:
                while True:
                    link.write_line(outgoing.get_nowait())
            except queue.Empty:
                pass
            data = link.read_available()
            if data:
                pending += data
                last_data_time = time.monotonic()
                while b"\n" in pending:
                    raw_line, _, pending = pending.partition(b"\n")
                    on_line(_clean(raw_line))
            elif pending and time.monotonic() - last_data_time > PARTIAL_LINE_SECONDS:
                on_line(_clean(pending))
                pending = b""
    finally:
        link.close()
        on_line(f"-- đã đóng {port_name}")


def _clean(raw_line: bytes) -> str:
    return ANSI_COLOUR.sub("", raw_line.decode("utf-8", errors="replace")).rstrip("\r")
