"""One place every part of the UI writes to; the log panel listens."""
from __future__ import annotations

from PySide6.QtCore import QObject, Signal


class LogBus(QObject):
    message = Signal(str, str)   # level, text

    def info(self, text: str) -> None:
        self.message.emit("info", text)

    def warn(self, text: str) -> None:
        self.message.emit("warn", text)

    def error(self, text: str) -> None:
        self.message.emit("error", text)

    def command(self, text: str) -> None:
        self.message.emit("command", text)

    def output(self, text: str) -> None:
        self.message.emit("output", text)
