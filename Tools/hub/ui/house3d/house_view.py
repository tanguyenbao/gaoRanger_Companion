"""3D house (QtQuick3D) shown inside a panel. The QML file only draws; this bridge hands it the home state."""
from __future__ import annotations

from pathlib import Path

from PySide6.QtCore import Property, QObject, QUrl, Signal
from PySide6.QtQuickWidgets import QQuickWidget
from PySide6.QtWidgets import QWidget

QML_FILE = Path(__file__).with_name("House.qml")


class HouseBridge(QObject):
    changed = Signal()

    def __init__(self) -> None:
        super().__init__()
        self._lights = {"LIVING": False, "BEDROOM": False, "KITCHEN": False}
        self._fan_on = False
        self._door_locked = True
        self._curtain_open = False
        self._temperature_text = "--.- °C"
        self._link_text = "Chưa nối với Center"

    def update_state(self, snapshot: dict) -> None:
        self._lights = dict(snapshot["lights"])
        self._fan_on = bool(snapshot["fan_on"])
        self._door_locked = bool(snapshot["door_locked"])
        self._curtain_open = bool(snapshot["curtain_open"])
        self._temperature_text = f"{snapshot['temperature_tenths'] / 10:.1f} °C"
        self.changed.emit()

    def update_link_text(self, text: str) -> None:
        self._link_text = text
        self.changed.emit()

    livingLight = Property(bool, lambda self: self._lights["LIVING"], notify=changed)
    bedroomLight = Property(bool, lambda self: self._lights["BEDROOM"], notify=changed)
    kitchenLight = Property(bool, lambda self: self._lights["KITCHEN"], notify=changed)
    fanOn = Property(bool, lambda self: self._fan_on, notify=changed)
    doorLocked = Property(bool, lambda self: self._door_locked, notify=changed)
    curtainOpen = Property(bool, lambda self: self._curtain_open, notify=changed)
    temperatureText = Property(str, lambda self: self._temperature_text, notify=changed)
    linkText = Property(str, lambda self: self._link_text, notify=changed)


class HouseView(QQuickWidget):
    def __init__(self, parent: QWidget | None = None) -> None:
        super().__init__(parent)
        self.bridge = HouseBridge()
        self.setResizeMode(QQuickWidget.ResizeMode.SizeRootObjectToView)
        self.rootContext().setContextProperty("house", self.bridge)
        self.setSource(QUrl.fromLocalFile(str(QML_FILE)))
        self.setMinimumHeight(320)

    def load_errors(self) -> list[str]:
        return [error.toString() for error in self.errors()]
