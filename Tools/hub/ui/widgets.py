"""Glass card and metallic buttons, painted by hand so the gradients look like brushed metal."""
from __future__ import annotations

from PySide6.QtCore import QRectF, Qt
from PySide6.QtGui import QColor, QFont, QLinearGradient, QPainter, QPainterPath, QPen
from PySide6.QtWidgets import QFrame, QGraphicsDropShadowEffect, QPushButton, QWidget

from ui.theme import TEXT_ENGRAVED_DARK, TEXT_PRIMARY

_METAL_STOPS = {
    "white": [(0.0, "#FFFFFF"), (0.47, "#E3E7ED"), (0.5, "#C3CAD4"), (1.0, "#F1F3F7")],
    "black": [(0.0, "#6C727B"), (0.47, "#2B2F36"), (0.5, "#14171B"), (1.0, "#2D3239")],
}
_RIM_STOPS = {
    "white": ("#FFFFFF", "#7C8695"),
    "black": ("#C4CCD8", "#06070A"),
}


class GlassCard(QFrame):
    """Frosted panel: a translucent white wash with a lit top-left edge."""

    def __init__(self, parent: QWidget | None = None, radius: float = 18.0) -> None:
        super().__init__(parent)
        self._radius = radius

    def paintEvent(self, event) -> None:  # noqa: N802 (Qt naming)
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        rect = QRectF(self.rect()).adjusted(0.5, 0.5, -0.5, -0.5)
        path = QPainterPath()
        path.addRoundedRect(rect, self._radius, self._radius)

        wash = QLinearGradient(rect.topLeft(), rect.bottomLeft())
        wash.setColorAt(0.0, QColor(255, 255, 255, 38))
        wash.setColorAt(1.0, QColor(255, 255, 255, 14))
        painter.fillPath(path, wash)

        edge = QLinearGradient(rect.topLeft(), rect.bottomRight())
        edge.setColorAt(0.0, QColor(255, 255, 255, 130))
        edge.setColorAt(0.5, QColor(255, 255, 255, 34))
        edge.setColorAt(1.0, QColor(255, 255, 255, 60))
        painter.setPen(QPen(edge, 1.0))
        painter.drawPath(path)


class MetalButton(QPushButton):
    """Brushed-metal button. variant 'white' is the primary action, 'black' the secondary one."""

    def __init__(self, text: str, variant: str = "white", height: int = 44, radius: float = 14.0,
                 point_size: float = 10.5, parent: QWidget | None = None) -> None:
        super().__init__(text, parent)
        self._variant = variant
        self._radius = radius
        self._point_size = point_size
        self.setFixedHeight(height)
        self.setCursor(Qt.CursorShape.PointingHandCursor)
        shadow = QGraphicsDropShadowEffect(self)
        shadow.setBlurRadius(18)
        shadow.setOffset(0, 4)
        shadow.setColor(QColor(0, 0, 0, 150))
        self.setGraphicsEffect(shadow)

    def set_variant(self, variant: str) -> None:
        self._variant = variant
        self.update()

    def enterEvent(self, event) -> None:  # noqa: N802
        self.update()
        super().enterEvent(event)

    def leaveEvent(self, event) -> None:  # noqa: N802
        self.update()
        super().leaveEvent(event)

    def paintEvent(self, event) -> None:  # noqa: N802
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        painter.setOpacity(1.0 if self.isEnabled() else 0.45)

        is_white = self._variant == "white"
        rect = QRectF(self.rect()).adjusted(1.0, 1.0, -1.0, -1.0)
        path = QPainterPath()
        path.addRoundedRect(rect, self._radius, self._radius)

        body = QLinearGradient(rect.topLeft(), rect.bottomLeft())
        for position, hex_color in _METAL_STOPS[self._variant]:
            color = QColor(hex_color)
            if self.isDown():
                color = color.darker(118)
            elif self.underMouse():
                color = color.lighter(110)
            body.setColorAt(position, color)
        painter.fillPath(path, body)

        painter.save()
        painter.setClipPath(path)
        painter.setPen(QPen(QColor(255, 255, 255, 12 if is_white else 9), 1.0))
        row = int(rect.top())
        while row < rect.bottom():
            painter.drawLine(int(rect.left()), row, int(rect.right()), row)
            row += 3
        gloss = QLinearGradient(rect.topLeft(), rect.center())
        gloss.setColorAt(0.0, QColor(255, 255, 255, 70 if is_white else 36))
        gloss.setColorAt(1.0, QColor(255, 255, 255, 0))
        painter.fillRect(QRectF(rect.left(), rect.top(), rect.width(), rect.height() * 0.5), gloss)
        painter.restore()

        top_color, bottom_color = _RIM_STOPS[self._variant]
        rim = QLinearGradient(rect.topLeft(), rect.bottomLeft())
        rim.setColorAt(0.0, QColor(top_color))
        rim.setColorAt(1.0, QColor(bottom_color))
        painter.setPen(QPen(rim, 1.2))
        painter.drawPath(path)

        font = QFont(self.font())
        font.setPointSizeF(self._point_size)
        font.setWeight(QFont.Weight.DemiBold)
        painter.setFont(font)
        text_rect = rect.translated(0, 1.0 if self.isDown() else 0.0)
        if is_white:
            painter.setPen(QColor(255, 255, 255, 220))
            painter.drawText(text_rect.translated(0, 1.0), Qt.AlignmentFlag.AlignCenter, self.text())
            painter.setPen(QColor(TEXT_ENGRAVED_DARK))
        else:
            painter.setPen(QColor(0, 0, 0, 210))
            painter.drawText(text_rect.translated(0, -1.0), Qt.AlignmentFlag.AlignCenter, self.text())
            painter.setPen(QColor(TEXT_PRIMARY))
        painter.drawText(text_rect, Qt.AlignmentFlag.AlignCenter, self.text())
