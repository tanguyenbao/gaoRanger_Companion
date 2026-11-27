"""BLE provisioning contract between this tool and the ESP32-S3-AUDIO-Board firmware (custom GATT, DRAFT).

Service with four characteristics. Writes are UTF-8 text, the status is UTF-8 text.
  SSID      (write)         Wi-Fi network name
  PASSWORD  (write)         Wi-Fi password (plain text until BLE pairing/encryption is decided, see issue.md)
  COMMAND   (write, 1 byte) 0x01 = connect with the stored SSID/password, 0x02 = forget Wi-Fi
  STATUS    (read)          'idle' | 'connecting' | 'connected <ip>' | 'failed <reason>'
The Center advertises a local name that starts with DEVICE_NAME_PREFIX.
"""
from __future__ import annotations

from dataclasses import dataclass

DEVICE_NAME_PREFIX = "GaoRanger"

SERVICE_UUID = "6e9a0001-6b1a-4c3e-9f0a-47616f526e67"
SSID_UUID = "6e9a0002-6b1a-4c3e-9f0a-47616f526e67"
PASSWORD_UUID = "6e9a0003-6b1a-4c3e-9f0a-47616f526e67"
COMMAND_UUID = "6e9a0004-6b1a-4c3e-9f0a-47616f526e67"
STATUS_UUID = "6e9a0005-6b1a-4c3e-9f0a-47616f526e67"

COMMAND_CONNECT = b"\x01"
COMMAND_FORGET = b"\x02"

SSID_MAX_BYTES = 32
PASSWORD_MAX_BYTES = 63


@dataclass(frozen=True)
class BleDevice:
    name: str
    address: str
    rssi: int


def check_wifi_credentials(ssid: str, password: str) -> None:
    if not ssid or len(ssid.encode("utf-8")) > SSID_MAX_BYTES:
        raise ValueError(f"Tên Wi-Fi phải dài 1 đến {SSID_MAX_BYTES} byte")
    if password and not 8 <= len(password.encode("utf-8")) <= PASSWORD_MAX_BYTES:
        raise ValueError(f"Mật khẩu Wi-Fi phải dài 8 đến {PASSWORD_MAX_BYTES} byte (hoặc để trống nếu mạng mở)")


def status_is_final(status: str) -> bool:
    return status.startswith("connected") or status.startswith("failed")
