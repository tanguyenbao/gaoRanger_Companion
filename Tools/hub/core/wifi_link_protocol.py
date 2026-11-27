"""How the ESP32-S3-AUDIO-Board finds and joins the simulated home over Wi-Fi (DRAFT, not yet in architecture.md).

The PC runs a TCP server; the Center is the client and sends the same hex frames as on UART.
To find the PC without typing an IP, the Center broadcasts a UDP datagram and the PC answers with the TCP port:
    Center -> broadcast :DISCOVERY_PORT   b"GAORANGER?"
    PC  -> Center (unicast)               b"GAORANGER tcp=<port>"
"""
from __future__ import annotations

TCP_PORT = 47600
DISCOVERY_PORT = 47601
DISCOVERY_QUERY = b"GAORANGER?"


def discovery_reply(tcp_port: int) -> bytes:
    return f"GAORANGER tcp={tcp_port}".encode("ascii")
