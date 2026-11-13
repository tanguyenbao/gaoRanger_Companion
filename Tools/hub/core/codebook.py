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


def encode_text_command(commands: list[CodebookCommand], text: str) -> bytes:
    """`LIGHT BEDROOM ON` -> cmd id byte + one index byte per choice (+ raw bytes for free text)."""
    words = text.split()
    if not words:
        raise ValueError("Lệnh rỗng")
    command = next((item for item in commands if item.name == words[0].upper()), None)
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
