"""The shared window every tool lives in: navigation bar, sidebar, tool page or help page, log + terminal."""
from __future__ import annotations

from PySide6.QtCore import QRectF, Qt
from PySide6.QtGui import QColor, QLinearGradient, QPainter, QPen, QRadialGradient
from PySide6.QtWidgets import (
    QApplication,
    QComboBox,
    QHBoxLayout,
    QLabel,
    QPlainTextEdit,
    QScrollArea,
    QSizeGrip,
    QSplitter,
    QStackedWidget,
    QVBoxLayout,
    QWidget,
)

from core.terminal import BUILTIN_HELP_LINES, parse_command, split_arguments
from features import load_settings, read_help_text, save_settings, start_new_instance
from ui.blur import enable_blur_behind
from ui.log_bus import LogBus
from ui.log_panel import LogPanel
from ui.panels.base import ToolContext, ToolPanel
from ui.theme import STYLE_SHEET
from ui.tool_registry import PROJECT_ROOT, TOOLS, ToolEntry
from ui.widgets import GlassCard, MetalButton
from ui.worker import ShellWorker

_SIDEBAR_WIDTH = 210
_PAGE_USE = 0
_PAGE_HELP = 1
_SHELL_WAIT_MS = 2000
_NAV_BUTTON_SIZE = 32


