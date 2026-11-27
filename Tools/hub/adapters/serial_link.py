"""Serial port access through pyserial (the only place that imports it)."""
from __future__ import annotations

import serial
from serial.tools import list_ports


def available_ports() -> list[str]:
    return [f"{port.device} - {port.description}" for port in list_ports.comports()]


class SerialLink:
    def __init__(self, port_name: str, baud_rate: int) -> None:
        self._serial = serial.Serial(port_name, baud_rate, timeout=0.1)

    def poll_connection(self) -> str | None:
        return None

    def read_available(self) -> bytes:
        return self._serial.read(256)

    def write(self, data: bytes) -> None:
        self._serial.write(data)

    def close(self) -> None:
        self._serial.close()
