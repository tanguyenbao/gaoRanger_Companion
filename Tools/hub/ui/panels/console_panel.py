"""Tool 'console': send commands to the board and show the answer, over its USB-C port (console) or over Wi-Fi (LAN link)."""
from __future__ import annotations

import re

from PySide6.QtWidgets import QCheckBox, QComboBox, QHBoxLayout, QLabel, QLineEdit, QPlainTextEdit, QVBoxLayout, QWidget

from ui.panels.base import ToolCommand, ToolContext, ToolPanel
from ui.theme import MONO_FONTS
from ui.widgets import GlassCard, MetalButton
from ui.worker import CallWorker, ConsoleWorker

CONSOLE_COMMANDS = (
    ToolCommand("mode", "mode usb|wifi", "chọn đường gửi: cáp USB-C hay Wi-Fi"),
    ToolCommand("ports", "ports", "(USB) liệt kê cổng COM"),
    ToolCommand("open", "open [COM]", "(USB) mở cổng COM của board (mặc định cổng đang chọn)"),
    ToolCommand("close", "close", "(USB) đóng cổng"),
    ToolCommand("find", "find", "(Wi-Fi) tìm board trên mạng LAN bằng UDP"),
    ToolCommand("connect", "connect <ip>", "(Wi-Fi) đặt địa chỉ IP của board"),
    ToolCommand("send", "send <lệnh>", "gửi một lệnh tới board, ví dụ: send audio level 5"),
)

USB_MODE = "USB (cáp USB-C)"
WIFI_MODE = "Wi-Fi (mạng LAN)"
QUICK_COMMANDS = ("audio level 5", "audio status", "wake status", "gemini status", "selftest")
MAX_OUTPUT_LINES = 3000
SYSTEM_LOG_LINE = re.compile(r"^[IWED] \(\d+\) ")      # ESP-IDF log lines: `I (1234) tag: text`


