"""How the ESP32-S31 finds and joins the simulated home over Wi-Fi (DRAFT, not yet in architecture.md).

The PC runs a TCP server; the S31 is the client and sends the same hex frames as on UART.
To find the PC without typing an IP, the S31 broadcasts a UDP datagram and the PC answers with the TCP port:
    S31 -> broadcast :DISCOVERY_PORT   b"GAORANGER?"
    PC  -> S31 (unicast)               b"GAORANGER tcp=<port>"
"""
from __future__ import annotations

TCP_PORT = 47600
DISCOVERY_PORT = 47601
DISCOVERY_QUERY = b"GAORANGER?"


def discovery_reply(tcp_port: int) -> bytes:
    return f"GAORANGER tcp={tcp_port}".encode("ascii")
