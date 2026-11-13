"""Starts a fresh copy of this application (used by the restart button)."""
from __future__ import annotations

import os
import subprocess
import sys


def spawn_new_instance() -> None:
    script_path = os.path.abspath(sys.argv[0])
    subprocess.Popen([sys.executable, script_path, *sys.argv[1:]], cwd=os.getcwd())
