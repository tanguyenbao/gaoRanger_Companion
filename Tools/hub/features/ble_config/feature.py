"""Configure the ESP32-S3-AUDIO-Board Wi-Fi over BLE (custom GATT, see core/ble_protocol.py)."""
from __future__ import annotations

from collections.abc import Callable

from adapters.ble_client import read_status, scan_devices, write_wifi_and_connect
from core.ble_protocol import BleDevice, check_wifi_credentials

SCAN_SECONDS = 6.0
CONNECT_WAIT_SECONDS = 25.0


def scan_center_devices() -> list[BleDevice]:
    return scan_devices(SCAN_SECONDS)


def send_wifi_credentials(address: str, ssid: str, password: str, on_status: Callable[[str], None]) -> str:
    """Returns the last status text the Center reported (starts with 'connected' on success)."""
    check_wifi_credentials(ssid, password)
    return write_wifi_and_connect(address, ssid, password, CONNECT_WAIT_SECONDS, on_status)


def read_center_status(address: str) -> str:
    return read_status(address)
