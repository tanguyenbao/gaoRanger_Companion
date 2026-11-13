"""Parsing of what the user types in the log panel's command box."""
from __future__ import annotations

import shlex
from collections.abc import Collection
from dataclasses import dataclass

_BUILTIN_WORDS = {"help", "tools", "use", "clear", "restart", "stop"}

BUILTIN_HELP_LINES = [
    "help              danh sách lệnh có sẵn",
    "tools             liệt kê các tool",
    "use <tool>        chọn tool (id hoặc một phần tên)",
    "clear             xóa nhật ký",
    "stop              dừng lệnh shell đang chạy (hoặc nhấn Esc ở ô lệnh)",
    "restart           khởi động lại ứng dụng",
    "<tool> <lệnh>     lệnh riêng của tool, ví dụ: home cmd FAN ON (gõ <tool> help)",
    "<lệnh khác>       chạy như terminal trong thư mục dự án, kết quả hiện ở nhật ký",
]


@dataclass(frozen=True)
class TerminalAction:
    kind: str            # empty, help, tools, use, clear, restart, stop, tool or shell
    argument: str = ""
    tool_id: str = ""    # only for kind == "tool"


def parse_command(text: str, tool_ids: Collection[str]) -> TerminalAction:
    stripped = text.strip()
    if not stripped:
        return TerminalAction("empty")
    word, _separator, rest = stripped.partition(" ")
    lowered = word.lower()
    if lowered in _BUILTIN_WORDS:
        return TerminalAction(lowered, rest.strip())
    if lowered in tool_ids:
        return TerminalAction("tool", rest.strip(), tool_id=lowered)
    return TerminalAction("shell", stripped)


def split_arguments(argument: str) -> list[str]:
    """Splits on spaces, keeps "quoted paths" together and leaves backslashes alone. Raises ValueError on a lone quote."""
    words = shlex.split(argument, posix=False)
    return [word[1:-1] if len(word) >= 2 and word[0] == word[-1] and word[0] in "\"'" else word for word in words]
