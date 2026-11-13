"""Features the UI can call. Explicit imports only, so Ctrl+click lands on the real function."""
from __future__ import annotations

from features.app_restart.feature import start_new_instance
from features.app_settings.feature import load_settings, save_settings
from features.ble_config.feature import read_s31_status, scan_s31_devices, send_wifi_credentials
from features.home_sim.feature import (
    apply_text_command,
    default_wifi_port,
    list_local_addresses,
    list_serial_ports,
    open_serial_link,
    open_wifi_link,
    run_fake_node,
)
from features.shell_command.feature import run_shell_command
from features.tool_help.feature import read_help_text

__all__ = [
    "apply_text_command",
    "default_wifi_port",
    "list_local_addresses",
    "list_serial_ports",
    "load_settings",
    "open_serial_link",
    "open_wifi_link",
    "read_help_text",
    "read_s31_status",
    "run_fake_node",
    "run_shell_command",
    "save_settings",
    "scan_s31_devices",
    "send_wifi_credentials",
    "start_new_instance",
]
