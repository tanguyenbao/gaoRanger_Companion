"""What the shell gives a tool panel, and what it expects back."""
from __future__ import annotations

from dataclasses import dataclass

from PySide6.QtWidgets import QWidget

from core.settings import AppSettings
from ui.log_bus import LogBus


@dataclass(frozen=True)
class ToolContext:
    log: LogBus
    settings: AppSettings     # shared with the shell, saved by the shell


@dataclass(frozen=True)
class ToolCommand:
    """One command a tool understands in the log panel, typed as '<tool_id> <name> [arguments]'."""
    name: str
    usage: str       # e.g. 'play <file>'
    summary: str


class ToolPanel(QWidget):
    """Base class for tool panels."""

    def collect_settings(self) -> None:
        """Copies widget state into the shared settings (called before every save)."""

    def shutdown(self) -> None:
        """Stops background work (called when the window closes or restarts)."""

    def run_command(self, name: str, arguments: list[str]) -> None:
        """Runs a typed command. Raises ValueError with a user-readable message when it cannot."""
        raise ValueError(f"Tool này không có lệnh '{name}'")
