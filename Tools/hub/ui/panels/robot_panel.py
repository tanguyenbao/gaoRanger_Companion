"""Tool 'robot': a simulated Node (ID02) that is a 6R robot arm. The Center drives it exactly like the smart home:
it reads the robot's help text (the codebook) and sends text commands, to turn single joints or to play chess / xiangqi.
"""
from __future__ import annotations

import time
from collections.abc import Callable

from PySide6.QtCore import QObject, QTimer, Qt, Signal
from PySide6.QtWidgets import (QComboBox, QDoubleSpinBox, QFrame, QHBoxLayout, QLabel, QLineEdit, QScrollArea, QSlider,
                               QSpinBox, QVBoxLayout, QWidget)

from core.arm_model import ARM_JOINT_LIMITS_DEG, ARM_JOINT_NAMES
from core.robot_help import ROBOT_HELP
from features import (CHESS_ARM_GAME_TYPES, CHESS_ARM_ROBOT_SIDES, ChessArmController, RobotNode,
                      apply_robot_text_command)
from ui.panels.base import ToolCommand, ToolContext, ToolPanel
from ui.robot3d.viewport import SceneViewport
from ui.theme import MONO_FONTS
from ui.widgets import GlassCard, MetalButton
from ui.worker import FakeNodeWorker

ROBOT_COMMANDS = (
    ToolCommand("ports", "ports", "liệt kê cổng COM và địa chỉ IP của PC"),
    ToolCommand("start", "start [wifi|<cổng COM>]", "chạy Node robot (mặc định Wi-Fi, Center nối vào PC)"),
    ToolCommand("stop", "stop", "dừng Node robot"),
    ToolCommand("cmd", "cmd <lệnh>", "chạy lệnh thử, ví dụ: cmd JOINT BASE 45  |  cmd MOVE e2e4"),
    ToolCommand("state", "state", "in trạng thái ván cờ và các khớp"),
)

UART_BAUD = 115200
DEFAULT_NODE_ID = 2
WIFI_MODE = "Wi-Fi (Center nối vào PC)"
UART_MODE = "UART (USB-C to UART)"
SIDEBAR_WIDTH = 290
TICK_MS = 33
_MONO_STYLE = f"QLabel {{ font-family: {MONO_FONTS}; font-size: 12px; color: #C9D0DA; }}"


class _UiPoster(QObject):
    """Lets other threads (the Node thread, the engine thread) run a function on the UI thread."""

    _call = Signal(object)

    def __init__(self) -> None:
        super().__init__()
        self._call.connect(lambda function: function(), Qt.ConnectionType.QueuedConnection)

    def post(self, function: Callable[[], None]) -> None:
        self._call.emit(function)


