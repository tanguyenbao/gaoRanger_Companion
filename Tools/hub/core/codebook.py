"""Help text is the codebook: command id = 0-based line index, `A/B/C` choice id = its index, free text = raw bytes."""
from __future__ import annotations

from dataclasses import dataclass

FREE_TEXT_MARK = "<"


@dataclass(frozen=True)
class CodebookCommand:
    index: int
    name: str
    arguments: tuple[tuple[str, ...] | None, ...]   # a choice tuple, or None for free text


def parse_help(help_text: str) -> list[CodebookCommand]:
    commands: list[CodebookCommand] = []
    for line in help_text.split("\n"):
        words = line.split()
        if not words:
            continue
        arguments = tuple(None if word.startswith(FREE_TEXT_MARK) else tuple(word.split("/")) for word in words[1:])
        commands.append(CodebookCommand(len(commands), words[0].upper(), arguments))
    return commands


def _find_command(commands: list[CodebookCommand], name: str, given: int) -> CodebookCommand | None:
    """Several lines may share a name (`LIGHT LIVING ON` sets, `LIGHT LIVING` asks): take the one whose number of arguments
    fits the words given (a free-text argument takes any number of words); else the first with that name reports the error."""
    same_name = [item for item in commands if item.name == name]
    for item in same_name:
        has_free_text = bool(item.arguments) and item.arguments[-1] is None
        if len(item.arguments) == given or (has_free_text and len(item.arguments) <= given):
            return item
    return same_name[0] if same_name else None


def encode_text_command(commands: list[CodebookCommand], text: str) -> bytes:
    """`LIGHT BEDROOM ON` -> cmd id byte + one index byte per choice (+ raw bytes for free text)."""
    words = text.split()
    if not words:
        raise ValueError("Lệnh rỗng")
    command = _find_command(commands, words[0].upper(), len(words) - 1)
    if command is None:
        raise ValueError(f"Không có lệnh '{words[0]}' trong help")
    if len(words) - 1 < len(command.arguments):
        raise ValueError(f"Lệnh {command.name} thiếu tham số")
    encoded = bytearray([command.index])
    for position, choices in enumerate(command.arguments):
        word = words[1 + position]
        if choices is None:
            encoded.extend(" ".join(words[1 + position:]).encode("utf-8"))
            break
        upper_choices = [choice.upper() for choice in choices]
        if word.upper() not in upper_choices:
            raise ValueError(f"{command.name}: '{word}' không hợp lệ, chọn một trong {'/'.join(choices)}")
        encoded.append(upper_choices.index(word.upper()))
    return bytes(encoded)


def decode_payload(commands: list[CodebookCommand], payload: bytes) -> tuple[CodebookCommand, list[str]]:
    if not payload or payload[0] >= len(commands):
        raise ValueError("Mã lệnh không có trong help")
    command = commands[payload[0]]
    values: list[str] = []
    cursor = 1
    for choices in command.arguments:
        if choices is None:
            values.append(payload[cursor:].decode("utf-8", errors="replace"))
            cursor = len(payload)
            break
        if cursor >= len(payload) or payload[cursor] >= len(choices):
            raise ValueError(f"{command.name}: tham số sai")
        values.append(choices[payload[cursor]])
        cursor += 1
    return command, values


MAX_BATCH_COMMANDS = 16   # same limit as the Center (HOME_LINK_BATCH_MAX_COMMANDS)


def split_batch_text(text: str) -> list[str]:
    """Several commands in one text: separated by `;` or newlines, empty pieces dropped, at most MAX_BATCH_COMMANDS."""
    pieces = [piece.strip() for piece in text.replace("\n", ";").split(";")]
    commands = [piece for piece in pieces if piece]
    if len(commands) > MAX_BATCH_COMMANDS:
        raise ValueError(f"Tối đa {MAX_BATCH_COMMANDS} lệnh một lần")
    return commands


def state_word(command_name: str, value: int) -> str:
    """The one-byte answer of a question line, in words (1 = on / locked / open)."""
    on_word, off_word = {"DOOR": ("khoá", "mở khoá"), "CURTAIN": ("mở", "đóng")}.get(command_name, ("bật", "tắt"))
    return on_word if value else off_word
