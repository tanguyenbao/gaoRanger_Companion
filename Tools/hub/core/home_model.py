"""Simulated smart home. The state lives here; the simulated Node and the "test command" box both change it."""
from __future__ import annotations

import threading

# Lines 0-4 set things; lines 5-8 reuse the same words with fewer arguments to ASK ("LIGHT LIVING" = is it on?).
# The reply of a question is one byte: 1 = on / locked / open, 0 = off / unlocked / closed.
# Line 1 changed from `FAN ON/OFF` to one fan per room (same id, new arguments); the Center re-reads the help at every connection.
HOME_HELP = (
    "LIGHT LIVING/BEDROOM/KITCHEN ON/OFF/TOGGLE\n"
    "FAN LIVING/BEDROOM/KITCHEN ON/OFF\n"
    "DOOR LOCK/UNLOCK\n"
    "CURTAIN OPEN/CLOSE\n"
    "TEMP\n"
    "LIGHT LIVING/BEDROOM/KITCHEN\n"
    "FAN LIVING/BEDROOM/KITCHEN\n"
    "DOOR\n"
    "CURTAIN\n"
)

ROOMS = ("LIVING", "BEDROOM", "KITCHEN")


class HomeModel:
    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._lights = {room: False for room in ROOMS}
        self._fans = {room: False for room in ROOMS}
        self._door_locked = True
        self._curtain_open = False
        self._temperature_tenths = 285

    def snapshot(self) -> dict:
        with self._lock:
            return {
                "lights": dict(self._lights),
                "fans": dict(self._fans),
                "fan_on": any(self._fans.values()),   # the 3D house has one fan picture: it spins while any room's fan runs
                "door_locked": self._door_locked,
                "curtain_open": self._curtain_open,
                "temperature_tenths": self._temperature_tenths,
            }

    def execute(self, command_name: str, arguments: list[str]) -> bytes:
        """Runs one codebook command. Returns the reply data (int16 big-endian for sensors, one byte for a state question, empty for actions)."""
        with self._lock:
            if command_name == "LIGHT":
                room = arguments[0]
                if len(arguments) == 1:
                    return bytes([1 if self._lights[room] else 0])
                action = arguments[1]
                if action == "TOGGLE":
                    self._lights[room] = not self._lights[room]
                else:
                    self._lights[room] = action == "ON"
            elif command_name == "FAN":
                if len(arguments) == 1:
                    return bytes([1 if self._fans[arguments[0]] else 0])
                self._fans[arguments[0]] = arguments[1] == "ON"
            elif command_name == "DOOR":
                if not arguments:
                    return bytes([1 if self._door_locked else 0])
                self._door_locked = arguments[0] == "LOCK"
            elif command_name == "CURTAIN":
                if not arguments:
                    return bytes([1 if self._curtain_open else 0])
                self._curtain_open = arguments[0] == "OPEN"
            elif command_name == "TEMP":
                return self._temperature_tenths.to_bytes(2, "big", signed=True)
            else:
                raise ValueError(f"Nhà mô phỏng không có lệnh {command_name}")
        return b""
