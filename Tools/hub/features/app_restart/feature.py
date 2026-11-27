"""Restart button: launches a fresh copy of the application."""
from __future__ import annotations

from adapters.process_launcher import spawn_new_instance


def start_new_instance() -> None:
    spawn_new_instance()
