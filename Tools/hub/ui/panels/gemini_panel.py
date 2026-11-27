"""Tool 'gemini': configure the Center's Gemini Live assistant over Wi-Fi (key, model, microphone gain, volume, test)."""
from __future__ import annotations

from PySide6.QtCore import Qt
from PySide6.QtWidgets import (
    QComboBox,
    QFrame,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QScrollArea,
    QSlider,
    QVBoxLayout,
    QWidget,
)

from core.center_link_protocol import MIC_GAIN_MAX_DB, MIC_GAIN_STEP_DB, VOLUME_MAX, CenterStatus
from core.gemini_models import GeminiModel
from ui.panels.base import ToolCommand, ToolContext, ToolPanel
from ui.widgets import GlassCard, MetalButton
from ui.worker import CallWorker

GEMINI_COMMANDS = (
    ToolCommand("find", "find", "tìm board trong mạng LAN (UDP broadcast)"),
    ToolCommand("connect", "connect <ip>", "đặt địa chỉ IP của board"),
    ToolCommand("status", "status", "đọc trạng thái: key, model, mic, âm lượng, phiên"),
    ToolCommand("key", "key <key>", "gửi API key (nên dùng ô nhập, lệnh gõ sẽ nằm trong lịch sử)"),
    ToolCommand("keyclear", "keyclear", "xoá API key trên board"),
    ToolCommand("models", "models [key]", "làm mới danh sách model Live của key"),
    ToolCommand("model", "model <tên>", "gửi model cho board, ví dụ model models/gemini-xxx"),
    ToolCommand("mic", "mic <0-36>", "độ lợi 2 mic (bậc 3 dB)"),
    ToolCommand("volume", "volume <0-100>", "âm lượng loa"),
    ToolCommand("start", "start", "bắt đầu hội thoại thử (như nói Hey Kira)"),
    ToolCommand("stop", "stop", "kết thúc hội thoại"),
)

DEFAULT_MIC_GAIN_DB = 30   # the firmware default (CONFIG_DEFAULT_MIC_GAIN_DB)
DEFAULT_VOLUME = 60
MIC_STEP_COUNT = MIC_GAIN_MAX_DB // MIC_GAIN_STEP_DB


