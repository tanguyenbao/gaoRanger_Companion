"""Reads help text files."""
from __future__ import annotations

from pathlib import Path


def read_text_or_message(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8").strip()
    except OSError as error:
        return f"(không đọc được {path.name}: {error})"
