"""BLE access through the bleak library (the only place that imports it)."""
from __future__ import annotations

import asyncio
import time
from collections.abc import Callable

from bleak import BleakClient, BleakScanner

from core.ble_protocol import (
    COMMAND_CONNECT,
    COMMAND_UUID,
    DEVICE_NAME_PREFIX,
    PASSWORD_UUID,
    SERVICE_UUID,
    SSID_UUID,
    STATUS_UUID,
    BleDevice,
    status_is_final,
)


def scan_devices(timeout_seconds: float) -> list[BleDevice]:
    """Returns the nearby devices that advertise our service or a name starting with the prefix."""

    async def scan() -> list[BleDevice]:
        found = await BleakScanner.discover(timeout=timeout_seconds, return_adv=True)
        devices: list[BleDevice] = []
        for device, advertisement in found.values():
            name = advertisement.local_name or device.name or ""
            has_service = SERVICE_UUID in [uuid.lower() for uuid in advertisement.service_uuids]
            if has_service or name.startswith(DEVICE_NAME_PREFIX):
                devices.append(BleDevice(name or "(không tên)", device.address, advertisement.rssi))
        return sorted(devices, key=lambda item: -item.rssi)

    return asyncio.run(scan())


def write_wifi_and_connect(address: str, ssid: str, password: str, wait_seconds: float,
                           on_status: Callable[[str], None]) -> str:
    """Writes SSID + password, asks the Center to connect, then polls STATUS until it is final or time runs out."""

    async def provision() -> str:
        async with BleakClient(address, timeout=15.0) as client:
            await client.write_gatt_char(SSID_UUID, ssid.encode("utf-8"), response=True)
            await client.write_gatt_char(PASSWORD_UUID, password.encode("utf-8"), response=True)
            await client.write_gatt_char(COMMAND_UUID, COMMAND_CONNECT, response=True)
            deadline = time.monotonic() + wait_seconds
            last = ""
            try:
                while time.monotonic() < deadline:
                    last = bytes(await client.read_gatt_char(STATUS_UUID)).decode("utf-8", errors="replace")
                    on_status(last)
                    if status_is_final(last):
                        return last
                    await asyncio.sleep(1.0)
            except Exception:
                # The Center switches BLE off right after the connect command (BLE and Wi-Fi do not run together),
                # so a dropped link here is the expected end, not a failure.
                return "sent: Center tắt BLE để vào Wi-Fi, đèn xanh dương tắt là xong"
            return last or "không đọc được trạng thái"

    return asyncio.run(provision())


def read_status(address: str) -> str:
    async def read() -> str:
        async with BleakClient(address, timeout=15.0) as client:
            return bytes(await client.read_gatt_char(STATUS_UUID)).decode("utf-8", errors="replace")

    return asyncio.run(read())
