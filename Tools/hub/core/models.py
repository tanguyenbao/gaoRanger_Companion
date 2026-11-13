"""Data shared by features and the UI."""
from __future__ import annotations

import threading
from dataclasses import dataclass, field


@dataclass
class StreamControl:
    """The UI sets `stop`; a running feature checks it between steps."""
    stop: threading.Event = field(default_factory=threading.Event)
