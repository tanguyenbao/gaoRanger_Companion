"""Simulated smart home. The state lives here; the simulated Node and the "test command" box both change it."""
from __future__ import annotations

import threading

HOME_HELP = (
    "LIGHT LIVING/BEDROOM/KITCHEN ON/OFF/TOGGLE\n"
    "FAN ON/OFF\n"
    "DOOR LOCK/UNLOCK\n"
    "CURTAIN OPEN/CLOSE\n"
    "TEMP\n"
)

ROOMS = ("LIVING", "BEDROOM", "KITCHEN")


class HomeModel:
    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._lights = {room: False for room in ROOMS}
        self._fan_on = False
        self._door_locked = True
        self._curtain_open = False
        self._temperature_tenths = 285

    def snapshot(self) -> dict:
        with self._lock:
            return {
                "lights": dict(self._lights),
                "fan_on": self._fan_on,
                "door_locked": self._door_locked,
                "curtain_open": self._curtain_open,
                "temperature_tenths": self._temperature_tenths,
            }

    def execute(self, command_name: str, arguments: list[str]) -> bytes:
        """Runs one codebook command. Returns the reply data (int16 big-endian for sensors, empty for actions)."""
        with self._lock:
            if command_name == "LIGHT":
                room, action = arguments
                if action == "TOGGLE":
                    self._lights[room] = not self._lights[room]
                else:
                    self._lights[room] = action == "ON"
            elif command_name == "FAN":
                self._fan_on = arguments[0] == "ON"
            elif command_name == "DOOR":
                self._door_locked = arguments[0] == "LOCK"
            elif command_name == "CURTAIN":
                self._curtain_open = arguments[0] == "OPEN"
            elif command_name == "TEMP":
                return self._temperature_tenths.to_bytes(2, "big", signed=True)
            else:
                raise ValueError(f"Nhà mô phỏng không có lệnh {command_name}")
        return b""
