"""Features the UI can call. Explicit imports only, so Ctrl+click lands on the real function."""
from __future__ import annotations

from features.app_restart.feature import start_new_instance
from features.app_settings.feature import load_settings, save_settings
from features.ble_config.feature import read_ble_status, scan_center_devices, send_wifi_credentials
from features.gemini_config.feature import (
    clear_api_key,
    fetch_live_models,
    find_center_addresses,
    read_center_status,
    send_api_key,
    send_mic_gain,
    send_model,
    send_volume,
    start_test_conversation,
    stop_test_conversation,
)
from features.console_send.feature import find_console_boards, list_console_ports, run_console_session, send_wifi_line
from features.home_sim.feature import (
    apply_text_command,
    default_wifi_port,
    list_local_addresses,
    open_wifi_link,
    run_fake_node,
)
from features.chess_arm.chess_arm_controller import CHESS_ARM_GAME_TYPES, CHESS_ARM_ROBOT_SIDES, ChessArmController
from features.chess_arm.robot_node import RobotNode, apply_robot_text_command
from features.shell_command.feature import run_shell_command
from features.tool_help.feature import read_help_text

__all__ = [
    "CHESS_ARM_GAME_TYPES",
    "CHESS_ARM_ROBOT_SIDES",
    "ChessArmController",
    "RobotNode",
    "apply_robot_text_command",
    "clear_api_key",
    "fetch_live_models",
    "find_center_addresses",
    "read_center_status",
    "send_api_key",
    "send_mic_gain",
    "send_model",
    "send_volume",
    "start_test_conversation",
    "stop_test_conversation",
    "apply_text_command",
    "default_wifi_port",
    "find_console_boards",
    "list_console_ports",
    "list_local_addresses",
    "load_settings",
    "open_wifi_link",
    "read_help_text",
    "read_ble_status",
    "run_console_session",
    "run_fake_node",
    "run_shell_command",
    "save_settings",
    "scan_center_devices",
    "send_wifi_credentials",
    "send_wifi_line",
    "start_new_instance",
]
