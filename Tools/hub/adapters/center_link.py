"""Network access to the Center board: UDP discovery and the TCP command line (the only place that opens those sockets)."""
from __future__ import annotations

import socket
import time

from core.center_link_protocol import (
    DISCOVERY_PORT,
    DISCOVERY_QUERY,
    TCP_PORT,
    is_final_line,
    parse_discovery_reply,
)

COMMAND_TIMEOUT_SECONDS = 8.0


def find_center(timeout_seconds: float) -> list[str]:
    """Broadcasts the discovery query and returns the IP addresses that answered."""
    found: list[str] = []
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        sock.settimeout(0.3)
        sock.sendto(DISCOVERY_QUERY, ("255.255.255.255", DISCOVERY_PORT))
        deadline = time.monotonic() + timeout_seconds
        while time.monotonic() < deadline:
            try:
                data, address = sock.recvfrom(128)
            except socket.timeout:
                continue
            except OSError:
                break
            if parse_discovery_reply(data) is not None and address[0] not in found:
                found.append(address[0])
    return found


def send_command(host: str, command_line: str, timeout_seconds: float = COMMAND_TIMEOUT_SECONDS) -> list[str]:
    """Sends one command line and returns the answer lines; the last one starts with ok or error."""
    lines: list[str] = []
    with socket.create_connection((host, TCP_PORT), timeout=timeout_seconds) as connection:
        connection.settimeout(timeout_seconds)
        connection.sendall(command_line.encode("utf-8") + b"\n")
        pending = b""
        deadline = time.monotonic() + timeout_seconds
        while time.monotonic() < deadline:
            data = connection.recv(512)
            if not data:
                break
            pending += data
            while b"\n" in pending:
                raw, _, pending = pending.partition(b"\n")
                line = raw.decode("utf-8", errors="replace").strip()
                if line:
                    lines.append(line)
                    if is_final_line(line):
                        return lines
    raise TimeoutError("Board không trả lời hết (không thấy dòng ok/error)")
