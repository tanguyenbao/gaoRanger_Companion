"""Runs one shell command and streams its output line by line."""
from __future__ import annotations

import os
import subprocess
import sys
from collections.abc import Iterator
from pathlib import Path

_CREATE_NO_WINDOW = 0x08000000


class ShellProcess:
    def __init__(self, command: str, working_directory: Path) -> None:
        full_command = f"chcp 65001 >nul & {command}" if sys.platform == "win32" else command
        environment = dict(os.environ, PYTHONIOENCODING="utf-8", PYTHONUNBUFFERED="1")
        self._process = subprocess.Popen(
            full_command,
            shell=True,
            cwd=str(working_directory),
            env=environment,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            encoding="utf-8",
            errors="replace",
            creationflags=_CREATE_NO_WINDOW if sys.platform == "win32" else 0,
        )

    def lines(self) -> Iterator[str]:
        assert self._process.stdout is not None
        for line in self._process.stdout:
            yield line.rstrip("\r\n")

    def wait(self) -> int:
        return self._process.wait()

    def terminate(self) -> None:
        """Kills the command and everything it started."""
        if self._process.poll() is not None:
            return
        if sys.platform == "win32":
            subprocess.run(
                ["taskkill", "/PID", str(self._process.pid), "/T", "/F"],
                capture_output=True,
                creationflags=_CREATE_NO_WINDOW,
            )
        else:
            self._process.kill()