class ShellWindow(QWidget):
    def __init__(self) -> None:
        super().__init__()
        self.setWindowTitle("GaoRanger Tools")
        self.setWindowFlags(Qt.WindowType.FramelessWindowHint | Qt.WindowType.Window)
        self.setAttribute(Qt.WidgetAttribute.WA_TranslucentBackground)
        self.setStyleSheet(STYLE_SHEET)
        self.setMinimumSize(980, 700)
        self.resize(1120, 840)

        self._settings = load_settings()
        self._log_bus = LogBus(self)
        self._panels: dict[str, ToolPanel] = {}
        self._shell_worker: ShellWorker | None = None
        self._blur_enabled = False

        self._build_ui()
        self._log_bus.message.connect(self._log_panel.append)
        self._create_panels()
        self._show_page(_PAGE_USE)
        self._log_bus.info("GaoRanger Tools sẵn sàng. Gõ help để xem các lệnh.")
        self._log_panel.focus_input()

    # ----- layout -----

    def _build_ui(self) -> None:
        root = QVBoxLayout(self)
        root.setContentsMargins(20, 14, 20, 18)
        root.setSpacing(12)

        self._nav_card = self._build_nav_bar()
        root.addWidget(self._nav_card)

        splitter = QSplitter(Qt.Orientation.Vertical)
        splitter.setChildrenCollapsible(False)
        splitter.setHandleWidth(8)
        splitter.addWidget(self._build_workspace())
        self._log_panel = LogPanel()
        self._log_panel.command_submitted.connect(self._on_command)
        self._log_panel.stop_requested.connect(self._stop_shell_command)
        splitter.addWidget(self._log_panel)
        splitter.setStretchFactor(0, 3)
        splitter.setStretchFactor(1, 1)
        splitter.setSizes([520, 230])
        root.addWidget(splitter, 1)

        self._size_grip = QSizeGrip(self)

    def _build_nav_bar(self) -> GlassCard:
        card = GlassCard(radius=16.0)
        row = QHBoxLayout(card)
        row.setContentsMargins(18, 10, 14, 10)
        row.setSpacing(12)

        brand = QLabel("GaoRanger Tools")
        brand.setObjectName("brand")
        row.addWidget(brand)
        row.addSpacing(8)

        self._tool_combo = QComboBox()
        self._tool_combo.setMinimumWidth(260)
        self._tool_combo.setToolTip("Chọn tool cần dùng")
        row.addWidget(self._tool_combo)
        row.addStretch(1)

        self._restart_button = self._nav_button("↻", self._restart, "Khởi động lại")
        self._minimize_button = self._nav_button("–", self.showMinimized, "Thu nhỏ")
        self._maximize_button = self._nav_button("□", self._toggle_maximize, "Phóng to")
        self._close_button = self._nav_button("×", self.close, "Đóng")
        for button in (self._restart_button, self._minimize_button, self._maximize_button, self._close_button):
            row.addWidget(button)
        return card

    @staticmethod
    def _nav_button(glyph: str, handler, tooltip: str) -> MetalButton:
        button = MetalButton(glyph, "black", height=_NAV_BUTTON_SIZE, radius=_NAV_BUTTON_SIZE / 2, point_size=11.0)
        button.setFixedWidth(_NAV_BUTTON_SIZE)
        button.setToolTip(tooltip)
        button.clicked.connect(handler)
        return button

    def _build_workspace(self) -> QWidget:
        workspace = QWidget()
        row = QHBoxLayout(workspace)
        row.setContentsMargins(0, 0, 0, 0)
        row.setSpacing(14)
        row.addWidget(self._build_sidebar())

        self._pages = QStackedWidget()
        self._pages.addWidget(self._build_tool_page())
        self._pages.addWidget(self._build_help_page())
        row.addWidget(self._pages, 1)
        return workspace

    def _build_sidebar(self) -> GlassCard:
        card = GlassCard()
        card.setFixedWidth(_SIDEBAR_WIDTH)
        layout = QVBoxLayout(card)
        layout.setContentsMargins(14, 16, 14, 16)
        layout.setSpacing(10)

        caption = QLabel("Menu")
        caption.setObjectName("caption")
        layout.addWidget(caption)

        self._menu_buttons: dict[int, MetalButton] = {}
        for page, label in ((_PAGE_USE, "Sử dụng tool"), (_PAGE_HELP, "Đọc help")):
            button = MetalButton(label, "black", height=42, point_size=10.5)
            button.setCheckable(True)
            button.clicked.connect(lambda _checked=False, target=page: self._show_page(target))
            self._menu_buttons[page] = button
            layout.addWidget(button)
        layout.addStretch(1)

        self._sidebar_tool_label = QLabel("")
        self._sidebar_tool_label.setObjectName("caption")
        self._sidebar_tool_label.setWordWrap(True)
        layout.addWidget(self._sidebar_tool_label)
        return card

    def _build_tool_page(self) -> QScrollArea:
        self._tool_stack = QStackedWidget()
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QScrollArea.Shape.NoFrame)
        scroll.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        scroll.viewport().setAutoFillBackground(False)
        scroll.setWidget(self._tool_stack)
        return scroll

    def _build_help_page(self) -> GlassCard:
        card = GlassCard()
        layout = QVBoxLayout(card)
        layout.setContentsMargins(18, 14, 18, 16)
        layout.setSpacing(8)
        self._help_title = QLabel("Help")
        self._help_title.setObjectName("caption")
        layout.addWidget(self._help_title)
        self._help_view = QPlainTextEdit()
        self._help_view.setReadOnly(True)
        layout.addWidget(self._help_view, 1)
        return card

    # ----- tools and pages -----

    def _create_panels(self) -> None:
        context = ToolContext(log=self._log_bus, settings=self._settings)
        for entry in TOOLS:
            panel = entry.create_panel(context)
            self._panels[entry.tool_id] = panel
            self._tool_stack.addWidget(panel)
            self._tool_combo.addItem(entry.title, entry.tool_id)

        initial_index = max(0, self._tool_combo.findData(self._settings.selected_tool))
        self._tool_combo.setCurrentIndex(initial_index)
        self._tool_combo.currentIndexChanged.connect(self._on_tool_changed)
        self._apply_tool(self._tool_combo.itemData(initial_index))

    def _find_entry(self, tool_id: str) -> ToolEntry | None:
        return next((entry for entry in TOOLS if entry.tool_id == tool_id), None)

    def _on_tool_changed(self, index: int) -> None:
        self._apply_tool(self._tool_combo.itemData(index))

    def _apply_tool(self, tool_id: str) -> None:
        entry = self._find_entry(tool_id)
        if entry is None:
            return
        self._settings.selected_tool = tool_id
        self._tool_stack.setCurrentWidget(self._panels[tool_id])
        self._help_title.setText(f"Help · {entry.title}")
        self._help_view.setPlainText(
            f"{read_help_text(entry.help_files)}\n\n"
            f"=== lệnh gõ ở ô nhật ký ===\n{self._format_tool_commands(entry)}"
        )
        self._sidebar_tool_label.setText(f"Đang chọn: {entry.title}")
        self._log_bus.info(f"Đã chọn tool: {entry.title}")

    def _show_page(self, page: int) -> None:
        self._pages.setCurrentIndex(page)
        for key, button in self._menu_buttons.items():
            is_selected = key == page
            button.setChecked(is_selected)
            button.set_variant("white" if is_selected else "black")

    # ----- terminal -----

    @staticmethod
    def _format_tool_commands(entry: ToolEntry) -> str:
        if not entry.commands:
            return f"{entry.tool_id}: chưa có lệnh riêng"
        return "\n".join(
            f"{entry.tool_id} {command.usage:<22} {command.summary}" for command in entry.commands
        )

    def _on_command(self, text: str) -> None:
        action = parse_command(text, [entry.tool_id for entry in TOOLS])
        if action.kind == "empty":
            return
        self._log_bus.command(text.strip())

        if action.kind == "help":
            self._log_bus.info("\n".join(BUILTIN_HELP_LINES))
            for entry in TOOLS:
                self._log_bus.info(f"Lệnh của tool {entry.tool_id}:\n{self._format_tool_commands(entry)}")
        elif action.kind == "tools":
            for entry in TOOLS:
                self._log_bus.info(f"{entry.tool_id:<12} {entry.title}")
        elif action.kind == "tool":
            self._run_tool_command(action.tool_id, action.argument)
        elif action.kind == "use":
            self._use_tool(action.argument)
        elif action.kind == "clear":
            self._log_panel.clear()
        elif action.kind == "restart":
            self._restart()
        elif action.kind == "stop":
            self._stop_shell_command()
        else:
            self._start_shell_command(action.argument)

    def _run_tool_command(self, tool_id: str, argument: str) -> None:
        entry = self._find_entry(tool_id)
        panel = self._panels.get(tool_id)
        if entry is None or panel is None:
            self._log_bus.error(f"Không tìm thấy tool '{tool_id}'")
            return
        try:
            words = split_arguments(argument)
        except ValueError:
            self._log_bus.error("Dấu ngoặc kép chưa đóng")
            return
        if not words or words[0].lower() == "help":
            self._log_bus.info(f"Lệnh của tool {tool_id}:\n{self._format_tool_commands(entry)}")
            return

        self._use_tool(tool_id)
        try:
            panel.run_command(words[0].lower(), words[1:])
        except ValueError as error:
            self._log_bus.error(str(error))

    def _use_tool(self, name: str) -> None:
        wanted = name.lower()
        for index in range(self._tool_combo.count()):
            tool_id = self._tool_combo.itemData(index)
            if wanted and (wanted == tool_id or wanted in self._tool_combo.itemText(index).lower()):
                self._tool_combo.setCurrentIndex(index)
                self._show_page(_PAGE_USE)
                return
        self._log_bus.error(f"Không có tool '{name}'. Gõ tools để xem danh sách.")

    def _start_shell_command(self, command: str) -> None:
        if self._shell_worker is not None:
            self._log_bus.warn("Đang chạy một lệnh khác. Gõ stop (hoặc Esc) để dừng nó.")
            return
        self._shell_worker = ShellWorker(command, PROJECT_ROOT)
        self._shell_worker.line_received.connect(self._log_bus.output)
        self._shell_worker.command_done.connect(self._on_shell_done)
        self._shell_worker.finished.connect(self._on_shell_thread_finished)
        self._shell_worker.start()

    def _stop_shell_command(self) -> None:
        if self._shell_worker is None:
            self._log_bus.info("Không có lệnh nào đang chạy.")
            return
        self._log_bus.warn("Đang dừng lệnh…")
        self._shell_worker.control.stop.set()

    def _on_shell_done(self, exit_code: int) -> None:
        if exit_code == 0:
            self._log_bus.info("[xong, mã thoát 0]")
        elif exit_code == -1:
            self._log_bus.warn("[đã dừng]")
        else:
            self._log_bus.error(f"[kết thúc với mã {exit_code}]")

    def _on_shell_thread_finished(self) -> None:
        self._shell_worker = None

    # ----- window controls -----

    def _toggle_maximize(self) -> None:
        if self.isMaximized():
            self.showNormal()
            self._maximize_button.setText("□")
            self._maximize_button.setToolTip("Phóng to")
        else:
            self.showMaximized()
            self._maximize_button.setText("❐")
            self._maximize_button.setToolTip("Thu về cỡ cũ")

    def _restart(self) -> None:
        self._log_bus.info("Đang khởi động lại…")
        self._save_state()
        start_new_instance()
        self.close()

    def _save_state(self) -> None:
        for panel in self._panels.values():
            panel.collect_settings()
        save_settings(self._settings)

    def showEvent(self, event) -> None:  # noqa: N802
        super().showEvent(event)
        if not self._blur_enabled:
            self._blur_enabled = enable_blur_behind(int(self.winId()))

    def resizeEvent(self, event) -> None:  # noqa: N802
        super().resizeEvent(event)
        grip = self._size_grip
        grip.move(self.width() - grip.width() - 4, self.height() - grip.height() - 4)
        grip.raise_()

    def mousePressEvent(self, event) -> None:  # noqa: N802
        if event.button() == Qt.MouseButton.LeftButton and self._nav_card.geometry().contains(event.position().toPoint()):
            handle = self.windowHandle()
            if handle is not None:
                handle.startSystemMove()
        super().mousePressEvent(event)

    def mouseDoubleClickEvent(self, event) -> None:  # noqa: N802
        if event.button() == Qt.MouseButton.LeftButton and self._nav_card.geometry().contains(event.position().toPoint()):
            self._toggle_maximize()
        super().mouseDoubleClickEvent(event)

    def closeEvent(self, event) -> None:  # noqa: N802
        self._save_state()
        if self._shell_worker is not None:
            self._shell_worker.control.stop.set()
            self._shell_worker.wait(_SHELL_WAIT_MS)
        for panel in self._panels.values():
            panel.shutdown()
        super().closeEvent(event)
        QApplication.instance().quit()

    def paintEvent(self, event) -> None:  # noqa: N802
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        rect = QRectF(self.rect())

        base = QLinearGradient(rect.topLeft(), rect.bottomRight())
        base.setColorAt(0.0, QColor(36, 40, 50, 196))
        base.setColorAt(1.0, QColor(13, 15, 20, 226))
        painter.fillRect(rect, base)

        moonlight = QRadialGradient(rect.width() * 0.18, -rect.height() * 0.05, rect.width() * 0.9)
        moonlight.setColorAt(0.0, QColor(214, 222, 236, 70))
        moonlight.setColorAt(1.0, QColor(214, 222, 236, 0))
        painter.fillRect(rect, moonlight)

        glow = QRadialGradient(rect.width() * 0.95, rect.height() * 1.02, rect.width() * 0.7)
        glow.setColorAt(0.0, QColor(160, 172, 192, 44))
        glow.setColorAt(1.0, QColor(160, 172, 192, 0))
        painter.fillRect(rect, glow)

        painter.setPen(QPen(QColor(255, 255, 255, 70), 1.0))
        painter.drawRect(rect.adjusted(0.5, 0.5, -0.5, -0.5))