class RobotPanel(ToolPanel):
    def __init__(self, context: ToolContext) -> None:
        super().__init__()
        self._log = context.log
        self._values = context.settings.tool_values.setdefault("robot", {})
        self._poster = _UiPoster()
        self.controller = ChessArmController(self._poster.post, context.log.info)
        self._node = RobotNode(self.controller, self._poster.post)
        self._worker: FakeNodeWorker | None = None
        self._ports: list[str] = []
        self._last_texts: tuple = ()

        root = QHBoxLayout(self)
        root.setContentsMargins(0, 0, 0, 0)
        root.setSpacing(14)

        centre = QVBoxLayout()
        centre.setSpacing(8)
        centre.addLayout(self._build_header())
        view_card = GlassCard()
        view_layout = QVBoxLayout(view_card)
        view_layout.setContentsMargins(8, 8, 8, 8)
        self._viewport = SceneViewport(self.controller.chess_arm_scene)
        self._viewport.clicked.connect(self._on_viewport_click)
        view_layout.addWidget(self._viewport)
        centre.addWidget(view_card, 1)
        root.addLayout(centre, 1)

        sidebar_content = QWidget()
        sidebar_layout = QVBoxLayout(sidebar_content)
        sidebar_layout.setContentsMargins(0, 0, 0, 0)
        sidebar_layout.setSpacing(14)
        sidebar_layout.addWidget(self._build_link_card())
        sidebar_layout.addWidget(self._build_joint_card())
        sidebar_layout.addWidget(self._build_game_card())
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

        self.controller.state_listener = self._sync_from_controller
        self._speed_slider.setValue(int(self._values.get("speed", 100)))
        self._refresh_ports()
        self._clock = time.perf_counter()
        self._timer = QTimer(self)
        self._timer.timeout.connect(self._on_tick)
        self._timer.start(TICK_MS)
        self._refresh_readouts()

    # --- layout ---

    @staticmethod
    def _card(title: str) -> tuple[GlassCard, QVBoxLayout]:
        card = GlassCard()
        layout = QVBoxLayout(card)
        layout.setContentsMargins(20, 14, 20, 16)
        layout.setSpacing(8)
        heading = QLabel(title)
        heading.setObjectName("caption")
        layout.addWidget(heading)
        return card, layout

    def _build_header(self) -> QHBoxLayout:
        header = QHBoxLayout()
        game_caption = QLabel("Cờ")
        game_caption.setObjectName("caption")
        self._game_type_combo = QComboBox()
        self._game_type_combo.addItems(CHESS_ARM_GAME_TYPES)
        self._game_type_combo.setToolTip("Bàn cờ trên bàn. Đổi sẽ bắt đầu ván mới ở thế ban đầu.")
        self._game_type_combo.currentTextChanged.connect(self._on_game_type_changed)
        self._status = QLabel("")
        self._status.setObjectName("status")
        self._status.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
        self._sidebar_toggle = MetalButton("Ẩn điều khiển ▸", "black", height=34, radius=12.0, point_size=9.5)
        self._sidebar_toggle.setMinimumWidth(150)
        self._sidebar_toggle.clicked.connect(self._toggle_sidebar)
        header.addWidget(game_caption)
        header.addWidget(self._game_type_combo)
        header.addWidget(self._status, 1)
        header.addWidget(self._sidebar_toggle)
        return header

    def _build_link_card(self) -> GlassCard:
        card, layout = self._card("Nối với Center (Node ID02)")
        self._mode_combo = QComboBox()
        self._mode_combo.addItems([WIFI_MODE, UART_MODE])
        self._mode_combo.setCurrentText(str(self._values.get("mode", WIFI_MODE)))
        self._mode_combo.currentTextChanged.connect(self._mode_changed)
        self._port_combo = QComboBox()
        self._tcp_port_spin = QSpinBox()
        self._tcp_port_spin.setRange(1024, 65535)
        from features import default_wifi_port
        self._tcp_port_spin.setValue(int(self._values.get("tcp_port", default_wifi_port())))
        self._address_label = QLabel("")
        self._address_label.setObjectName("caption")
        self._address_label.setWordWrap(True)
        self._refresh_button = MetalButton("Làm mới", "black", height=40)
        self._refresh_button.clicked.connect(self._refresh_ports)
        self._start_button = MetalButton("Chạy Node robot", "white", height=44)
        self._start_button.clicked.connect(self._start_node)
        self._stop_button = MetalButton("Dừng", "black", height=40)
        self._stop_button.clicked.connect(self._stop_node)
        self._stop_button.setEnabled(False)
        for widget in (self._mode_combo, self._tcp_port_spin, self._port_combo, self._address_label,
                       self._refresh_button, self._start_button, self._stop_button):
            layout.addWidget(widget)
        note = QLabel("Nhà thông minh và robot dùng chung cổng, chỉ chạy một Node một lúc.")
        note.setObjectName("caption")
        note.setWordWrap(True)
        layout.addWidget(note)
        self._mode_changed(self._mode_combo.currentText())
        return card

    def _build_joint_card(self) -> GlassCard:
        card, layout = self._card("Tay robot - từng khớp")
        speed_row = QHBoxLayout()
        speed_caption = QLabel("Tốc độ")
        speed_caption.setObjectName("caption")
        self._speed_slider = QSlider(Qt.Orientation.Horizontal)
        self._speed_slider.setRange(20, 300)
        self._speed_slider.setValue(100)
        self._speed_slider.valueChanged.connect(lambda value: setattr(self.controller, "speed", value / 100.0))
        speed_row.addWidget(speed_caption)
        speed_row.addWidget(self._speed_slider, 1)
        layout.addLayout(speed_row)

        self._joint_combo = QComboBox()
        self._joint_combo.addItems(ARM_JOINT_NAMES)
        self._joint_combo.currentIndexChanged.connect(self._joint_choice_changed)
        self._angle_spin = QDoubleSpinBox()
        self._angle_spin.setDecimals(1)
        self._angle_spin.setSuffix(" °")
        turn_button = MetalButton("Quay khớp", "white", height=40)
        turn_button.clicked.connect(self._turn_joint)
        open_button = MetalButton("Mở kẹp", "black", height=36)
        open_button.clicked.connect(lambda: self._run_controller(self.controller.chess_arm_set_gripper, True))
        close_button = MetalButton("Đóng kẹp", "black", height=36)
        close_button.clicked.connect(lambda: self._run_controller(self.controller.chess_arm_set_gripper, False))
        home_button = MetalButton("Về home", "black", height=36)
        home_button.clicked.connect(lambda: self._run_controller(self.controller.chess_arm_go_home))
        for widget in (self._joint_combo, self._angle_spin, turn_button, open_button, close_button, home_button):
            layout.addWidget(widget)
        self._joint_labels: list[QLabel] = []
        for _ in range(6):
            label = QLabel("")
            label.setStyleSheet(_MONO_STYLE)
            layout.addWidget(label)
            self._joint_labels.append(label)
        self._tool_label = QLabel("")
        self._tool_label.setStyleSheet(_MONO_STYLE)
        self._tool_label.setWordWrap(True)
        layout.addWidget(self._tool_label)
        self._joint_choice_changed(0)
        return card

    def _build_game_card(self) -> GlassCard:
        card, layout = self._card("Cờ vua / cờ tướng")
        caption = QLabel("Robot (engine) chơi")
        caption.setObjectName("caption")
        self._side_combo = QComboBox()
        self._side_combo.addItems(CHESS_ARM_ROBOT_SIDES)
        self._side_combo.currentTextChanged.connect(self.controller.chess_arm_set_robot_side)
        self._move_edit = QLineEdit()
        self._move_edit.setPlaceholderText("Nước của bạn: e2e4 hoặc Nf3")
        self._move_edit.returnPressed.connect(self._on_play_move)
        play_button = MetalButton("Đi", "black", height=40)
        play_button.clicked.connect(self._on_play_move)
        robot_button = MetalButton("Robot đi ngay", "black", height=40)
        robot_button.clicked.connect(lambda: self._run_controller(self.controller.chess_arm_play_robot_move))
        new_button = MetalButton("Ván mới", "white", height=44)
        new_button.clicked.connect(self._on_new_game)
        for widget in (caption, self._side_combo, self._move_edit, play_button, robot_button, new_button):
            layout.addWidget(widget)
        return card

    def _build_test_card(self) -> GlassCard:
        card, layout = self._card("Lệnh thử (không cần board)")
        self._command_edit = QLineEdit(str(self._values.get("last_command", "JOINT BASE 45")))
        self._command_edit.returnPressed.connect(self._run_test_command)
        run_button = MetalButton("Chạy lệnh thử", "black", height=40)
        run_button.clicked.connect(self._run_test_command)
        layout.addWidget(self._command_edit)
        layout.addWidget(run_button)
        return card

    # --- ToolPanel contract ---

    def collect_settings(self) -> None:
        self._values["last_command"] = self._command_edit.text().strip()
        self._values["mode"] = self._mode_combo.currentText()
        self._values["tcp_port"] = self._tcp_port_spin.value()
        self._values["speed"] = self._speed_slider.value()
        self._values["sidebar_visible"] = self._sidebar.isVisibleTo(self)

    def shutdown(self) -> None:
        self._timer.stop()
        self._stop_node()
        if self._worker is not None:
            self._worker.wait(3000)

    def run_command(self, name: str, arguments: list[str]) -> None:
        if name == "ports":
            self._refresh_ports()
            from features import list_local_addresses
            self._log.info("Cổng COM:\n" + ("\n".join(self._ports) or "(không có)"))
            self._log.info("IP của PC: " + (", ".join(list_local_addresses()) or "(không thấy)"))
        elif name == "start":
            if arguments and arguments[0].lower() == "wifi":
                self._mode_combo.setCurrentText(WIFI_MODE)
            elif arguments:
                self._mode_combo.setCurrentText(UART_MODE)
                self._select_port(arguments[0])
            self._start_node()
        elif name == "stop":
            self._stop_node()
        elif name == "cmd":
            if not arguments:
                raise ValueError("Thiếu lệnh. Ví dụ: robot cmd JOINT BASE 45")
            self._command_edit.setText(" ".join(arguments))
            self._run_test_command()
        elif name == "state":
            self._log.info(self.controller.chess_arm_status_text())
            for line in self.controller.chess_arm_joint_text():
                self._log.info(line)
            self._log.info(self.controller.chess_arm_tool_text())
        else:
            raise ValueError(f"Tool robot không có lệnh '{name}'. Gõ robot help để xem danh sách.")

    # --- one code path for buttons and typed commands ---

    def _toggle_sidebar(self) -> None:
        self._set_sidebar_visible(not self._sidebar.isVisibleTo(self))

    def _set_sidebar_visible(self, visible: bool) -> None:
        self._sidebar.setVisible(visible)
        self._sidebar_toggle.setText("Ẩn điều khiển ▸" if visible else "◂ Hiện điều khiển")

    def _mode_changed(self, mode: str) -> None:
        wifi = mode == WIFI_MODE
        self._tcp_port_spin.setVisible(wifi)
        self._port_combo.setVisible(not wifi)
        self._refresh_ports()

    def _refresh_ports(self) -> None:
        from features import list_local_addresses, list_serial_ports
        self._ports = list_serial_ports()
        self._port_combo.clear()
        self._port_combo.addItems(self._ports)
        addresses = list_local_addresses()
        self._address_label.setText(
            ("PC có IP: " + ", ".join(addresses) + ". Center tự tìm PC qua UDP, hoặc nối thẳng tới IP:cổng này.")
            if self._mode_combo.currentText() == WIFI_MODE else "Chọn cổng COM của board Center."
        )

    def _select_port(self, port_name: str) -> None:
        for index, entry in enumerate(self._ports):
            if entry.split(" - ")[0].upper() == port_name.upper():
                self._port_combo.setCurrentIndex(index)
                return
        raise ValueError(f"Không thấy cổng {port_name}. Gõ robot ports để xem danh sách.")

    def _start_node(self) -> None:
        if self._worker is not None and self._worker.isRunning():
            raise ValueError("Node robot đang chạy, gõ robot stop trước.")
        from features import open_serial_link, open_wifi_link
        if self._mode_combo.currentText() == WIFI_MODE:
            tcp_port = self._tcp_port_spin.value()
            link_name = f"Wi-Fi, TCP cổng {tcp_port}"
            open_link = lambda: open_wifi_link(tcp_port)  # noqa: E731
        else:
            entry = self._port_combo.currentText()
            if not entry:
                raise ValueError("Chưa có cổng COM. Cắm board Center rồi bấm Làm mới.")
            port_name = entry.split(" - ")[0]
            link_name = f"{port_name} @ {UART_BAUD}"
            open_link = lambda: open_serial_link(port_name, UART_BAUD)  # noqa: E731
        while not self._node.events.empty():   # reports made before this connection are stale
            self._node.events.get_nowait()
        worker = FakeNodeWorker(open_link, link_name, DEFAULT_NODE_ID, self._node, ROBOT_HELP, self._node.events)
        worker.event_text.connect(self._log.info)
        worker.node_failed.connect(self._log.error)
        worker.finished.connect(lambda: self._set_running(False))
        self._worker = worker
        self._set_running(True)
        worker.start()

    def _stop_node(self) -> None:
        if self._worker is not None and self._worker.isRunning():
            self._worker.control.stop.set()

    def _set_running(self, running: bool) -> None:
        self._start_button.setEnabled(not running)
        self._stop_button.setEnabled(running)
        self._refresh_button.setEnabled(not running)
        self._mode_combo.setEnabled(not running)

    def _run_test_command(self) -> None:
        try:
            self._log.info(apply_robot_text_command(self._node, self._command_edit.text().strip()))
        except ValueError as error:
            self._log.error(str(error))
        self._viewport.refresh()

    def _run_controller(self, function, *arguments) -> None:
        """A button that calls the controller; a refusal (arm busy, illegal move) goes to the log."""
        try:
            function(*arguments)
        except ValueError as error:
            self._log.error(str(error))

    def _joint_choice_changed(self, index: int) -> None:
        low, high = ARM_JOINT_LIMITS_DEG[index]
        self._angle_spin.setRange(float(low), float(high))

    def _turn_joint(self) -> None:
        self._run_controller(self.controller.chess_arm_move_joint, self._joint_combo.currentIndex(), self._angle_spin.value())

    def _on_game_type_changed(self, text: str) -> None:
        self.controller.chess_arm_set_game_type(text)
        self._sync_from_controller()

    def _sync_from_controller(self) -> None:
        """Show the game type and robot side the controller holds (a Node command can change them)."""
        is_chess = self.controller.chess_arm_is_chess()
        self._game_type_combo.blockSignals(True)
        self._game_type_combo.setCurrentText(self.controller.game_type)
        self._game_type_combo.blockSignals(False)
        self._side_combo.blockSignals(True)  # no signal: the controller already knows
        self._side_combo.setItemText(1, "White" if is_chess else "Red")
        self._side_combo.setCurrentIndex(CHESS_ARM_ROBOT_SIDES.index(self.controller.robot_side))
        self._side_combo.blockSignals(False)
        self._move_edit.setPlaceholderText("Nước của bạn: e2e4 hoặc Nf3" if is_chess else "Nước của bạn: h2e2 hoặc pháo 2 bình 5")
        self._viewport.refresh()

    def _on_play_move(self) -> None:
        if self.controller.chess_arm_submit_move_text(self._move_edit.text()):
            self._move_edit.clear()

    def _on_viewport_click(self, origin, direction) -> None:
        self.controller.chess_arm_click_ray(origin, direction)
        self._viewport.refresh()

    def _on_new_game(self) -> None:
        self.controller.chess_arm_new_game()
        self._viewport.refresh()

    # --- tick ---

    def _on_tick(self) -> None:
        now = time.perf_counter()
        elapsed, self._clock = now - self._clock, now
        changed = self.controller.chess_arm_tick(min(elapsed, 0.1))
        if not self.isVisible():
            return  # the arm keeps moving while another tool is shown, only the drawing is skipped
        self._viewport.set_fast(self.controller.state == "moving")
        if changed:
            self._viewport.refresh()
        self._refresh_readouts()

    def _refresh_readouts(self) -> None:
        texts = (self.controller.chess_arm_status_text(), *self.controller.chess_arm_joint_text(), self.controller.chess_arm_tool_text())
        if texts == self._last_texts:
            return
        self._last_texts = texts
        self._status.setText(texts[0])
        for label, text in zip(self._joint_labels, texts[1:7]):
            label.setText(text)
        self._tool_label.setText(texts[7])
