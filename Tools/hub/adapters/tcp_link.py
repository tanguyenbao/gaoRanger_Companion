"""TCP server for the Center (one client at a time) plus the UDP discovery answer. Used as the NodeLink of the fake Node."""
from __future__ import annotations

import socket
import threading
import time

from core.wifi_link_protocol import DISCOVERY_PORT, DISCOVERY_QUERY, discovery_reply


def local_addresses() -> list[str]:
    """IPv4 addresses of this PC (what the Center can reach on the same Wi-Fi/LAN)."""
    try:
        return [address for address in socket.gethostbyname_ex(socket.gethostname())[2] if not address.startswith("127.")]
    except OSError:
        return []


class TcpServerLink:
    def __init__(self, tcp_port: int) -> None:
        self._tcp_port = tcp_port
        self._server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self._server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self._server.bind(("0.0.0.0", tcp_port))
        self._server.listen(1)
        self._server.setblocking(False)
        self._client: socket.socket | None = None
        self._pending_event: str | None = None
        self._stop = threading.Event()
        self._discovery_thread = threading.Thread(target=self._answer_discovery, daemon=True)
        self._discovery_thread.start()

    def poll_connection(self) -> str | None:
        event, self._pending_event = self._pending_event, None
        return event

    def read_available(self) -> bytes:
        if self._client is None:
            try:
                client, address = self._server.accept()
            except BlockingIOError:
                time.sleep(0.05)
                return b""
            client.settimeout(0.1)
            self._client = client
            self._pending_event = f"Center đã kết nối từ {address[0]}"
            return b""
        try:
            data = self._client.recv(256)
        except socket.timeout:
            return b""
        except OSError:
            data = b""
        if not data:
            self._drop_client("Center đã ngắt kết nối")
        return data

    def write(self, data: bytes) -> None:
        if self._client is None:
            return
        try:
            self._client.sendall(data)
        except OSError:
            self._drop_client("Mất kết nối khi gửi")

    def close(self) -> None:
        self._stop.set()
        self._drop_client(None)
        self._server.close()
        self._discovery_thread.join(timeout=1.0)

    def _drop_client(self, event: str | None) -> None:
        if self._client is not None:
            try:
                self._client.close()
            except OSError:
                pass
            self._client = None
        if event:
            self._pending_event = event

    def _answer_discovery(self) -> None:
        udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            udp.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            udp.bind(("0.0.0.0", DISCOVERY_PORT))
            udp.settimeout(0.3)
            while not self._stop.is_set():
                try:
                    data, address = udp.recvfrom(64)
                except socket.timeout:
                    continue
                if data.strip() == DISCOVERY_QUERY:
                    udp.sendto(discovery_reply(self._tcp_port), address)
        except OSError:
            pass
        finally:
            udp.close()