class GeminiPanel(ToolPanel):
    def __init__(self, context: ToolContext) -> None:
        super().__init__()
        self._log = context.log
        self._values = context.settings.tool_values.setdefault("gemini", {})
        self._worker: CallWorker | None = None
        self._models: list[GeminiModel] = []
        self._buttons: list[MetalButton] = []

        content = QWidget()
        layout = QVBoxLayout(content)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(14)
        layout.addWidget(self._build_board_card())
        layout.addWidget(self._build_key_card())
        layout.addWidget(self._build_model_card())
        layout.addWidget(self._build_audio_card())
        layout.addWidget(self._build_test_card())
        self._status_label = QLabel("Chưa nối board. Bấm Tìm board hoặc nhập IP.")
        self._status_label.setObjectName("caption")
        self._status_label.setWordWrap(True)
        layout.addWidget(self._status_label)
        layout.addStretch(1)

        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QFrame.Shape.NoFrame)
        scroll.setStyleSheet("QScrollArea { background: transparent; } QScrollArea > QWidget > QWidget { background: transparent; }")
        scroll.setWidget(content)
        root = QVBoxLayout(self)
        root.setContentsMargins(0, 0, 0, 0)
        root.addWidget(scroll)

    # --- layout helpers ---

    def _card(self) -> tuple[GlassCard, QVBoxLayout]:
        card = GlassCard()
        card_layout = QVBoxLayout(card)
        card_layout.setContentsMargins(20, 14, 20, 16)
        card_layout.setSpacing(8)
        return card, card_layout

    @staticmethod
    def _caption(text: str) -> QLabel:
        label = QLabel(text)
        label.setObjectName("caption")
        label.setWordWrap(True)
        return label

    def _button(self, text: str, variant: str, handler) -> MetalButton:
        button = MetalButton(text, variant, height=44)
        button.clicked.connect(lambda _checked=False, action=handler: self._guarded(action))
        self._buttons.append(button)
        return button

    def _build_board_card(self) -> GlassCard:
        card, layout = self._card()
        layout.addWidget(self._caption("Board Center (địa chỉ IP trong mạng LAN)"))
        self._host_edit = QLineEdit(str(self._values.get("host", "")))
        self._host_edit.setPlaceholderText("ví dụ 192.168.1.50")
        layout.addWidget(self._host_edit)
        layout.addWidget(self._button("Tìm board", "black", self._find_center))
        layout.addWidget(self._button("Đọc trạng thái", "black", self._read_status))
        return card

    def _build_key_card(self) -> GlassCard:
        card, layout = self._card()
        layout.addWidget(self._caption("Gemini API key (không được lưu trên PC)"))
        self._key_edit = QLineEdit()
        self._key_edit.setEchoMode(QLineEdit.EchoMode.Password)
        self._key_edit.setPlaceholderText("AIza...")
        layout.addWidget(self._key_edit)
        layout.addWidget(self._button("Gửi key cho board", "white", self._send_key))
        layout.addWidget(self._button("Xoá key trên board", "black", self._clear_key))
        return card

    def _build_model_card(self) -> GlassCard:
        card, layout = self._card()
        layout.addWidget(self._caption("Model Live API (làm mới bằng key ở trên)"))
        self._model_combo = QComboBox()
        self._model_combo.setMinimumWidth(120)
        saved_model = str(self._values.get("model", ""))
        if saved_model:
            self._model_combo.addItem(saved_model, saved_model)
        layout.addWidget(self._model_combo)
        layout.addWidget(self._button("Làm mới model", "black", self._refresh_models))
        layout.addWidget(self._button("Gửi model đang chọn", "white", self._send_model))
        return card

    def _build_audio_card(self) -> GlassCard:
        card, layout = self._card()
        layout.addWidget(self._caption(f"Độ lợi mic: 0..{MIC_GAIN_MAX_DB} dB, mỗi bậc {MIC_GAIN_STEP_DB} dB (giới hạn của ES7210, áp cho cả 2 mic)"))
        self._mic_label = QLabel()
        self._mic_slider = QSlider(Qt.Orientation.Horizontal)
        self._mic_slider.setRange(0, MIC_STEP_COUNT)
        self._mic_slider.setPageStep(1)
        self._mic_slider.setValue(int(self._values.get("mic_gain_db", DEFAULT_MIC_GAIN_DB) // MIC_GAIN_STEP_DB))
        self._mic_slider.valueChanged.connect(self._show_mic_value)
        self._show_mic_value(self._mic_slider.value())
        row = QHBoxLayout()
        row.addWidget(self._mic_slider, 1)
        row.addWidget(self._mic_label)
        layout.addLayout(row)
        layout.addWidget(self._button("Gửi độ lợi mic", "white", self._send_mic))

        layout.addWidget(self._caption(f"Âm lượng loa: 0..{VOLUME_MAX}"))
        self._volume_label = QLabel()
        self._volume_slider = QSlider(Qt.Orientation.Horizontal)
        self._volume_slider.setRange(0, VOLUME_MAX)
        self._volume_slider.setValue(int(self._values.get("volume", DEFAULT_VOLUME)))
        self._volume_slider.valueChanged.connect(lambda value: self._volume_label.setText(str(value)))
        self._volume_label.setText(str(self._volume_slider.value()))
        volume_row = QHBoxLayout()
        volume_row.addWidget(self._volume_slider, 1)
        volume_row.addWidget(self._volume_label)
        layout.addLayout(volume_row)
        layout.addWidget(self._button("Gửi âm lượng", "white", self._send_volume))
        return card

    def _build_test_card(self) -> GlassCard:
        card, layout = self._card()
        layout.addWidget(self._caption("Thử hội thoại (như nói Hey Kira): LED chớp nhiều màu kèm âm thanh, rồi nói; nói tạm biệt để kết thúc"))
        layout.addWidget(self._button("Bắt đầu hội thoại thử", "white", self._start_conversation))
        layout.addWidget(self._button("Dừng hội thoại", "black", self._stop_conversation))
        return card

    def _show_mic_value(self, step: int) -> None:
        self._mic_label.setText(f"{step * MIC_GAIN_STEP_DB} dB")

    # --- the shell's hooks ---

    def collect_settings(self) -> None:
        self._values["host"] = self._host_edit.text().strip()
        self._values["model"] = self._selected_model_name()
        self._values["mic_gain_db"] = self._mic_slider.value() * MIC_GAIN_STEP_DB
        self._values["volume"] = self._volume_slider.value()

    def shutdown(self) -> None:
        if self._worker is not None and self._worker.isRunning():
            self._worker.wait(3000)

    def run_command(self, name: str, arguments: list[str]) -> None:
        if name == "find":
            self._find_center()
        elif name == "connect":
            if not arguments:
                raise ValueError("Thiếu IP. Dùng: gemini connect <ip>")
            self._host_edit.setText(arguments[0])
            self._status_label.setText(f"Đã đặt IP board: {arguments[0]}")
        elif name == "status":
            self._read_status()
        elif name == "key":
            if not arguments:
                raise ValueError("Thiếu key. Dùng: gemini key <key>")
            self._key_edit.setText(arguments[0])
            self._send_key()
        elif name == "keyclear":
            self._clear_key()
        elif name == "models":
            if arguments:
                self._key_edit.setText(arguments[0])
            self._refresh_models()
        elif name == "model":
            if not arguments:
                raise ValueError("Thiếu tên model. Dùng: gemini model <tên>")
            self._set_model_text(arguments[0])
            self._send_model()
        elif name == "mic":
            if len(arguments) != 1 or not arguments[0].isdigit():
                raise ValueError(f"Dùng: gemini mic <0-{MIC_GAIN_MAX_DB}>")
            self._mic_slider.setValue(min(int(arguments[0]), MIC_GAIN_MAX_DB) // MIC_GAIN_STEP_DB)
            self._send_mic()
        elif name == "volume":
            if len(arguments) != 1 or not arguments[0].isdigit():
                raise ValueError(f"Dùng: gemini volume <0-{VOLUME_MAX}>")
            self._volume_slider.setValue(min(int(arguments[0]), VOLUME_MAX))
            self._send_volume()
        elif name == "start":
            self._start_conversation()
        elif name == "stop":
            self._stop_conversation()
        else:
            raise ValueError(f"Tool gemini không có lệnh '{name}'. Gõ gemini help để xem danh sách.")

    # --- one code path for buttons and typed commands ---

    def _host(self) -> str:
        host = self._host_edit.text().strip()
        if not host:
            raise ValueError("Chưa có IP board. Bấm Tìm board hoặc gõ gemini connect <ip>.")
        return host

    def _selected_model_name(self) -> str:
        data = self._model_combo.currentData()
        return str(data) if data else self._model_combo.currentText().strip()

    def _set_model_text(self, name: str) -> None:
        index = self._model_combo.findData(name)
        if index < 0:
            self._model_combo.addItem(name, name)
            index = self._model_combo.findData(name)
        self._model_combo.setCurrentIndex(index)

    def _find_center(self) -> None:
        from features import find_center_addresses
        self._begin("Đang tìm board (2 giây)...")
        self._launch(CallWorker(find_center_addresses), self._on_found)

    def _read_status(self) -> None:
        from features import read_center_status
        host = self._host()
        self._begin(f"Đang đọc trạng thái {host}...")
        self._launch(CallWorker(read_center_status, host), self._on_status)

    def _send_key(self) -> None:
        from features import send_api_key
        host = self._host()
        self._begin("Đang gửi API key (không hiển thị)...")
        self._launch(CallWorker(send_api_key, host, self._key_edit.text()), self._on_done)

    def _clear_key(self) -> None:
        from features import clear_api_key
        host = self._host()
        self._begin("Đang xoá API key trên board...")
        self._launch(CallWorker(clear_api_key, host), self._on_done)

    def _refresh_models(self) -> None:
        from features import fetch_live_models
        self._begin("Đang hỏi Google danh sách model...")
        self._launch(CallWorker(fetch_live_models, self._key_edit.text()), self._on_models)

    def _send_model(self) -> None:
        from features import send_model
        host = self._host()
        name = self._selected_model_name()
        self._begin(f"Đang gửi model {name}...")
        self._launch(CallWorker(send_model, host, name), self._on_done)

    def _send_mic(self) -> None:
        from features import send_mic_gain
        host = self._host()
        gain = self._mic_slider.value() * MIC_GAIN_STEP_DB
        self._begin(f"Đang gửi độ lợi mic {gain} dB...")
        self._launch(CallWorker(send_mic_gain, host, gain), self._on_done)

    def _send_volume(self) -> None:
        from features import send_volume
        host = self._host()
        self._begin(f"Đang gửi âm lượng {self._volume_slider.value()}...")
        self._launch(CallWorker(send_volume, host, self._volume_slider.value()), self._on_done)

    def _start_conversation(self) -> None:
        from features import start_test_conversation
        host = self._host()
        self._begin("Đang yêu cầu board mở hội thoại...")
        self._launch(CallWorker(start_test_conversation, host), self._on_done)

    def _stop_conversation(self) -> None:
        from features import stop_test_conversation
        host = self._host()
        self._begin("Đang yêu cầu board kết thúc hội thoại...")
        self._launch(CallWorker(stop_test_conversation, host), self._on_done)

    # --- running jobs ---

    def _guarded(self, action) -> None:
        """Button clicks have nobody to catch a ValueError, so show it like any other failure."""
        try:
            action()
        except ValueError as error:
            self._status_label.setText(f"Lỗi: {error}")
            self._log.error(f"Gemini: {error}")

    def _begin(self, message: str) -> None:
        if self._worker is not None and self._worker.isRunning():
            raise ValueError("Đang có việc chạy, đợi xong rồi thử lại.")
        self._set_busy(True)
        self._status_label.setText(message)
        self._log.info(message)

    def _launch(self, worker: CallWorker, on_result) -> None:
        self._worker = worker
        worker.call_result.connect(on_result)
        worker.call_failed.connect(self._on_failed)
        worker.finished.connect(lambda: self._set_busy(False))
        worker.start()

    def _set_busy(self, busy: bool) -> None:
        for button in self._buttons:
            button.setEnabled(not busy)

    def _on_found(self, addresses: list[str]) -> None:
        if not addresses:
            self._status_label.setText("Không thấy board. Kiểm tra board đã vào Wi-Fi, cùng mạng LAN, firewall Windows cho UDP 47602.")
            self._log.warn("Không thấy board nào trả lời UDP 47602.")
            return
        self._host_edit.setText(addresses[0])
        message = f"Tìm thấy board: {', '.join(addresses)}"
        self._status_label.setText(message)
        self._log.info(message)

    def _on_status(self, status: CenterStatus) -> None:
        self._mic_slider.setValue(min(status.mic_gain_db // MIC_GAIN_STEP_DB, MIC_STEP_COUNT))
        self._volume_slider.setValue(min(status.volume, VOLUME_MAX))
        if status.model and status.model != "(none)":
            self._set_model_text(status.model)
        text = (f"Key: {'đã có' if status.key_set else 'chưa có'}\n"
                f"Model: {status.model}\n"
                f"Mic: {status.mic_gain_db} dB, loa: {status.volume}\n"
                f"Wi-Fi: {status.wifi}\n"
                f"Trợ lý: {status.assistant}, wake word: {status.wake}\n"
                f"Phiên Gemini: {status.session}")
        if status.stats:
            text += f"\nSố liệu phiên gần nhất (chẩn đoán tiếng đứt quãng): {status.stats}"
        self._status_label.setText(text)
        self._log.info("Trạng thái Center: " + status.raw.get("model", "") + f" | key {'có' if status.key_set else 'chưa có'}")

    def _on_models(self, models: list[GeminiModel]) -> None:
        self._models = models
        current = self._selected_model_name()
        self._model_combo.clear()
        for model in models:
            self._model_combo.addItem(model.label(), model.name)
        index = self._model_combo.findData(current)
        if index >= 0:
            self._model_combo.setCurrentIndex(index)
        message = (f"Key này dùng được {len(models)} model Live." if models
                   else "Không có model nào hỗ trợ Live API với key này.")
        self._status_label.setText(message)
        self._log.info(message)

    def _on_done(self, message: str) -> None:
        self._status_label.setText(f"Board: {message}")
        self._log.info(f"Board: {message}")

    def _on_failed(self, message: str) -> None:
        self._status_label.setText(f"Lỗi: {message}")
        self._log.error(f"Gemini: {message}")
