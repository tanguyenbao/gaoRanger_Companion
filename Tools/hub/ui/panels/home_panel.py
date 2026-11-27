"""Tool 'home': smart-home simulator (3D house) whose hub is the ESP32-S3-AUDIO-Board, reached over Wi-Fi (or UART)."""
from __future__ import annotations

from PySide6.QtWidgets import QFrame, QHBoxLayout, QLabel, QLineEdit, QScrollArea, QSpinBox, QVBoxLayout, QWidget

from core.home_model import ROOMS, HomeModel
from ui.house3d.house_view import HouseView
from ui.panels.base import ToolCommand, ToolContext, ToolPanel
from ui.widgets import GlassCard, MetalButton
from ui.worker import FakeNodeWorker

HOME_COMMANDS = (
    ToolCommand("ports", "ports", "hiện địa chỉ IP của PC (Center tự tìm PC qua UDP)"),
    ToolCommand("start", "start", "chạy Node giả (Center nối vào PC qua Wi-Fi)"),
    ToolCommand("stop", "stop", "dừng Node giả"),
    ToolCommand("cmd", "cmd <lệnh>", "chạy lệnh thử, ví dụ: cmd LIGHT BEDROOM ON"),
    ToolCommand("state", "state", "in trạng thái ngôi nhà"),
)

DEFAULT_NODE_ID = 2
SIDEBAR_WIDTH = 270


