"""Builds the text shown by the sidebar's help page."""
from __future__ import annotations

from collections.abc import Sequence
from pathlib import Path

from adapters.text_files import read_text_or_message


def read_help_text(help_files: Sequence[Path]) -> str:
    if not help_files:
        return "Tool này chưa có file help."
    sections = [
        f"=== {path.parent.name if path.name == 'help.txt' else path.stem} ===\n{read_text_or_message(path)}"
        for path in help_files
    ]
    return "\n\n".join(sections)
