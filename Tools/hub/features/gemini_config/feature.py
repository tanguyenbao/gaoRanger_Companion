"""Configure the Center's Gemini Live assistant over Wi-Fi: key, model, microphone gain, volume, test conversation."""
from __future__ import annotations

from adapters.center_link import find_center, send_command
from adapters.gemini_rest import list_models
from core.center_link_protocol import (
    CenterStatus,
    check_key_text,
    check_mic_gain,
    check_volume,
    parse_status,
)
from core.gemini_models import GeminiModel, filter_live_models

DISCOVERY_SECONDS = 2.0


def find_center_addresses() -> list[str]:
    return find_center(DISCOVERY_SECONDS)


def _run(host: str, line: str) -> str:
    """Sends a command and returns the text after the final `ok`; raises ValueError with the board's `error ...` text."""
    lines = send_command(host, line)
    final = lines[-1]
    if final.startswith("error"):
        raise ValueError(final[5:].strip() or "board báo lỗi")
    return final[2:].strip()


def read_center_status(host: str) -> CenterStatus:
    return parse_status(send_command(host, "gemini status"))


def send_api_key(host: str, key: str) -> str:
    return _run(host, f"gemini key {check_key_text(key)}")


def clear_api_key(host: str) -> str:
    return _run(host, "gemini key clear")


def send_model(host: str, model_name: str) -> str:
    if not model_name.strip():
        raise ValueError("Chưa chọn model")
    return _run(host, f"gemini model {model_name.strip()}")


def send_mic_gain(host: str, gain_db: int) -> str:
    return _run(host, f"gemini mic {check_mic_gain(gain_db)}")


def send_volume(host: str, volume: int) -> str:
    return _run(host, f"gemini volume {check_volume(volume)}")


def start_test_conversation(host: str) -> str:
    return _run(host, "gemini start")


def stop_test_conversation(host: str) -> str:
    return _run(host, "gemini stop")


def fetch_live_models(api_key: str) -> list[GeminiModel]:
    """Asks Google which models this key can use and keeps those that support the Live API."""
    return filter_live_models(list_models(check_key_text(api_key)))