class HomePanel(ToolPanel):
    def __init__(self, context: ToolContext) -> None:
        super().__init__()
        self._log = context.log
        self._values = context.settings.tool_values.setdefault("home", {})
        self._home = HomeModel()
        self._worker: FakeNodeWorker | None = None

        # House in the middle, controls in a sidebar on the right that can be hidden.
        root = QHBoxLayout(self)
        root.setContentsMargins(0, 0, 0, 0)
        root.setSpacing(14)

        centre = QVBoxLayout()
        centre.setSpacing(8)
        toggle_row = QHBoxLayout()
        toggle_row.addStretch(1)
        self._sidebar_toggle = MetalButton("Ẩn điều khiển ▸", "black", height=34, radius=12.0, point_size=9.5)
        self._sidebar_toggle.setMinimumWidth(150)
        self._sidebar_toggle.clicked.connect(self._toggle_sidebar)
        toggle_row.addWidget(self._sidebar_toggle)
        centre.addLayout(toggle_row)

        house_card = GlassCard()
        house_layout = QVBoxLayout(house_card)
        house_layout.setContentsMargins(8, 8, 8, 8)
        self._house_view = HouseView()
        for error in self._house_view.load_errors():
            self._log.error(f"Nhà 3D: {error}")
        house_layout.addWidget(self._house_view)
        centre.addWidget(house_card, 1)
        root.addLayout(centre, 1)

        sidebar_content = QWidget()
        sidebar_layout = QVBoxLayout(sidebar_content)
        sidebar_layout.setContentsMargins(0, 0, 0, 0)
        sidebar_layout.setSpacing(14)
        sidebar_layout.addWidget(self._build_link_card())
        sidebar_layout.addWidget(self._build_test_card())
        sidebar_layout.addStretch(1)
        self._sidebar = QScrollArea()
        self._sidebar.setWidgetResizable(True)
        self._sidebar.setFrameShape(QFrame.Shape.NoFrame)
        self._sidebar.setFixedWidth(SIDEBAR_WIDTH)
        self._sidebar.setStyleSheet("QScrollArea { background: transparent; } QScrollArea > QWidget > QWidget { background: transparent; }")
        self._sidebar.setWidget(sidebar_content)
        root.addWidget(self._sidebar)

        self._set_sidebar_visible(bool(self._values.get("sidebar_visible", True)))
        self._refresh_address()
        self._show_state(self._home.snapshot())

    # --- layout ---

    def _build_link_card(self) -> GlassCard:
        card = GlassCard()
        layout = QVBoxLayout(card)
        layout.setContentsMargins(20, 14, 20, 16)
        layout.setSpacing(8)
        caption = QLabel("Nối với Center (Node ID02)")
        caption.setObjectName("caption")
        self._tcp_port_spin = QSpinBox()
        self._tcp_port_spin.setRange(1024, 65535)
        from features import default_wifi_port
        self._tcp_port_spin.setValue(int(self._values.get("tcp_port", default_wifi_port())))
        self._address_label = QLabel("")
        self._address_label.setObjectName("caption")
        self._address_label.setWordWrap(True)
        row = QVBoxLayout()
        row.setSpacing(8)
        self._refresh_button = MetalButton("Làm mới", "black", height=44)
        self._refresh_button.clicked.connect(self._refresh_address)
        self._start_button = MetalButton("Chạy Node giả", "white", height=44)
        self._start_button.clicked.connect(self._start_node)
        self._stop_button = MetalButton("Dừng", "black", height=44)
        self._stop_button.clicked.connect(self._stop_node)
        self._stop_button.setEnabled(False)
        for button in (self._refresh_button, self._start_button, self._stop_button):
            row.addWidget(button)
        layout.addWidget(caption)
        layout.addWidget(self._tcp_port_spin)
        layout.addWidget(self._address_label)
        layout.addLayout(row)
        self._refresh_address()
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
        self._values["tcp_port"] = self._tcp_port_spin.value()
        self._values["sidebar_visible"] = self._sidebar.isVisibleTo(self)

    def shutdown(self) -> None:
        self._stop_node()
        if self._worker is not None:
            self._worker.wait(3000)

    def run_command(self, name: str, arguments: list[str]) -> None:
        if name == "ports":
            self._refresh_address()
            from features import list_local_addresses
            self._log.info("IP của PC: " + (", ".join(list_local_addresses()) or "(không thấy)"))
        elif name == "start":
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

    def _toggle_sidebar(self) -> None:
        self._set_sidebar_visible(not self._sidebar.isVisibleTo(self))

    def _set_sidebar_visible(self, visible: bool) -> None:
        self._sidebar.setVisible(visible)
        self._sidebar_toggle.setText("Ẩn điều khiển ▸" if visible else "◂ Hiện điều khiển")

    def _refresh_address(self) -> None:
        from features import list_local_addresses
        addresses = list_local_addresses()
        self._address_label.setText(
            "PC có IP: " + ", ".join(addresses) + ". Center tự tìm PC qua UDP, hoặc nối thẳng tới IP:cổng này."
            if addresses else "Không thấy địa chỉ IP của PC. Kiểm tra mạng."
        )

    def _start_node(self) -> None:
        if self._worker is not None and self._worker.isRunning():
            raise ValueError("Node giả đang chạy, gõ home stop trước.")
        from features import open_wifi_link
        tcp_port = self._tcp_port_spin.value()
        link_name = f"Wi-Fi, TCP cổng {tcp_port}"
        open_link = lambda: open_wifi_link(tcp_port)  # noqa: E731
        worker = FakeNodeWorker(open_link, link_name, DEFAULT_NODE_ID, self._home)
        worker.event_text.connect(self._on_node_event)
        worker.state_changed.connect(self._show_state)
        worker.node_failed.connect(self._on_node_failed)
        worker.finished.connect(lambda: self._set_running(False))
        self._worker = worker
        self._set_running(True)
        self._house_view.bridge.update_link_text(f"Đang chờ Center ({link_name})")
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

    def _on_node_event(self, text: str) -> None:
        self._log.info(text)
        if text.startswith(("Center đã", "Mất kết nối", "Node giả đã dừng")):
            self._house_view.bridge.update_link_text(text)

    def _on_node_failed(self, text: str) -> None:
        self._log.error(text)
        self._house_view.bridge.update_link_text("Lỗi: " + text)

    def _set_running(self, running: bool) -> None:
        self._start_button.setEnabled(not running)
        self._stop_button.setEnabled(running)
        self._refresh_button.setEnabled(not running)

    def _show_state(self, snapshot: dict) -> None:
        self._house_view.bridge.update_state(snapshot)

    @staticmethod
    def _describe_state(snapshot: dict) -> str:
        lights = ", ".join(f"{room.lower()}={'sáng' if snapshot['lights'][room] else 'tắt'}" for room in ROOMS)
        return (f"Đèn: {lights} | quạt={'chạy' if snapshot['fan_on'] else 'tắt'} | "
                f"cửa={'khoá' if snapshot['door_locked'] else 'mở'} | rèm={'mở' if snapshot['curtain_open'] else 'đóng'} | "
                f"nhiệt độ={snapshot['temperature_tenths'] / 10:.1f} °C")
