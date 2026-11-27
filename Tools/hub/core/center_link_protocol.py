"""How this PC talks to the ESP32-S31 Center over Wi-Fi for configuration (DRAFT, matches config_link_service.h).

  UDP broadcast to DISCOVERY_PORT: b"GAORANGER-CENTER?"  ->  the board answers b"GAORANGER-CENTER tcp=<port>"
  TCP to the board: one command per line, e.g. "gemini key <key>". The answer is text lines; the LAST line starts with
  "ok" or "error". Nothing is encrypted, use it on a trusted LAN only.
"""
from __future__ import annotations

from dataclasses import dataclass

TCP_PORT = 47610
DISCOVERY_PORT = 47602
DISCOVERY_QUERY = b"GAORANGER-CENTER?"
DISCOVERY_REPLY_PREFIX = "GAORANGER-CENTER"

MIC_GAIN_STEP_DB = 3
MIC_GAIN_MAX_DB = 36            # ES7210 (ESP32-S3-AUDIO-Board): 0, 3, 6 ... 36 dB (the chip stops at 37.5 dB; firmware rounds down to the 3 dB step)
VOLUME_MAX = 100
KEY_MIN_LENGTH = 20
KEY_MAX_LENGTH = 127


@dataclass(frozen=True)
class CenterStatus:
    key_set: bool
    model: str
    mic_gain_db: int
    volume: int
    wifi: str
    assistant: str
    session: str
    wake: str
    stats: str          # numbers of the last Gemini session (underruns, gaps, heap), empty on old firmware
    raw: dict[str, str]


def parse_discovery_reply(data: bytes) -> int | None:
    """Returns the TCP port from a discovery answer, or None when the datagram is not ours."""
    text = data.decode("ascii", errors="ignore").strip()
    if not text.startswith(DISCOVERY_REPLY_PREFIX):
        return None
    for word in text.split():
        if word.startswith("tcp="):
            try:
                return int(word[4:])
            except ValueError:
                return None
    return None


def is_final_line(line: str) -> bool:
    return line == "ok" or line.startswith("ok ") or line == "error" or line.startswith("error ")


def parse_status(lines: list[str]) -> CenterStatus:
    values: dict[str, str] = {}
    for line in lines:
        # a line can hold several key=value pairs (free_heap=... free_psram=...); values stop at the next " key="
        for part in line.split(" "):
            if "=" in part:
                name, _, value = part.partition("=")
                values[name] = value
        if "=" in line:
            name, _, value = line.partition("=")
            if name in ("model", "wifi", "session", "stats"):
                values[name] = value          # these values contain spaces
    return CenterStatus(
        key_set=values.get("key") == "set",
        model=values.get("model", ""),
        mic_gain_db=int(values.get("mic_gain_db", "0") or 0),
        volume=int(values.get("volume", "0") or 0),
        wifi=values.get("wifi", ""),
        assistant=values.get("assistant", ""),
        session=values.get("session", ""),
        wake=values.get("wake", ""),
        stats=values.get("stats", ""),
        raw=values,
    )


def check_key_text(key: str) -> str:
    """Returns the key without surrounding spaces, or raises ValueError with a message for the user (Vietnamese)."""
    cleaned = key.strip()
    if not (KEY_MIN_LENGTH <= len(cleaned) <= KEY_MAX_LENGTH):
        raise ValueError(f"API key phải dài {KEY_MIN_LENGTH}..{KEY_MAX_LENGTH} ký tự")
    if any(character.isspace() for character in cleaned):
        raise ValueError("API key không được có khoảng trắng")
    return cleaned


def check_mic_gain(gain_db: int) -> int:
    if not 0 <= gain_db <= MIC_GAIN_MAX_DB:
        raise ValueError(f"Độ lợi mic phải từ 0 đến {MIC_GAIN_MAX_DB} dB")
    return (gain_db // MIC_GAIN_STEP_DB) * MIC_GAIN_STEP_DB


def check_volume(volume: int) -> int:
    if not 0 <= volume <= VOLUME_MAX:
        raise ValueError(f"Âm lượng phải từ 0 đến {VOLUME_MAX}")
    return volume
