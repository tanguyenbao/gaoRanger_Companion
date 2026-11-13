"""Tool 'home': smart-home simulator whose hub is the ESP32-S31."""
from __future__ import annotations

from PySide6.QtWidgets import QComboBox, QGridLayout, QHBoxLayout, QLabel, QLineEdit, QVBoxLayout, QWidget

from core.home_model import ROOMS, HomeModel
from ui.panels.base import ToolCommand, ToolContext, ToolPanel
from ui.widgets import GlassCard, MetalButton
from ui.worker import FakeNodeWorker

HOME_COMMANDS = (
    ToolCommand("ports", "ports", "liệt kê cổng COM"),
    ToolCommand("start", "start <cổng>", "chạy Node giả trên cổng COM của board S31"),
    ToolCommand("stop", "stop", "dừng Node giả"),
    ToolCommand("cmd", "cmd <lệnh>", "chạy lệnh thử, ví dụ: cmd LIGHT BEDROOM ON"),
    ToolCommand("state", "state", "in trạng thái ngôi nhà"),
)

DEFAULT_BAUD = 115200
DEFAULT_NODE_ID = 2


class HomePanel(ToolPanel):
    def __init__(self, context: ToolContext) -> None:
        super().__init__()
        self._log = context.log
        self._values = context.settings.tool_values.setdefault("home", {})
        self._home = HomeModel()
        self._worker: FakeNodeWorker | None = None
        self._ports: list[str] = []

        root = QVBoxLayout(self)
        root.setContentsMargins(0, 0, 0, 0)
        root.setSpacing(14)

        root.addWidget(self._build_house_card())
        root.addWidget(self._build_link_card())
        root.addWidget(self._build_test_card())
        root.addStretch(1)
        self._refresh_ports()
        self._show_state(self._home.snapshot())

    # --- layout ---

    def _build_house_card(self) -> GlassCard:
        card = GlassCard()
        layout = QVBoxLayout(card)
        layout.setContentsMargins(20, 14, 20, 16)
        layout.setSpacing(10)
        caption = QLabel("Ngôi nhà mô phỏng")
        caption.setObjectName("caption")
        layout.addWidget(caption)
        grid = QGridLayout()
        grid.setSpacing(8)
        self._tiles: dict[str, QLabel] = {}
        names = [(f"light_{room}", f"Đèn {room.lower()}") for room in ROOMS]
        names += [("fan", "Quạt"), ("door", "Cửa"), ("curtain", "Rèm"), ("temp", "Nhiệt độ")]
        for position, (key, title) in enumerate(names):
            tile = QLabel(title)
            tile.setWordWrap(True)
            tile.setMinimumWidth(80)
            tile.setMinimumHeight(54)
            self._tiles[key] = tile
            grid.addWidget(tile, position // 3, position % 3)
        layout.addLayout(grid)
        return card

    def _build_link_card(self) -> GlassCard:
        card = GlassCard()
        layout = QVBoxLayout(card)
        layout.setContentsMargins(20, 14, 20, 16)
        layout.setSpacing(8)
        caption = QLabel("Nối với Center S31 (USB-C to UART, 115200, Node ID02)")
        caption.setObjectName("caption")
        caption.setWordWrap(True)
        self._port_combo = QComboBox()
        self._port_combo.setMinimumWidth(120)
        row = QHBoxLayout()
        self._refresh_button = MetalButton("Làm mới cổng", "black", height=44)
        self._refresh_button.clicked.connect(self._refresh_ports)
        self._start_button = MetalButton("Chạy Node giả", "white", height=44)
        self._start_button.clicked.connect(self._start_node)
        self._stop_button = MetalButton("Dừng", "black", height=44)
        self._stop_button.clicked.connect(self._stop_node)
        self._stop_button.setEnabled(False)
        for button in (self._refresh_button, self._start_button, self._stop_button):
            row.addWidget(button, 1)
        layout.addWidget(caption)
        layout.addWidget(self._port_combo)
        layout.addLayout(row)
        return card

    def _build_test_card(self) -> GlassCard:
        card = GlassCard()
        layout = QVBoxLayout(card)
        layout.setContentsMargins(20, 14, 20, 16)
        layout.setSpacing(8)
        caption = QLabel("Lệnh thử (không cần board)")
        caption.setObjectName("caption")
        self._command_edit = QLineEdit(str(self._values.get("last_command", "LIGHT BEDROOM ON")))
        self._command_edit.returnPressed.connect(self._run_test_command)
        run_button = MetalButton("Chạy lệnh thử", "black", height=44)
        run_button.clicked.connect(self._run_test_command)
        layout.addWidget(caption)
        layout.addWidget(self._command_edit)
        layout.addWidget(run_button)
        return card

    # --- ToolPanel contract ---

    def collect_settings(self) -> None:
        self._values["last_command"] = self._command_edit.text().strip()

    def shutdown(self) -> None:
        self._stop_node()
        if self._worker is not None:
            self._worker.wait(3000)

    def run_command(self, name: str, arguments: list[str]) -> None:
        if name == "ports":
            self._refresh_ports()
            self._log.info("\n".join(self._ports) or "Không thấy cổng COM nào")
        elif name == "start":
            if arguments:
                self._select_port(arguments[0])
            self._start_node()
        elif name == "stop":
            self._stop_node()
        elif name == "cmd":
            if not arguments:
                raise ValueError("Thiếu lệnh. Ví dụ: home cmd LIGHT BEDROOM ON")
            self._command_edit.setText(" ".join(arguments))
            self._run_test_command()
        elif name == "state":
            self._log.info(self._describe_state(self._home.snapshot()))
        else:
            raise ValueError(f"Tool home không có lệnh '{name}'. Gõ home help để xem danh sách.")

    # --- one code path for buttons and typed commands ---

    def _refresh_ports(self) -> None:
        from features import list_serial_ports
        self._ports = list_serial_ports()
        self._port_combo.clear()
        self._port_combo.addItems(self._ports)

    def _select_port(self, port_name: str) -> None:
        for index, entry in enumerate(self._ports):
            if entry.split(" - ")[0].upper() == port_name.upper():
                self._port_combo.setCurrentIndex(index)
                return
        raise ValueError(f"Không thấy cổng {port_name}. Gõ home ports để xem danh sách.")

    def _start_node(self) -> None:
        if self._worker is not None and self._worker.isRunning():
            raise ValueError("Node giả đang chạy, gõ home stop trước.")
        entry = self._port_combo.currentText()
        if not entry:
            raise ValueError("Chưa có cổng COM. Cắm board S31 rồi bấm Làm mới cổng.")
        worker = FakeNodeWorker(entry.split(" - ")[0], DEFAULT_BAUD, DEFAULT_NODE_ID, self._home)
        worker.event_text.connect(self._log.info)
        worker.state_changed.connect(self._show_state)
        worker.node_failed.connect(self._log.error)
        worker.finished.connect(lambda: self._set_running(False))
        self._worker = worker
        self._set_running(True)
        worker.start()

    def _stop_node(self) -> None:
        if self._worker is not None and self._worker.isRunning():
            self._worker.control.stop.set()

    def _run_test_command(self) -> None:
        from features import apply_text_command
        text = self._command_edit.text().strip()
        try:
            self._log.info(apply_text_command(self._home, text))
        except ValueError as error:
            self._log.error(str(error))
            return
        self._show_state(self._home.snapshot())

    def _set_running(self, running: bool) -> None:
        self._start_button.setEnabled(not running)
        self._stop_button.setEnabled(running)
        self._refresh_button.setEnabled(not running)

    # --- house drawing ---

    def _show_state(self, snapshot: dict) -> None:
        for room in ROOMS:
            self._paint_tile(self._tiles[f"light_{room}"], f"Đèn {room.lower()}", "sáng" if snapshot["lights"][room] else "tắt",
                             snapshot["lights"][room])
        self._paint_tile(self._tiles["fan"], "Quạt", "chạy" if snapshot["fan_on"] else "tắt", snapshot["fan_on"])
        self._paint_tile(self._tiles["door"], "Cửa", "khoá" if snapshot["door_locked"] else "mở", not snapshot["door_locked"])
        self._paint_tile(self._tiles["curtain"], "Rèm", "mở" if snapshot["curtain_open"] else "đóng", snapshot["curtain_open"])
        self._paint_tile(self._tiles["temp"], "Nhiệt độ", f"{snapshot['temperature_tenths'] / 10:.1f} °C", False)

    @staticmethod
    def _paint_tile(tile: QLabel, title: str, state: str, active: bool) -> None:
        tile.setText(f"{title}\n{state}")
        background = "rgba(255,255,255,0.88)" if active else "rgba(255,255,255,0.08)"
        color = "#1D2128" if active else "#EEF1F6"
        tile.setStyleSheet(f"background:{background}; color:{color}; border-radius:10px; padding:6px 10px; font-weight:600;")

    @staticmethod
    def _describe_state(snapshot: dict) -> str:
        lights = ", ".join(f"{room.lower()}={'sáng' if on else 'tắt'}" for room, on in snapshot["lights"].items())
        return (f"Đèn: {lights} | quạt={'chạy' if snapshot['fan_on'] else 'tắt'} | "
                f"cửa={'khoá' if snapshot['door_locked'] else 'mở'} | rèm={'mở' if snapshot['curtain_open'] else 'đóng'} | "
                f"nhiệt độ={snapshot['temperature_tenths'] / 10:.1f} °C")