class ConsolePanel(ToolPanel):
    def __init__(self, context: ToolContext) -> None:
        super().__init__()
        self._log = context.log
        self._values = context.settings.tool_values.setdefault("console", {})
        self._ports: list[str] = []
        self._usb_worker: ConsoleWorker | None = None
        self._wifi_worker: CallWorker | None = None

        root = QVBoxLayout(self)
        root.setContentsMargins(0, 0, 0, 0)
        root.setSpacing(14)

        link_card = GlassCard()
        link_layout = QVBoxLayout(link_card)
        link_layout.setContentsMargins(20, 14, 20, 16)
        link_layout.setSpacing(8)
        caption = QLabel("Đường gửi lệnh")
        caption.setObjectName("caption")
        self._mode_combo = QComboBox()
        self._mode_combo.addItems([USB_MODE, WIFI_MODE])
        self._mode_combo.setCurrentText(str(self._values.get("mode", USB_MODE)))
        link_layout.addWidget(caption)
        link_layout.addWidget(self._mode_combo)

        self._usb_group = QWidget()
        usb_layout = QVBoxLayout(self._usb_group)
        usb_layout.setContentsMargins(0, 0, 0, 0)
        usb_layout.setSpacing(8)
        self._port_combo = QComboBox()
        self._port_combo.setMinimumWidth(120)
        self._refresh_button = MetalButton("Làm mới", "black", height=40)
        self._refresh_button.clicked.connect(self._refresh_ports)
        self._open_button = MetalButton("Mở cổng", "white", height=44)
        self._open_button.clicked.connect(lambda: self._try(self._open_port))
        self._close_button = MetalButton("Đóng cổng", "black", height=40)
        self._close_button.clicked.connect(self._close_port)
        for widget in (self._port_combo, self._refresh_button, self._open_button, self._close_button):
            usb_layout.addWidget(widget)
        link_layout.addWidget(self._usb_group)

        self._wifi_group = QWidget()
        wifi_layout = QVBoxLayout(self._wifi_group)
        wifi_layout.setContentsMargins(0, 0, 0, 0)
        wifi_layout.setSpacing(8)
        self._host_edit = QLineEdit(str(self._values.get("host", "")))
        self._host_edit.setPlaceholderText("IP của board, ví dụ 192.168.1.17")
        self._find_button = MetalButton("Tìm board", "black", height=44)
        self._find_button.clicked.connect(lambda: self._try(self._find_boards))
        wifi_layout.addWidget(self._host_edit)
        wifi_layout.addWidget(self._find_button)
        link_layout.addWidget(self._wifi_group)
        root.addWidget(link_card)

        send_card = GlassCard()
        send_layout = QVBoxLayout(send_card)
        send_layout.setContentsMargins(20, 14, 20, 16)
        send_layout.setSpacing(8)
        send_caption = QLabel("Lệnh gửi tới board (qua Wi-Fi board chỉ hiểu: gemini ..., audio ..., wake ...)")
        send_caption.setObjectName("caption")
        send_caption.setWordWrap(True)
        self._command_edit = QLineEdit(str(self._values.get("last_command", "audio level 5")))
        self._command_edit.returnPressed.connect(lambda: self._try(self._send_typed_command))
        self._send_button = MetalButton("Gửi", "white", height=44)
        self._send_button.clicked.connect(lambda: self._try(self._send_typed_command))
        send_layout.addWidget(send_caption)
        send_layout.addWidget(self._command_edit)
        send_layout.addWidget(self._send_button)
        quick_row = QHBoxLayout()
        self._quick_buttons: list[MetalButton] = []
        for command in QUICK_COMMANDS:
            button = MetalButton(command, "black", height=34, radius=12.0, point_size=9.5)
            button.clicked.connect(lambda _checked=False, text=command: self._try(self._send, text))
            quick_row.addWidget(button)
            self._quick_buttons.append(button)
        send_layout.addLayout(quick_row)
        root.addWidget(send_card)

        self._hide_system_log = QCheckBox("Ẩn log hệ thống (I/W/E), chỉ hiện kết quả lệnh (chỉ có ở đường USB)")
        self._hide_system_log.setChecked(bool(self._values.get("hide_system_log", False)))
        root.addWidget(self._hide_system_log)
        self._output = QPlainTextEdit()
        self._output.setReadOnly(True)
        self._output.setMaximumBlockCount(MAX_OUTPUT_LINES)
        self._output.setStyleSheet(f"QPlainTextEdit {{ font-family: {MONO_FONTS}; font-size: 12px; color: #C9D0DA; }}")
        root.addWidget(self._output, 1)

        self._mode_combo.currentTextChanged.connect(lambda _text: self._update_controls())
        self._refresh_ports()
        self._update_controls()

    # --- ToolPanel contract ---

    def collect_settings(self) -> None:
        self._values["last_command"] = self._command_edit.text().strip()
        self._values["hide_system_log"] = self._hide_system_log.isChecked()
        self._values["mode"] = self._mode_combo.currentText()
        self._values["host"] = self._host_edit.text().strip()
        entry = self._port_combo.currentText()
        if entry:
            self._values["port"] = entry.split(" - ")[0]

    def shutdown(self) -> None:
        self._close_port()
        for worker in (self._usb_worker, self._wifi_worker):
            if worker is not None:
                worker.wait(3000)

    def run_command(self, name: str, arguments: list[str]) -> None:
        if name == "mode":
            if len(arguments) != 1 or arguments[0].lower() not in ("usb", "wifi"):
                raise ValueError("Dùng: console mode usb  hoặc  console mode wifi")
            self._mode_combo.setCurrentText(USB_MODE if arguments[0].lower() == "usb" else WIFI_MODE)
        elif name == "ports":
            self._refresh_ports()
            self._log.info("Cổng COM:\n" + ("\n".join(self._ports) or "(không có)"))
        elif name == "open":
            if arguments:
                self._select_port(arguments[0])
            self._mode_combo.setCurrentText(USB_MODE)
            self._open_port()
        elif name == "close":
            self._close_port()
        elif name == "find":
            self._mode_combo.setCurrentText(WIFI_MODE)
            self._find_boards()
        elif name == "connect":
            if not arguments:
                raise ValueError("Dùng: console connect <ip>")
            self._mode_combo.setCurrentText(WIFI_MODE)
            self._host_edit.setText(arguments[0])
        elif name == "send":
            if not arguments:
                raise ValueError("Thiếu lệnh. Ví dụ: console send audio level 5")
            self._send(" ".join(arguments))
        else:
            raise ValueError(f"Tool console không có lệnh '{name}'. Gõ console help để xem danh sách.")

    # --- one code path for buttons and typed commands ---

    def _try(self, action, *arguments) -> None:
        """Button handlers: show the reason in the log instead of raising inside a Qt slot."""
        try:
            action(*arguments)
        except ValueError as error:
            self._log.error(str(error))

    def _is_wifi(self) -> bool:
        return self._mode_combo.currentText() == WIFI_MODE

    def _usb_open(self) -> bool:
        return self._usb_worker is not None and self._usb_worker.isRunning()

    def _wifi_busy(self) -> bool:
        return self._wifi_worker is not None and self._wifi_worker.isRunning()

    def _update_controls(self) -> None:
        wifi = self._is_wifi()
        self._usb_group.setVisible(not wifi)
        self._wifi_group.setVisible(wifi)
        usb_open = self._usb_open()
        self._open_button.setEnabled(not usb_open)
        self._close_button.setEnabled(usb_open)
        self._refresh_button.setEnabled(not usb_open)
        self._port_combo.setEnabled(not usb_open)
        self._find_button.setEnabled(not self._wifi_busy())
        can_send = (not self._wifi_busy()) if wifi else usb_open
        self._send_button.setEnabled(can_send)
        for button in self._quick_buttons:
            button.setEnabled(can_send)

    # --- USB ---

    def _refresh_ports(self) -> None:
        from features import list_console_ports
        self._ports = list_console_ports()
        self._port_combo.clear()
        self._port_combo.addItems(self._ports)
        saved = str(self._values.get("port", ""))
        if saved:
            self._select_port(saved, must_exist=False)

    def _select_port(self, port_name: str, must_exist: bool = True) -> None:
        for index, entry in enumerate(self._ports):
            if entry.split(" - ")[0].upper() == port_name.upper():
                self._port_combo.setCurrentIndex(index)
                return
        if must_exist:
            raise ValueError(f"Không thấy cổng {port_name}. Gõ console ports để xem danh sách.")

    def _open_port(self) -> None:
        if self._usb_open():
            raise ValueError("Cổng đang mở, gõ console close trước.")
        entry = self._port_combo.currentText()
        if not entry:
            raise ValueError("Chưa có cổng COM. Cắm cáp USB-C vào board rồi bấm Làm mới.")
        worker = ConsoleWorker(entry.split(" - ")[0])
        worker.line_received.connect(self._show_line)
        worker.session_failed.connect(self._on_failed)
        worker.finished.connect(self._update_controls)
        self._usb_worker = worker
        worker.start()
        self._update_controls()

    def _close_port(self) -> None:
        if self._usb_open():
            self._usb_worker.control.stop.set()

    # --- Wi-Fi ---

    def _find_boards(self) -> None:
        if self._wifi_busy():
            raise ValueError("Đang có việc Wi-Fi chạy, đợi xong rồi thử lại.")
        from features import find_console_boards
        self._show_line("-- đang tìm board trên mạng (2 giây)...")
        self._launch_wifi(CallWorker(find_console_boards), self._on_boards_found)

    def _on_boards_found(self, hosts: list[str]) -> None:
        if not hosts:
            self._show_line("-- không thấy board nào. Board đã vào Wi-Fi chưa, PC cùng mạng LAN chưa?")
            return
        self._host_edit.setText(hosts[0])
        self._show_line(f"-- thấy board: {', '.join(hosts)} (đã điền {hosts[0]})")

    def _send_wifi(self, text: str) -> None:
        host = self._host_edit.text().strip()
        if not host:
            raise ValueError("Chưa có IP board. Bấm Tìm board hoặc gõ console connect <ip>.")
        if self._wifi_busy():
            raise ValueError("Đang đợi board trả lời lệnh trước, chờ chút.")
        from features import send_wifi_line
        self._show_line(f">>> {text}")
        self._launch_wifi(CallWorker(send_wifi_line, host, text), self._on_wifi_answer)

    def _on_wifi_answer(self, lines: list[str]) -> None:
        for line in lines:
            self._show_line(line)

    def _launch_wifi(self, worker: CallWorker, on_result) -> None:
        self._wifi_worker = worker
        worker.call_result.connect(on_result)
        worker.call_failed.connect(self._on_failed)
        worker.finished.connect(self._update_controls)
        worker.start()
        self._update_controls()

    # --- sending ---

    def _send_typed_command(self) -> None:
        self._send(self._command_edit.text().strip())

    def _send(self, text: str) -> None:
        if not text:
            raise ValueError("Lệnh rỗng.")
        if self._is_wifi():
            self._send_wifi(text)
            return
        if not self._usb_open():
            raise ValueError("Cổng chưa mở. Bấm Mở cổng (hoặc gõ console open).")
        self._show_line(f">>> {text}")
        self._usb_worker.send(text)

    def _show_line(self, line: str) -> None:
        if self._hide_system_log.isChecked() and SYSTEM_LOG_LINE.match(line):
            return
        self._output.appendPlainText(line)

    def _on_failed(self, message: str) -> None:
        self._log.error(f"Console lỗi: {message}")
        self._output.appendPlainText(f"-- lỗi: {message}")
