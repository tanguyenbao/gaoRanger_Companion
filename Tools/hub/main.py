"""GaoRanger Tools hub entrypoint. Run from the project folder:

    .venv\\Scripts\\python tools/hub/main.py
"""
from __future__ import annotations

import sys

from PySide6.QtWidgets import QApplication

from ui.shell_window import ShellWindow


def main() -> int:
    app = QApplication(sys.argv)
    window = ShellWindow()
    window.show()
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
