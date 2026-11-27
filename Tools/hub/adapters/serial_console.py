"""The board's console over the USB Serial/JTAG COM port, through pyserial (the only place that imports it)."""
from __future__ import annotations

import serial
from serial.tools import list_ports


def available_ports() -> list[str]:
    """Entries like 'COM5 - USB Serial Device (COM5)'; the port name is the text before ' - '."""
    return [f"{port.device} - {port.description}" for port in list_ports.comports()]


class SerialConsole:
    def __init__(self, port_name: str, baud_rate: int) -> None:
        port = serial.Serial()
        port.port = port_name
        port.baudrate = baud_rate
        port.timeout = 0.1
        # DTR/RTS are set before opening on purpose: on the native USB Serial/JTAG port they can reset the board
        port.dtr = False
        port.rts = False
        port.open()
        self._serial = port

    def read_available(self) -> bytes:
        return self._serial.read(512)

    def write_line(self, text: str) -> None:
        self._serial.write(text.encode("utf-8") + b"\r\n")

    def close(self) -> None:
        self._serial.close()
