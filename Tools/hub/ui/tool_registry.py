"""Every tool the hub can show. Add a tool here: one ToolEntry, imported explicitly so Ctrl+click works."""
from __future__ import annotations

from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path

from ui.panels.base import ToolCommand, ToolContext, ToolPanel
from ui.panels.gemini_panel import GEMINI_COMMANDS, GeminiPanel
from ui.panels.home_panel import HOME_COMMANDS, HomePanel
from ui.panels.robot_panel import ROBOT_COMMANDS, RobotPanel
from ui.panels.ble_panel import BLE_COMMANDS, BlePanel
from ui.panels.console_panel import CONSOLE_COMMANDS, ConsolePanel

APP_ROOT = Path(__file__).resolve().parents[1]          # Tools/hub
PROJECT_ROOT = APP_ROOT.parents[1]                      # folder that holds Tools/ (terminal working directory)


@dataclass(frozen=True)
class ToolEntry:
    tool_id: str
    title: str
    create_panel: Callable[[ToolContext], ToolPanel]
    help_files: tuple[Path, ...]
    commands: tuple[ToolCommand, ...]


TOOLS: list[ToolEntry] = [
    ToolEntry(
        tool_id="ble",
        title="Cấu hình Center (BLE)",
        create_panel=BlePanel,
        help_files=(APP_ROOT / "features" / "ble_config" / "help.txt",),
        commands=BLE_COMMANDS,
    ),
    ToolEntry(
        tool_id="console",
        title="Gửi lệnh tới board (USB)",
        create_panel=ConsolePanel,
        help_files=(APP_ROOT / "features" / "console_send" / "help.txt",),
        commands=CONSOLE_COMMANDS,
    ),
    ToolEntry(
        tool_id="gemini",
        title="Cấu hình Gemini (Wi-Fi)",
        create_panel=GeminiPanel,
        help_files=(APP_ROOT / "features" / "gemini_config" / "help.txt",),
        commands=GEMINI_COMMANDS,
    ),
    ToolEntry(
        tool_id="home",
        title="Nhà thông minh mô phỏng",
        create_panel=HomePanel,
        help_files=(APP_ROOT / "features" / "home_sim" / "help.txt",),
        commands=HOME_COMMANDS,
    ),
]
TOOLS.append(
    ToolEntry(
        tool_id="robot",
        title="Tay robot chơi cờ (mô phỏng)",
        create_panel=RobotPanel,
        help_files=(APP_ROOT / "features" / "chess_arm" / "help.txt",),
        commands=ROBOT_COMMANDS,
    )
)
