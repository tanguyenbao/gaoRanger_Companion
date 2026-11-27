"""Bottom panel: a read-only log view and a command box that behaves like a terminal prompt."""
from __future__ import annotations

import html
from datetime import datetime

from PySide6.QtCore import Qt, Signal
from PySide6.QtWidgets import QHBoxLayout, QLabel, QLineEdit, QPlainTextEdit, QVBoxLayout, QWidget

from ui.theme import LOG_COLORS, LOG_TIMESTAMP_COLOR
from ui.widgets import GlassCard, MetalButton

_MAX_LOG_LINES = 3000


class CommandLineEdit(QLineEdit):
    """Single-line command box: Up/Down walk the history, Esc asks to stop the running command."""

    escape_pressed = Signal()

    def __init__(self, parent: QWidget | None = None) -> None:
        super().__init__(parent)
        self._history: list[str] = []
        self._history_cursor = 0

    def remember(self, text: str) -> None:
        if text and (not self._history or self._history[-1] != text):
            self._history.append(text)
        self._history_cursor = len(self._history)

    def keyPressEvent(self, event) -> None:  # noqa: N802
        key = event.key()
        if key == Qt.Key.Key_Up:
            self._step_history(-1)
        elif key == Qt.Key.Key_Down:
            self._step_history(1)
        elif key == Qt.Key.Key_Escape:
            self.escape_pressed.emit()
        else:
            super().keyPressEvent(event)

    def _step_history(self, delta: int) -> None:
        if not self._history:
            return
        self._history_cursor = max(0, min(len(self._history), self._history_cursor + delta))
        at_end = self._history_cursor == len(self._history)
        self.setText("" if at_end else self._history[self._history_cursor])


class LogPanel(GlassCard):
    command_submitted = Signal(str)
    stop_requested = Signal()

    def __init__(self, parent: QWidget | None = None) -> None:
        super().__init__(parent)
        layout = QVBoxLayout(self)
        layout.setContentsMargins(18, 14, 18, 16)
        layout.setSpacing(8)

        header = QHBoxLayout()
        caption = QLabel("Nhật ký")
        caption.setObjectName("caption")
        header.addWidget(caption)
        header.addStretch(1)
        clear_button = MetalButton("Xóa", "black", height=26, radius=10.0, point_size=9.0)
        clear_button.setFixedWidth(64)
        clear_button.clicked.connect(self.clear)
        header.addWidget(clear_button)
        layout.addLayout(header)

        self._view = QPlainTextEdit()
        self._view.setReadOnly(True)
        self._view.setMaximumBlockCount(_MAX_LOG_LINES)
        self._view.setLineWrapMode(QPlainTextEdit.LineWrapMode.WidgetWidth)
        layout.addWidget(self._view, 1)

        prompt_row = QHBoxLayout()
        prompt_row.setSpacing(8)
        prompt = QLabel(">")
        prompt.setObjectName("prompt")
        self._input = CommandLineEdit()
        self._input.setObjectName("command")
        self._input.setPlaceholderText("Gõ lệnh rồi Enter… (help để xem lệnh có sẵn)")
        self._input.returnPressed.connect(self._submit)
        self._input.escape_pressed.connect(self.stop_requested.emit)
        prompt_row.addWidget(prompt)
        prompt_row.addWidget(self._input, 1)
        layout.addLayout(prompt_row)

    def append(self, level: str, text: str) -> None:
        color = LOG_COLORS.get(level, LOG_COLORS["info"])
        timestamp = datetime.now().strftime("%H:%M:%S")
        prefix = "> " if level == "command" else ""
        for line in text.splitlines() or [""]:
            escaped = html.escape(prefix + line)
            self._view.appendHtml(
                f'<span style="color:{LOG_TIMESTAMP_COLOR}">{timestamp}</span>&nbsp;'
                f'<span style="color:{color}; white-space:pre-wrap">{escaped}</span>'
            )

    def clear(self) -> None:
        self._view.clear()

    def focus_input(self) -> None:
        self._input.setFocus()

    def _submit(self) -> None:
        text = self._input.text()
        self._input.remember(text.strip())
        self._input.clear()
        self.command_submitted.emit(text)
