"""Background threads: the UI never runs network, file, audio or shell work itself.

Add one QThread subclass per kind of long job a tool needs (see the skill's references/add-a-tool.md).
"""
from __future__ import annotations

import queue
from pathlib import Path

from PySide6.QtCore import QThread, Signal

from core.models import StreamControl
from features import run_console_session, run_fake_node, run_shell_command


class ShellWorker(QThread):
    """Runs one terminal command typed in the log panel."""

    line_received = Signal(str)
    command_done = Signal(int)

    def __init__(self, command: str, working_directory: Path) -> None:
        super().__init__()
        self._command = command
        self._working_directory = working_directory
        self.control = StreamControl()

    def run(self) -> None:
        try:
            exit_code = run_shell_command(self._command, self._working_directory,
                                          self.line_received.emit, self.control)
        except Exception as error:
            self.line_received.emit(f"Không chạy được lệnh: {error}")
            exit_code = -2
        self.command_done.emit(exit_code)


class CallWorker(QThread):
    """Runs one blocking feature call (BLE scan, BLE write...) and reports its result or its error text."""

    call_result = Signal(object)
    call_failed = Signal(str)

    def __init__(self, function, *arguments) -> None:
        super().__init__()
        self._function = function
        self._arguments = arguments

    def run(self) -> None:
        try:
            self.call_result.emit(self._function(*self._arguments))
        except Exception as error:
            self.call_failed.emit(str(error) or type(error).__name__)


class ConsoleWorker(QThread):
    """Keeps the board's USB console open: sends the lines given to send(), reports every line the board prints."""

    line_received = Signal(str)
    session_failed = Signal(str)

    def __init__(self, port_name: str) -> None:
        super().__init__()
        self._port_name = port_name
        self._outgoing: queue.Queue[str] = queue.Queue()
        self.control = StreamControl()

    def send(self, text: str) -> None:
        self._outgoing.put(text)

    def run(self) -> None:
        try:
            run_console_session(self._port_name, self._outgoing, self.line_received.emit, self.control)
        except Exception as error:
            self.session_failed.emit(f"không mở được {self._port_name}: {error}")


class FakeNodeWorker(QThread):
    """Runs the simulated Node on a serial port until stopped."""

    event_text = Signal(str)
    state_changed = Signal(dict)
    node_failed = Signal(str)

    def __init__(self, open_link, link_name: str, node_id: int, home, help_text: str | None = None,
                 events=None) -> None:
        super().__init__()
        self._open_link = open_link
        self._link_name = link_name
        self._node_id = node_id
        self._home = home
        self._help_text = help_text
        self._events = events
        self.control = StreamControl()

    def run(self) -> None:
        try:
            run_fake_node(self._open_link, self._link_name, self._node_id, self._home,
                          self.event_text.emit, self.state_changed.emit, self.control, *self._help_args())
        except Exception as error:
            self.node_failed.emit(f"Node giả dừng vì lỗi: {error}")

    def _help_args(self) -> tuple:
        if self._help_text is None:
            return ()
        return (self._help_text, self._events)
