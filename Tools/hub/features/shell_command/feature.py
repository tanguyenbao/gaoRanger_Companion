"""Terminal behaviour of the log panel: run a typed command and stream its output."""
from __future__ import annotations

import threading
from collections.abc import Callable
from pathlib import Path

from adapters.shell_process import ShellProcess
from core.models import StreamControl

_STOP_POLL_SECONDS = 0.2


def run_shell_command(command: str, working_directory: Path, on_line: Callable[[str], None],
                      control: StreamControl) -> int:
    """Runs `command`, passes every output line to on_line, returns the exit code (-1 when stopped)."""
    process = ShellProcess(command, working_directory)
    finished = threading.Event()
    was_stopped = threading.Event()

    def watch_for_stop() -> None:
        while not finished.is_set():
            if control.stop.wait(_STOP_POLL_SECONDS):
                was_stopped.set()
                process.terminate()
                return

    watcher = threading.Thread(target=watch_for_stop, name="shell-stop-watcher", daemon=True)
    watcher.start()
    try:
        for line in process.lines():
            on_line(line)
        exit_code = process.wait()
    finally:
        finished.set()
    return -1 if was_stopped.is_set() else exit_code
