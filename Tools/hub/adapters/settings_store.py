"""Reads and writes settings.json under %APPDATA%\\GaoRangerTools."""
from __future__ import annotations

import json
import os
from pathlib import Path

from core.settings import AppSettings


def _settings_path() -> Path:
    base = Path(os.environ.get("APPDATA", str(Path.home())))
    return base / "GaoRangerTools" / "settings.json"


def load_app_settings() -> AppSettings:
    try:
        return AppSettings.from_dict(json.loads(_settings_path().read_text(encoding="utf-8")))
    except (OSError, ValueError, TypeError):
        return AppSettings()


def save_app_settings(settings: AppSettings) -> None:
    path = _settings_path()
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(settings.to_dict(), indent=2), encoding="utf-8")
    except OSError:
        pass
