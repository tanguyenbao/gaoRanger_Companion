"""Tool 'ble': configure the ESP32-S3-AUDIO-Board Wi-Fi over BLE."""
from __future__ import annotations

from PySide6.QtWidgets import QComboBox, QLabel, QLineEdit, QVBoxLayout

from core.ble_protocol import BleDevice
from ui.panels.base import ToolCommand, ToolContext, ToolPanel
from ui.widgets import GlassCard, MetalButton
from ui.worker import CallWorker

BLE_COMMANDS = (
    ToolCommand("scan", "scan", "quét BLE tìm Center (tên bắt đầu bằng GaoRanger)"),
    ToolCommand("wifi", "wifi <ssid> <mật khẩu>", "gửi Wi-Fi tới Center đang chọn"),
    ToolCommand("status", "status", "đọc trạng thái kết nối Wi-Fi của Center"),
)


class BlePanel(ToolPanel):
    def __init__(self, context: ToolContext) -> None:
        super().__init__()
        self._log = context.log
        self._values = context.settings.tool_values.setdefault("ble", {})
        self._devices: list[BleDevice] = []
        self._worker: CallWorker | None = None

        root = QVBoxLayout(self)
        root.setContentsMargins(0, 0, 0, 0)
        root.setSpacing(14)

        device_card = GlassCard()
        device_layout = QVBoxLayout(device_card)
        device_layout.setContentsMargins(20, 14, 20, 16)
        device_layout.setSpacing(8)
        device_caption = QLabel("Center ESP32-S3-AUDIO-Board (BLE)")
        device_caption.setObjectName("caption")
        self._device_combo = QComboBox()
        self._device_combo.setMinimumWidth(120)
        self._scan_button = MetalButton("Quét BLE", "black", height=44)
        self._scan_button.clicked.connect(self._start_scan)
        device_layout.addWidget(device_caption)
        device_layout.addWidget(self._device_combo)
        device_layout.addWidget(self._scan_button)
        root.addWidget(device_card)

        wifi_card = GlassCard()
        wifi_layout = QVBoxLayout(wifi_card)
        wifi_layout.setContentsMargins(20, 14, 20, 16)
        wifi_layout.setSpacing(8)
        ssid_caption = QLabel("Tên Wi-Fi")
        ssid_caption.setObjectName("caption")
        self._ssid_edit = QLineEdit(str(self._values.get("ssid", "")))
        password_caption = QLabel("Mật khẩu Wi-Fi (không được lưu lại)")
        password_caption.setObjectName("caption")
        self._password_edit = QLineEdit()
        self._password_edit.setEchoMode(QLineEdit.EchoMode.Password)
        wifi_layout.addWidget(ssid_caption)
        wifi_layout.addWidget(self._ssid_edit)
        wifi_layout.addWidget(password_caption)
        wifi_layout.addWidget(self._password_edit)
        root.addWidget(wifi_card)

        self._send_button = MetalButton("Gửi Wi-Fi cho Center", "white", height=52, radius=16.0, point_size=12.0)
        self._send_button.clicked.connect(self._send_wifi)
        self._status_button = MetalButton("Đọc trạng thái", "black", height=44)
        self._status_button.clicked.connect(self._read_status)
        root.addWidget(self._send_button)
        root.addWidget(self._status_button)

        self._status_label = QLabel("Chưa kết nối. Bấm Quét BLE.")
        self._status_label.setObjectName("caption")
        self._status_label.setWordWrap(True)
        root.addWidget(self._status_label)
        root.addStretch(1)

    def collect_settings(self) -> None:
        self._values["ssid"] = self._ssid_edit.text().strip()

    def shutdown(self) -> None:
        if self._worker is not None and self._worker.isRunning():
            self._worker.wait(3000)

    def run_command(self, name: str, arguments: list[str]) -> None:
        if name == "scan":
            self._start_scan()
        elif name == "wifi":
            if len(arguments) < 1:
                raise ValueError("Thiếu tên Wi-Fi. Dùng: ble wifi <ssid> <mật khẩu>")
            self._ssid_edit.setText(arguments[0])
            self._password_edit.setText(" ".join(arguments[1:]))
            self._send_wifi()
        elif name == "status":
            self._read_status()
        else:
            raise ValueError(f"Tool ble không có lệnh '{name}'. Gõ ble help để xem danh sách.")

    # --- one code path for buttons and typed commands ---

    def _start_scan(self) -> None:
        if not self._begin_job("Đang quét BLE (khoảng 6 giây)..."):
            return
        from features import scan_center_devices
        self._launch(CallWorker(scan_center_devices), self._on_scan_done)

    def _send_wifi(self) -> None:
        address = self._selected_address()
        if address is None:
            return
        ssid = self._ssid_edit.text().strip()
        password = self._password_edit.text()
        if not self._begin_job(f"Đang gửi Wi-Fi '{ssid}' tới {address}..."):
            return
        from features import send_wifi_credentials
        self._launch(CallWorker(send_wifi_credentials, address, ssid, password, self._log.info), self._on_wifi_done)

    def _read_status(self) -> None:
        address = self._selected_address()
        if address is None:
            return
        if not self._begin_job("Đang đọc trạng thái..."):
            return
        from features import read_center_status
        self._launch(CallWorker(read_center_status, address), self._on_status_done)

    def _selected_address(self) -> str | None:
        index = self._device_combo.currentIndex()
        if index < 0 or index >= len(self._devices):
            raise ValueError("Chưa chọn Center. Gõ ble scan trước.")
        return self._devices[index].address

    def _begin_job(self, message: str) -> bool:
        if self._worker is not None and self._worker.isRunning():
            raise ValueError("Đang có việc BLE chạy, đợi xong rồi thử lại.")
        self._set_busy(True)
        self._status_label.setText(message)
        self._log.info(message)
        return True

    def _launch(self, worker: CallWorker, on_result) -> None:
        self._worker = worker
        worker.call_result.connect(on_result)
        worker.call_failed.connect(self._on_failed)
        worker.finished.connect(lambda: self._set_busy(False))
        worker.start()

    def _set_busy(self, busy: bool) -> None:
        for button in (self._scan_button, self._send_button, self._status_button):
            button.setEnabled(not busy)

    def _on_scan_done(self, devices: list[BleDevice]) -> None:
        self._devices = devices
        self._device_combo.clear()
        for device in devices:
            self._device_combo.addItem(f"{device.name}  ({device.address}, {device.rssi} dBm)")
        message = f"Tìm thấy {len(devices)} Center." if devices else "Không thấy Center nào. Kiểm tra board đã quảng bá BLE chưa."
        self._status_label.setText(message)
        self._log.info(message)

    def _on_wifi_done(self, status: str) -> None:
        self._status_label.setText(f"Kết quả: {status}")
        if status.startswith("connected"):
            self._log.info(f"Center đã vào Wi-Fi: {status}")
        elif status.startswith("sent"):
            self._log.info(f"Đã gửi Wi-Fi cho Center: {status}")
        else:
            self._log.warn(f"Center chưa vào được Wi-Fi: {status}")

    def _on_status_done(self, status: str) -> None:
        self._status_label.setText(f"Trạng thái Center: {status}")
        self._log.info(f"Trạng thái Center: {status}")

    def _on_failed(self, message: str) -> None:
        self._status_label.setText(f"Lỗi: {message}")
        self._log.error(f"BLE lỗi: {message}")
