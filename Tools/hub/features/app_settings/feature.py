"""Remembers the board IP, volume, mode and device between runs."""
from __future__ import annotations

from adapters.settings_store import load_app_settings, save_app_settings
from core.settings import AppSettings


def load_settings() -> AppSettings:
    return load_app_settings()


def save_settings(settings: AppSettings) -> None:
    save_app_settings(settings)
