"""Halo Dreamcast map editor window (PySide6): Outliner, Details, Budget/Issues, Timeline, viewport, toolbar, menus.

Everything stateful lives in tools/mapeditor/state.py (EditorState, no Qt); this module only shows it and forwards user
intent. Layout follows Unreal Engine 5: viewport centre, Outliner top right, Details below it, Budget/Issues docked at
the bottom, a timeline bar under the viewport for cutscenes, dark theme.

Run:  python -m tools.mapeditor     or     python tools/mapeditor/main.py     (dce-map-editor.bat on Windows)
"""
from __future__ import annotations

import functools
import json
import math
import os
import sys
import traceback
from pathlib import Path

from . import ROOT

try:
    from PySide6 import QtCore, QtGui, QtWidgets
    from PySide6.QtCore import QElapsedTimer, QEvent, QPointF, QRectF, QSettings, QSize, Qt, QTimer, Signal
    from PySide6.QtGui import (QAction, QActionGroup, QBrush, QColor, QFont, QIcon, QKeySequence, QPainter, QPainterPath,
                               QPalette, QPen, QPixmap, QPolygonF)
    from PySide6.QtWidgets import (QAbstractItemView, QApplication, QCheckBox, QComboBox, QDialog, QDockWidget, QFormLayout, QFrame,
                                   QHBoxLayout, QHeaderView, QInputDialog, QLabel, QLineEdit, QListWidget, QListWidgetItem,
                                   QMainWindow, QMenu, QMessageBox, QPlainTextEdit, QProgressBar, QPushButton, QScrollArea,
                                   QSizePolicy, QSpinBox, QSplitter, QStackedWidget, QStatusBar, QTabWidget, QToolBar, QToolButton,
                                   QTreeWidget, QTreeWidgetItem, QVBoxLayout, QWidget, QCompleter, QStyledItemDelegate,
                                   QDoubleSpinBox, QFileDialog, QDialogButtonBox)
except ImportError as _error:   # pragma: no cover - message for machines without PySide6
    raise ImportError("The map editor needs PySide6. Install: python -m pip install PySide6-Essentials PyOpenGL numpy pillow") from _error

from . import state as S
from . import bake as B
from .paths import AssetsMissing

cp = S.cp
APP_NAME = "dce-map-editor"
SETTINGS_ORG, SETTINGS_APP = "dc-halo", "map-editor"
LAYOUT_VERSION = 4

try:
    from .viewport import ViewportWidget as _RealViewport
    VIEWPORT_IMPORT_ERROR = ""
except Exception as _error:   # noqa: BLE001 - ImportError, or PyOpenGL/driver problems: the editor still opens with a 2D plan view
    _RealViewport = None
    VIEWPORT_IMPORT_ERROR = f"{type(_error).__name__}: {_error}"

# ------------------------------------------------------------------------------------------------------------- theme
C = {
    "bg": "#1c1c1e", "panel": "#242426", "panel2": "#2b2b2e", "base": "#161617", "border": "#3a3a3e", "hover": "#34343a",
    "text": "#dcdcde", "dim": "#8d8d94", "faint": "#5d5d64", "select": "#2a63a8", "select_dim": "#27456b",
    "card": "#ff9f1a", "model": "#8fa7c4", "ok": "#4fb477", "warn": "#e2ab2f", "error": "#e5534b", "info": "#5aa0e6",
    "accent": "#3b8eea",
}
FONT_PT = 9

STYLE = """
* { font-size: %(pt)dpt; }
QMainWindow, QDialog, QWidget#root { background: %(bg)s; color: %(text)s; }
QWidget { color: %(text)s; }
QToolTip { background: %(panel2)s; color: %(text)s; border: 1px solid %(border)s; padding: 4px 6px; }
QMenuBar { background: %(bg)s; border-bottom: 1px solid %(border)s; padding: 2px 4px; }
QMenuBar::item { padding: 4px 10px; background: transparent; border-radius: 4px; }
QMenuBar::item:selected { background: %(hover)s; }
QMenu { background: %(panel2)s; border: 1px solid %(border)s; padding: 4px; }
QMenu::item { padding: 5px 26px 5px 24px; border-radius: 4px; }
QMenu::item:selected { background: %(select)s; }
QMenu::item:disabled { color: %(faint)s; }
QMenu::separator { height: 1px; background: %(border)s; margin: 4px 8px; }
QToolBar { background: %(panel)s; border: none; border-bottom: 1px solid %(border)s; spacing: 4px; padding: 3px 6px; }
QToolBar::separator { background: %(border)s; width: 1px; margin: 4px 6px; }
QToolButton { background: transparent; border: 1px solid transparent; border-radius: 5px; padding: 3px 6px; }
QToolButton:hover { background: %(hover)s; border-color: %(border)s; }
QToolButton:checked { background: %(select_dim)s; border-color: %(select)s; }
QToolButton:disabled { color: %(faint)s; }
QToolButton::menu-indicator { image: none; width: 0; }
QDockWidget { titlebar-close-icon: none; titlebar-normal-icon: none; }
QDockWidget::title { background: %(panel)s; padding: 6px 10px; border-bottom: 1px solid %(border)s; font-weight: 600; }
QTabWidget::pane { border: none; background: %(panel)s; }
QTabBar::tab { background: %(bg)s; color: %(dim)s; padding: 6px 14px; border: none; border-bottom: 2px solid transparent; }
QTabBar::tab:selected { color: %(text)s; border-bottom: 2px solid %(accent)s; background: %(panel)s; }
QTabBar::tab:hover { color: %(text)s; }
QTreeWidget, QListWidget, QPlainTextEdit, QScrollArea { background: %(base)s; border: 1px solid %(border)s; border-radius: 4px; }
QTreeWidget { alternate-background-color: #1a1a1c; outline: 0; }
QTreeWidget::item { padding: 2px 2px; border: none; }
QTreeWidget::item:hover { background: %(hover)s; }
QTreeWidget::item:selected, QListWidget::item:selected { background: %(select)s; color: white; }
QTreeWidget::item:selected:!active { background: %(select_dim)s; }
QHeaderView::section { background: %(panel)s; color: %(dim)s; border: none; border-right: 1px solid %(border)s;
                       border-bottom: 1px solid %(border)s; padding: 4px 6px; }
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox { background: %(base)s; border: 1px solid %(border)s; border-radius: 4px;
                       padding: 3px 6px; selection-background-color: %(select)s; min-height: 18px; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus { border-color: %(accent)s; }
QLineEdit:disabled, QSpinBox:disabled, QComboBox:disabled { color: %(faint)s; }
QComboBox::drop-down { border: none; width: 18px; }
QComboBox QAbstractItemView { background: %(panel2)s; border: 1px solid %(border)s; selection-background-color: %(select)s; outline: 0; }
QPushButton { background: %(panel2)s; border: 1px solid %(border)s; border-radius: 5px; padding: 5px 12px; }
QPushButton:hover { background: %(hover)s; }
QPushButton:pressed { background: %(select_dim)s; }
QPushButton:disabled { color: %(faint)s; background: %(panel)s; }
QPushButton[primary="true"] { background: %(select)s; border-color: %(accent)s; color: white; font-weight: 600; }
QPushButton[primary="true"]:hover { background: %(accent)s; }
QPushButton[primary="true"]:disabled { background: %(panel)s; color: %(faint)s; border-color: %(border)s; }
QPushButton[danger="true"] { border-color: %(error)s; }
QCheckBox { spacing: 6px; }
QCheckBox::indicator { width: 14px; height: 14px; border: 1px solid %(border)s; border-radius: 3px; background: %(base)s; }
QCheckBox::indicator:checked { background: %(accent)s; border-color: %(accent)s; }
QProgressBar { background: %(base)s; border: 1px solid %(border)s; border-radius: 4px; text-align: center; min-height: 14px; }
QProgressBar::chunk { background: %(accent)s; border-radius: 3px; }
QStatusBar { background: %(panel)s; border-top: 1px solid %(border)s; }
QStatusBar::item { border: none; }
QSplitter::handle { background: %(border)s; }
QScrollBar:vertical { background: transparent; width: 12px; margin: 0; }
QScrollBar::handle:vertical { background: #44444a; border-radius: 5px; min-height: 28px; margin: 2px; }
QScrollBar::handle:vertical:hover { background: #5a5a62; }
QScrollBar:horizontal { background: transparent; height: 12px; margin: 0; }
QScrollBar::handle:horizontal { background: #44444a; border-radius: 5px; min-width: 28px; margin: 2px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QLabel[role="title"] { font-size: 11pt; font-weight: 600; }
QLabel[role="dim"] { color: %(dim)s; }
QLabel[role="section"] { color: %(dim)s; font-weight: 600; letter-spacing: 1px; padding-top: 6px; }
QFrame[role="card"] { background: %(panel2)s; border: 1px solid %(border)s; border-radius: 6px; }
QFrame[role="line"] { background: %(border)s; max-height: 1px; min-height: 1px; border: none; }
QPlainTextEdit[role="log"] { font-family: Consolas, "Cascadia Mono", monospace; font-size: 9pt; }
""" % {**C, "pt": FONT_PT}


def apply_theme(app: QApplication):
    """Fusion + a dark palette + the stylesheet above. Idempotent."""
    app.setStyle("Fusion")
    pal = QPalette()
    roles = {QPalette.Window: C["bg"], QPalette.WindowText: C["text"], QPalette.Base: C["base"], QPalette.AlternateBase: C["panel"],
             QPalette.ToolTipBase: C["panel2"], QPalette.ToolTipText: C["text"], QPalette.Text: C["text"],
             QPalette.Button: C["panel2"], QPalette.ButtonText: C["text"], QPalette.BrightText: "#ffffff",
             QPalette.Highlight: C["select"], QPalette.HighlightedText: "#ffffff", QPalette.Link: C["accent"],
             QPalette.PlaceholderText: C["faint"]}
    for role, color in roles.items():
        pal.setColor(role, QColor(color))
    for role in (QPalette.Text, QPalette.WindowText, QPalette.ButtonText):
        pal.setColor(QPalette.Disabled, role, QColor(C["faint"]))
    app.setPalette(pal)
    app.setStyleSheet(STYLE)


# ------------------------------------------------------------------------------------------------------------- icons
_ICON_CACHE = {}


def _path(points, close=True):
    p = QPainterPath()
    p.moveTo(*points[0])
    for pt in points[1:]:
        p.lineTo(*pt)
    if close:
        p.closeSubpath()
    return p


def _draw_icon(p: QPainter, name: str, color: QColor):
    """Glyphs in a 24x24 box, stroked in `color`; no external files."""
    pen = QPen(color, 1.9, Qt.SolidLine, Qt.RoundCap, Qt.RoundJoin)
    p.setPen(pen)
    p.setBrush(Qt.NoBrush)
    fill = QBrush(color)
    if name == "card":
        p.drawRoundedRect(QRectF(3.5, 4.5, 17, 15), 2.5, 2.5)
        p.drawEllipse(QPointF(9, 10), 1.8, 1.8)
        p.drawPolyline(QPolygonF([QPointF(4.5, 17.5), QPointF(10, 12.5), QPointF(14, 16), QPointF(16.5, 13.5), QPointF(19.5, 17)]))
    elif name == "model":
        p.drawPath(_path([(12, 2.8), (20, 7.4), (20, 16.6), (12, 21.2), (4, 16.6), (4, 7.4)]))
        p.drawPolyline(QPolygonF([QPointF(4, 7.4), QPointF(12, 12), QPointF(20, 7.4)]))
        p.drawLine(QPointF(12, 12), QPointF(12, 21.2))
    elif name == "default":
        p.drawEllipse(QPointF(12, 12), 8, 8)
        p.setBrush(fill)
        p.drawEllipse(QPointF(12, 12), 2.2, 2.2)
    elif name == "bake":
        p.setBrush(Qt.NoBrush)
        flame = QPainterPath()
        flame.moveTo(12, 2.5)
        flame.cubicTo(13, 7, 19, 9, 18.5, 15)
        flame.cubicTo(18, 19.5, 14.5, 21.5, 12, 21.5)
        flame.cubicTo(8.5, 21.5, 5.5, 19, 5.5, 15)
        flame.cubicTo(5.5, 12, 7.5, 10.5, 8.5, 8.5)
        flame.cubicTo(9.5, 10.5, 10.5, 11, 11, 10.5)
        flame.cubicTo(12, 8.5, 11, 5.5, 12, 2.5)
        p.drawPath(flame)
    elif name == "save":
        p.drawPath(_path([(4.5, 3.5), (17.5, 3.5), (20.5, 6.5), (20.5, 20.5), (4.5, 20.5)]))
        p.drawRect(QRectF(8, 3.5, 7, 5))
        p.drawRect(QRectF(7.5, 13, 9, 7.5))
    elif name == "load":
        p.drawPath(_path([(3.5, 6), (9.5, 6), (11.5, 8.5), (20.5, 8.5), (20.5, 19.5), (3.5, 19.5)]))
    elif name == "pin":
        p.drawLine(QPointF(6, 21), QPointF(6, 3.5))
        p.drawPath(_path([(6, 4.5), (19, 4.5), (15.5, 9), (19, 13.5), (6, 13.5)]))
    elif name in ("undo", "redo"):
        if name == "redo":
            p.translate(24, 0)
            p.scale(-1, 1)
        p.drawArc(QRectF(5, 7, 15, 12), 0, 150 * 16)
        p.drawPolyline(QPolygonF([QPointF(9, 3.5), QPointF(4.5, 8.5), QPointF(10.5, 10.5)]))
    elif name == "play":
        p.setBrush(fill)
        p.drawPath(_path([(7, 4.5), (19, 12), (7, 19.5)]))
    elif name == "pause":
        p.setBrush(fill)
        p.drawRoundedRect(QRectF(6, 4.5, 4, 15), 1, 1)
        p.drawRoundedRect(QRectF(14, 4.5, 4, 15), 1, 1)
    elif name in ("step_fwd", "to_end"):
        p.setBrush(fill)
        p.drawPath(_path([(5.5, 5), (15, 12), (5.5, 19)]))
        p.drawLine(QPointF(18.5, 5), QPointF(18.5, 19))
        if name == "to_end":
            p.drawPath(_path([(2.5, 5), (10, 12), (2.5, 19)]))
    elif name in ("step_back", "to_start"):
        p.setBrush(fill)
        p.drawPath(_path([(18.5, 5), (9, 12), (18.5, 19)]))
        p.drawLine(QPointF(5.5, 5), QPointF(5.5, 19))
    elif name == "camera":
        p.drawRoundedRect(QRectF(2.5, 7, 19, 12.5), 2.5, 2.5)
        p.drawEllipse(QPointF(12, 13.2), 3.6, 3.6)
        p.drawLine(QPointF(8, 7), QPointF(9.5, 4.5))
        p.drawLine(QPointF(9.5, 4.5), QPointF(14.5, 4.5))
        p.drawLine(QPointF(14.5, 4.5), QPointF(16, 7))
    elif name == "warn":
        p.drawPath(_path([(12, 3.5), (21.5, 20), (2.5, 20)]))
        p.drawLine(QPointF(12, 9.5), QPointF(12, 14.5))
        p.setBrush(fill)
        p.drawEllipse(QPointF(12, 17.4), 0.6, 0.6)
    elif name == "error":
        p.drawEllipse(QPointF(12, 12), 9, 9)
        p.drawLine(QPointF(8.3, 8.3), QPointF(15.7, 15.7))
        p.drawLine(QPointF(15.7, 8.3), QPointF(8.3, 15.7))
    elif name == "info":
        p.drawEllipse(QPointF(12, 12), 9, 9)
        p.drawLine(QPointF(12, 11), QPointF(12, 16.5))
        p.setBrush(fill)
        p.drawEllipse(QPointF(12, 7.8), 0.7, 0.7)
    elif name == "check":
        p.drawEllipse(QPointF(12, 12), 9, 9)
        p.drawPolyline(QPolygonF([QPointF(7.8, 12.3), QPointF(10.8, 15.3), QPointF(16.4, 9)]))
    elif name == "lock":
        p.drawRoundedRect(QRectF(5.5, 10.5, 13, 9.5), 2, 2)
        p.drawArc(QRectF(8, 3.5, 8, 9), 0, 180 * 16)
    elif name == "focus":
        for ax, ay, bx, by, cx, cy in ((3.5, 9, 3.5, 3.5, 9, 3.5), (15, 3.5, 20.5, 3.5, 20.5, 9),
                                      (20.5, 15, 20.5, 20.5, 15, 20.5), (9, 20.5, 3.5, 20.5, 3.5, 15)):
            p.drawPolyline(QPolygonF([QPointF(ax, ay), QPointF(bx, by), QPointF(cx, cy)]))
        p.drawEllipse(QPointF(12, 12), 2.5, 2.5)
    elif name == "grid":
        for v in (4, 9.5, 15, 20):
            p.drawLine(QPointF(v, 4), QPointF(v, 20))
            p.drawLine(QPointF(4, v), QPointF(20, v))
    elif name == "bsp":
        p.drawPolyline(QPolygonF([QPointF(2.5, 19), QPointF(8.5, 8), QPointF(12.5, 14), QPointF(15.5, 10), QPointF(21.5, 19)]))
        p.drawLine(QPointF(2.5, 19.5), QPointF(21.5, 19.5))
    elif name == "search":
        p.drawEllipse(QPointF(10.5, 10.5), 6, 6)
        p.drawLine(QPointF(15, 15), QPointF(20.5, 20.5))
    elif name == "filter":
        p.drawPath(_path([(3.5, 4.5), (20.5, 4.5), (14, 12.5), (14, 20), (10, 18), (10, 12.5)]))
    elif name == "reset":
        p.drawArc(QRectF(4.5, 4.5, 15, 15), 40 * 16, 280 * 16)
        p.drawPolyline(QPolygonF([QPointF(15.5, 2.8), QPointF(18.2, 6.6), QPointF(13.5, 7.6)]))
    elif name == "dot":
        p.setBrush(fill)
        p.setPen(Qt.NoPen)
        p.drawEllipse(QPointF(12, 12), 5, 5)
    elif name == "pilot":
        p.drawPath(_path([(12, 3), (20, 19.5), (12, 15.5), (4, 19.5)]))
    elif name == "box":
        p.drawRect(QRectF(5, 5, 14, 14))
        p.setPen(QPen(color, 1.2, Qt.DashLine))
        p.drawRect(QRectF(2.5, 2.5, 19, 19))
    elif name == "eye":
        p.drawArc(QRectF(2.5, 6, 19, 12), 0, 180 * 16)
        p.drawArc(QRectF(2.5, 6, 19, 12), 180 * 16, 180 * 16)
        p.setBrush(fill)
        p.drawEllipse(QPointF(12, 12), 2.6, 2.6)
    elif name == "loop":
        p.drawArc(QRectF(3.5, 6, 17, 12), 20 * 16, 140 * 16)
        p.drawArc(QRectF(3.5, 6, 17, 12), 200 * 16, 140 * 16)
        p.drawPolyline(QPolygonF([QPointF(18.5, 4.5), QPointF(19.5, 8.8), QPointF(15.3, 8.5)]))
        p.drawPolyline(QPolygonF([QPointF(5.5, 19.5), QPointF(4.5, 15.2), QPointF(8.7, 15.5)]))
    elif name == "x":
        p.drawLine(QPointF(6, 6), QPointF(18, 18))
        p.drawLine(QPointF(18, 6), QPointF(6, 18))
    else:   # unknown glyph: a square so a typo is visible
        p.drawRect(QRectF(5, 5, 14, 14))


def icon(name: str, color: str = None, size: int = 48) -> QIcon:
    """A vector-drawn icon (cached). `color` is a hex string; default is the normal text colour."""
    color = color or C["text"]
    key = (name, color)
    if key not in _ICON_CACHE:
        pm = QPixmap(size, size)
        pm.fill(Qt.transparent)
        p = QPainter(pm)
        p.setRenderHint(QPainter.Antialiasing)
        p.scale(size / 24.0, size / 24.0)
        _draw_icon(p, name, QColor(color))
        p.end()
        icon_ = QIcon(pm)
        dis = QPixmap(size, size)
        dis.fill(Qt.transparent)
        p = QPainter(dis)
        p.setRenderHint(QPainter.Antialiasing)
        p.scale(size / 24.0, size / 24.0)
        _draw_icon(p, name, QColor(C["faint"]))
        p.end()
        icon_.addPixmap(dis, QIcon.Disabled)
        _ICON_CACHE[key] = icon_
    return _ICON_CACHE[key]


STATE_ICON = {cp.READY: ("check", C["ok"]), cp.NEEDS_STATIC_BAKE: ("bake", C["warn"]), cp.NEEDS_SCRIPTED_BAKE: ("bake", C["warn"]),
              cp.EXCLUDED: ("lock", C["faint"]), cp.HERO_UNBAKED: ("bake", C["info"])}
SEVERITY_ICON = {cp.ERROR: ("error", C["error"]), cp.WARNING: ("warn", C["warn"]), cp.INFO: ("info", C["info"])}
STATE_COLOR = {cp.READY: C["ok"], cp.NEEDS_STATIC_BAKE: C["warn"], cp.NEEDS_SCRIPTED_BAKE: C["warn"], cp.EXCLUDED: C["dim"],
               cp.HERO_UNBAKED: C["info"]}


def rgba(color: str, alpha: float) -> str:
    """CSS rgba() for a hex colour (Qt style sheets read '#rrggbbaa' as '#aarrggbb', so never append alpha to a hex string)."""
    c = QColor(color)
    return f"rgba({c.red()}, {c.green()}, {c.blue()}, {int(alpha * 255)})"


def fmt_bytes(n: int) -> str:
    return f"{n / 1024:.0f} KB" if n < 1024 * 1024 else f"{n / 1024 / 1024:.2f} MB"


def fmt_time(ticks: int) -> str:
    seconds = ticks / S.TICKS_PER_SECOND
    return f"{int(seconds // 60)}:{seconds % 60:04.1f}"


def make_label(text="", role=None, wrap=False, selectable=False) -> QLabel:
    lab = QLabel(text)
    if role:
        lab.setProperty("role", role)
    lab.setWordWrap(wrap)
    if selectable:
        lab.setTextInteractionFlags(Qt.TextSelectableByMouse)
    return lab


def make_line() -> QFrame:
    line = QFrame()
    line.setProperty("role", "line")
    line.setFixedHeight(1)
    return line


# ---------------------------------------------------------------------------------------------------- small widgets
class Chip(QLabel):
    """A small rounded status pill (colour from the state)."""

    def __init__(self, text="", color=C["dim"], parent=None):
        super().__init__(parent)
        self.set(text, color)

    def set(self, text, color):
        self.setText(text)
        self.setStyleSheet(f"QLabel {{ background: {rgba(color, 0.18)}; color: {color}; border: 1px solid {rgba(color, 0.5)};"
                           " border-radius: 8px; padding: 1px 8px; font-weight: 600; }")
        self.setSizePolicy(QSizePolicy.Maximum, QSizePolicy.Fixed)


class SegmentedControl(QWidget):
    """Default | Model | Card (or the `options` given). `chosen(id)` fires on a click (also on the current one); value MIXED
    shows no selection."""
    chosen = Signal(str)

    # (id, label, icon glyph, icon colour key)
    OPTIONS = (("default", "Default", "default", "dim"), ("model", "Model", "model", "model"), ("card", "Card", "card", "card"))
    LOD_OPTIONS = (("auto", "Auto", "default", "dim"), ("high", "High", "model", "model"), ("low", "Low", "model", "dim"))

    def __init__(self, parent=None, options=None):
        super().__init__(parent)
        lay = QHBoxLayout(self)
        lay.setContentsMargins(0, 0, 0, 0)
        lay.setSpacing(0)
        self.buttons = {}
        options = options or self.OPTIONS
        for i, (oid, text, glyph, color) in enumerate(options):
            b = QToolButton()
            b.setText(" " + text)
            b.setIcon(icon(glyph, C[color]))
            b.setIconSize(QSize(16, 16))
            b.setToolButtonStyle(Qt.ToolButtonTextBesideIcon)
            b.setCheckable(True)
            b.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Fixed)
            b.setMinimumHeight(28)
            radius = {0: "border-top-left-radius:5px;border-bottom-left-radius:5px;",
                      len(options) - 1: "border-top-right-radius:5px;border-bottom-right-radius:5px;"}.get(i, "border-radius:0;")
            b.setStyleSheet(f"QToolButton {{ background:{C['panel2']}; border:1px solid {C['border']}; {radius} padding:3px 10px; }}"
                            f"QToolButton:hover {{ background:{C['hover']}; }}"
                            f"QToolButton:checked {{ background:{C['select_dim']}; border-color:{C['select']}; color:white; }}"
                            f"QToolButton:disabled {{ color:{C['faint']}; background:{C['panel']}; }}")
            b.clicked.connect(lambda _=False, o=oid: self.chosen.emit(o))
            lay.addWidget(b, 1)
            self.buttons[oid] = b

    def set_state(self, value, choices):
        """value: 'default'|'model'|'card'|None (nothing checked, mixed); choices: ((id, label, enabled, reason), ...)."""
        for oid, _, enabled, reason in choices:
            b = self.buttons[oid]
            b.setEnabled(enabled)
            b.setToolTip(reason or "")
            b.setChecked(value == oid)
        for b in self.buttons.values():
            if value is None:
                b.setChecked(False)


class TimelineScrubber(QWidget):
    """A custom-painted timeline: track, BSP-switch markers (blue), camera-cut markers (amber), playhead."""
    tickChanged = Signal(int)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.ticks, self.tick = 1, 0
        self.bsp_marks, self.cam_marks = [], []     # [(tick, text)], [tick]
        self.setMinimumHeight(34)
        self.setMouseTracking(True)
        self.setCursor(Qt.PointingHandCursor)
        self._drag = False

    def configure(self, ticks, bsp_marks, cam_marks):
        self.ticks = max(1, int(ticks))
        self.bsp_marks, self.cam_marks = list(bsp_marks), list(cam_marks)
        self.update()

    def set_tick(self, tick):
        if tick != self.tick:
            self.tick = tick
            self.update()

    def _x(self, tick):
        return 10 + (self.width() - 20) * tick / self.ticks

    def _tick_at(self, x):
        return int(round(max(0.0, min(1.0, (x - 10) / max(1, self.width() - 20))) * self.ticks))

    def paintEvent(self, _):
        p = QPainter(self)
        p.setRenderHint(QPainter.Antialiasing)
        h = self.height()
        track = QRectF(10, h / 2 - 3, self.width() - 20, 6)
        p.setPen(Qt.NoPen)
        p.setBrush(QColor(C["base"]))
        p.drawRoundedRect(track, 3, 3)
        p.setBrush(QColor(C["select"]))
        p.drawRoundedRect(QRectF(track.left(), track.top(), max(0.0, self._x(self.tick) - track.left()), track.height()), 3, 3)
        p.setPen(QPen(QColor(C["warn"]), 2))
        for t in self.cam_marks:
            x = self._x(t)
            p.drawLine(QPointF(x, h / 2 - 11), QPointF(x, h / 2 - 5))
        p.setPen(QPen(QColor(C["info"]), 2))
        for t, _text in self.bsp_marks:
            x = self._x(t)
            p.drawLine(QPointF(x, h / 2 + 5), QPointF(x, h / 2 + 11))
        x = self._x(self.tick)
        p.setPen(QPen(QColor("#ffffff"), 1.5))
        p.setBrush(QColor(C["accent"]))
        p.drawRoundedRect(QRectF(x - 4, h / 2 - 9, 8, 18), 3, 3)

    def mousePressEvent(self, e):
        if e.button() == Qt.LeftButton:
            self._drag = True
            self.tickChanged.emit(self._tick_at(e.position().x()))

    def mouseMoveEvent(self, e):
        if self._drag:
            self.tickChanged.emit(self._tick_at(e.position().x()))
            return
        x = e.position().x()
        for t, text in self.bsp_marks:
            if abs(self._x(t) - x) < 5:
                self.setToolTip(f"BSP switch to {text} at tick {t} ({fmt_time(t)})")
                return
        for t in self.cam_marks:
            if abs(self._x(t) - x) < 5:
                self.setToolTip(f"Camera cut at tick {t} ({fmt_time(t)})")
                return
        self.setToolTip("Drag to scrub. Blue ticks: BSP switches. Amber ticks: camera cuts.")

    def mouseReleaseEvent(self, e):
        self._drag = False


class FallbackViewport(QWidget):
    """2D plan view used when the OpenGL viewport cannot start (no driver, import error) and in headless tests.

    Same public contract as viewport.ViewportWidget so the window code never branches. Shows entity positions top-down
    (orange = card, blue-grey = model, white ring = selected) and selects by click."""
    selectionChanged = Signal(object)
    entityDoubleClicked = Signal(str)
    statusMessage = Signal(str)
    frameFailed = Signal()
    renderer_string = "Fallback 2D plan view (no OpenGL viewport)"

    def __init__(self, reason="", parent=None):
        super().__init__(parent)
        self.reason = reason
        self.entities, self.selection, self.environment = [], set(), None
        self.show_flags = dict(grid=True, bsp=True, labels=True, bounds=False, cards_as_cards=True)
        self.view_mode = "lit"
        self._camera = None
        self._zoom, self._center = 1.0, (0.0, 0.0)
        self.piloting = None
        self.setMinimumSize(320, 240)
        self.setFocusPolicy(Qt.ClickFocus)

    # -- ViewportWidget contract
    def set_catalog(self, catalog):
        self.catalog = catalog

    def set_environment(self, bsp):
        self.environment = bsp

    def set_entities(self, entities):
        self.entities = list(entities)
        self.update()

    def set_selection(self, keys):
        self.selection = set(keys)
        self.update()

    def set_view_mode(self, mode):
        self.view_mode = mode
        self.update()

    def set_show(self, **flags):
        self.show_flags.update(flags)
        self.update()

    set_show_options = set_show          # the plan view keeps unnamed flags anyway

    def frame_selection(self):
        pts = [e.position for e in self.entities if e.key in self.selection]
        if not pts:
            self.frameFailed.emit()
            return False
        self._frame(pts)
        return True

    def frame_all(self):
        self._frame([e.position for e in self.entities])

    def look_through(self, camera_state):
        self.piloting = camera_state
        self.update()

    def camera_state(self):
        return {"center": list(self._center), "zoom": self._zoom}

    def set_camera_state(self, s):
        if isinstance(s, dict) and "center" in s:
            self._center, self._zoom = tuple(s["center"]), float(s.get("zoom", 1.0))
            self.update()

    def grab_png(self, path):
        return self.grab().save(str(path))

    # -- drawing
    def _frame(self, pts):
        if not pts:
            return
        xs, ys = [p[0] for p in pts], [p[1] for p in pts]
        self._center = ((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2)
        span = max(max(xs) - min(xs), max(ys) - min(ys), 1e-3)
        self._zoom = 0.85 * min(self.width(), self.height()) / span
        self.update()

    def _screen(self, x, y):
        return QPointF(self.width() / 2 + (x - self._center[0]) * self._zoom, self.height() / 2 - (y - self._center[1]) * self._zoom)

    def paintEvent(self, _):
        p = QPainter(self)
        p.setRenderHint(QPainter.Antialiasing)
        p.fillRect(self.rect(), QColor("#17181b"))
        p.setPen(QColor(C["dim"]))
        p.drawText(12, 20, self.renderer_string)
        if self.reason:
            p.setPen(QColor(C["faint"]))
            p.drawText(12, 38, self.reason[:120])
        for e in self.entities:
            pt = self._screen(e.position[0], e.position[1])
            color = QColor(C["card"] if e.shown_as == "card" else C["model"])
            p.setPen(QPen(QColor("#ffffff"), 2) if e.key in self.selection else Qt.NoPen)
            p.setBrush(color)
            p.drawEllipse(pt, 5, 5)
            if self.show_flags.get("labels") and self._zoom > 4:
                p.setPen(QColor(C["dim"]))
                p.drawText(pt + QPointF(7, 4), e.label)

    def mousePressEvent(self, ev):
        if ev.button() != Qt.LeftButton:
            return
        best, best_d = None, 144.0
        for e in self.entities:
            pt = self._screen(e.position[0], e.position[1])
            d = (pt.x() - ev.position().x()) ** 2 + (pt.y() - ev.position().y()) ** 2
            if d < best_d:
                best, best_d = e.key, d
        mods = ev.modifiers()
        keys = set(self.selection)
        if best is None:
            keys = set() if not mods & (Qt.ControlModifier | Qt.ShiftModifier) else keys
        elif mods & Qt.ControlModifier:
            keys ^= {best}
        elif mods & Qt.ShiftModifier:
            keys.add(best)
        else:
            keys = {best}
        self.selection = keys
        self.update()
        self.selectionChanged.emit(set(keys))

    def mouseDoubleClickEvent(self, ev):
        if self.selection:
            self.entityDoubleClicked.emit(sorted(self.selection)[0])

    def wheelEvent(self, ev):
        self._zoom *= 1.15 ** (ev.angleDelta().y() / 120.0)
        self.update()


# ------------------------------------------------------------------------------------------------------------- outliner
class OutlinerTree(QTreeWidget):
    """The outliner's tree. Qt's type-ahead search is off: typing a letter jumped to (and selected) the next row that starts
    with it, so 'pick a row, press F' selected a different row. The search box above the tree is the search."""

    def keyboardSearch(self, search):
        pass


class OutlinerPanel(QWidget):
    """Scene-wide actor tree: BSP (cutscenes) -> Model -> actor, with search, filters, badges and a right-click menu."""
    selectionChanged = Signal(list)          # keys, user driven only
    contextRequested = Signal(object, list)  # global pos, keys
    filterChanged = Signal()
    activated = Signal(list)                 # double click / Enter: focus these keys

    COLS = ("Name", "Model", "Shown as", "", "", "Flags")

    def __init__(self, parent=None):
        super().__init__(parent)
        self.filter = S.OutlinerFilter()
        self._items = []
        self._by_key = {}
        self._syncing = False
        self._kinds = []
        lay = QVBoxLayout(self)
        lay.setContentsMargins(8, 8, 8, 8)
        lay.setSpacing(6)
        row = QHBoxLayout()
        row.setSpacing(6)
        self.search = QLineEdit()
        self.search.setPlaceholderText("Search name, model, kind...")
        self.search.setClearButtonEnabled(True)
        self.search.addAction(icon("search", C["dim"]), QLineEdit.LeadingPosition)
        self.search.textChanged.connect(self._on_filter_changed)
        row.addWidget(self.search, 1)
        self.filter_button = QToolButton()
        self.filter_button.setIcon(icon("filter"))
        self.filter_button.setToolTip("Filters: kind, shown as, has override, card missing")
        self.filter_button.setPopupMode(QToolButton.InstantPopup)
        self.filter_menu = QMenu(self.filter_button)
        self.filter_button.setMenu(self.filter_menu)
        row.addWidget(self.filter_button)
        lay.addLayout(row)
        self.count = make_label("", "dim")
        lay.addWidget(self.count)
        self.tree = OutlinerTree()
        self.tree.setColumnCount(len(self.COLS))
        self.tree.setHeaderLabels(self.COLS)
        self.tree.setSelectionMode(QAbstractItemView.ExtendedSelection)
        self.tree.setAlternatingRowColors(True)
        self.tree.setUniformRowHeights(True)
        self.tree.setRootIsDecorated(True)
        self.tree.setContextMenuPolicy(Qt.CustomContextMenu)
        self.tree.setIconSize(QSize(14, 14))
        head = self.tree.header()
        head.setStretchLastSection(False)
        head.setMinimumSectionSize(22)
        head.setSectionResizeMode(0, QHeaderView.Stretch)            # Name takes whatever the narrow columns leave
        head.setSectionResizeMode(1, QHeaderView.Interactive)
        for c, width in ((2, 58), (3, 24), (4, 24), (5, 54)):
            head.setSectionResizeMode(c, QHeaderView.Fixed)
            self.tree.setColumnWidth(c, width)
        self.tree.setColumnWidth(1, 96)
        self.tree.setTextElideMode(Qt.ElideMiddle)                  # 'h gun rack #12' loses its middle, never its number
        self.tree.setIndentation(14)
        self.tree.setHeaderLabels(["Name", "Model", "Shown as", "Ovr", "Card", "Flags"])
        self.tree.itemSelectionChanged.connect(self._on_selection)
        self.tree.customContextMenuRequested.connect(self._on_context)
        self.tree.itemDoubleClicked.connect(self._on_double)
        lay.addWidget(self.tree, 1)
        self._build_filter_menu()

    # -- filter UI
    def _build_filter_menu(self, kinds=()):
        m = self.filter_menu
        m.clear()
        self._kind_actions = {}
        kinds_menu = m.addMenu("Kind")
        for kind in kinds:
            a = kinds_menu.addAction(kind.replace("_", " "))
            a.setCheckable(True)
            a.setChecked(kind in self.filter.kinds)
            a.toggled.connect(self._on_filter_changed)
            self._kind_actions[kind] = a
        kinds_menu.setEnabled(bool(kinds))
        shown = m.addMenu("Shown as")
        group = QActionGroup(shown)
        self._shown_actions = {}
        for key, text in (("", "Any"), ("model", "Model"), ("card", "Card")):
            a = shown.addAction(text)
            a.setCheckable(True)
            a.setChecked(self.filter.shown_as == key)
            group.addAction(a)
            a.toggled.connect(self._on_filter_changed)
            self._shown_actions[key] = a
        self._override_action = m.addAction("Has override")
        self._override_action.setCheckable(True)
        self._override_action.setChecked(self.filter.has_override)
        self._override_action.toggled.connect(self._on_filter_changed)
        self._missing_action = m.addAction("Card missing (needs a bake)")
        self._missing_action.setCheckable(True)
        self._missing_action.setChecked(self.filter.card_missing)
        self._missing_action.toggled.connect(self._on_filter_changed)
        m.addSeparator()
        m.addAction("Clear filters").triggered.connect(self.clear_filters)

    def clear_filters(self):
        self.search.blockSignals(True)
        self.search.clear()
        self.search.blockSignals(False)
        self.filter = S.OutlinerFilter()
        self._build_filter_menu(self._kinds)
        self._update_filter_button()
        self.filterChanged.emit()

    def _on_filter_changed(self, *_):
        kinds = frozenset(k for k, a in self._kind_actions.items() if a.isChecked())
        shown = next((k for k, a in self._shown_actions.items() if a.isChecked() and k), "")
        self.filter = S.OutlinerFilter(self.search.text(), kinds, shown, self._override_action.isChecked(),
                                       self._missing_action.isChecked())
        self._update_filter_button()
        self.filterChanged.emit()

    def _update_filter_button(self):
        f = self.filter
        active = bool(f.kinds or f.shown_as or f.has_override or f.card_missing)
        self.filter_button.setIcon(icon("filter", C["accent"] if active else C["text"]))
        self.filter_button.setStyleSheet(f"QToolButton {{ border-color: {C['accent']}; }}" if active else "")

    # -- content
    def set_items(self, items, selection=(), alive=None):
        """Rebuild the tree from every item of the scene (the filter is applied here)."""
        self._items = list(items)
        kinds = sorted({i.kind for i in items}, key=lambda k: S.KIND_ORDER.index(k) if k in S.KIND_ORDER else 99)
        if kinds != self._kinds:
            self._kinds = kinds
            self._build_filter_menu(kinds)
        expanded = self._expanded_paths()
        scroll = self.tree.verticalScrollBar().value()
        shown = S.filter_items(self._items, self.filter)
        self._syncing = True
        self.tree.setUpdatesEnabled(False)
        self.tree.clear()
        self._by_key = {}
        bsp_groups = {}
        multi = len({b for i in shown for b in (i.bsp_names or ("",))}) > 1
        for item in shown:
            if item.group:                                   # gameplay layers: Layer > encounter > squad (never by model)
                parent = self.tree.invisibleRootItem()
                path = ("gameplay",)
                for depth, part in enumerate(item.group):
                    path = path + (part,)
                    parent = self._group(bsp_groups, parent, path, part, "layer" if depth == 0 else "model")
                it = QTreeWidgetItem(parent)
                it.setData(0, Qt.UserRole, item.key)
                self._fill(it, item)
                self._by_key.setdefault(item.key, []).append(it)
                continue
            for bsp in (item.bsp_names if multi and item.bsp_names else ("",)):
                parent = self.tree.invisibleRootItem()
                path = ()
                if multi:
                    path = (bsp or "(no BSP)",)
                    parent = self._group(bsp_groups, parent, path, f"BSP {bsp or '?'}", "bsp")
                path = path + (item.model_short,)
                parent = self._group(bsp_groups, parent, path, item.model_short, "model")
                it = QTreeWidgetItem(parent)
                it.setData(0, Qt.UserRole, item.key)
                self._fill(it, item)
                self._by_key.setdefault(item.key, []).append(it)
        hide_model = bool(shown) and all(i.source in ("placement", "gameplay") for i in shown)
        self.tree.setColumnHidden(1, hide_model)
        for it in self._all_groups():
            leaves = sum(1 for _ in self._leaves(it))
            if hide_model:
                it.setText(0, f"{it.text(0)}  ({leaves})")
                it.setText(1, "")
            else:
                it.setText(1, f"{leaves}")
            it.setForeground(1, QBrush(QColor(C["dim"])))
            font = it.font(0)
            font.setBold(True)
            it.setFont(0, font)
        self.tree.setUpdatesEnabled(True)
        self._restore_expanded(expanded, len(shown))
        self.tree.verticalScrollBar().setValue(scroll)
        self._syncing = False
        self.count.setText(f"{len(shown)} of {len(self._items)} shown" if self.filter.active else f"{len(self._items)} items")
        if alive is not None:
            self.set_alive(alive)
        self.set_selection(selection)

    def _group(self, cache, parent, path, text, role):
        if path not in cache:
            g = QTreeWidgetItem(parent)
            g.setText(0, text)
            g.setIcon(0, icon("bsp" if role == "bsp" else "dot" if role == "layer" else "box", C["accent"] if role == "layer" else C["dim"]))
            g.setData(0, Qt.UserRole + 1, "/".join(path))
            cache[path] = g
        return cache[path]

    def _all_groups(self):
        out, stack = [], [self.tree.invisibleRootItem()]
        while stack:
            node = stack.pop()
            for i in range(node.childCount()):
                c = node.child(i)
                if c.data(0, Qt.UserRole) is None:
                    out.append(c)
                    stack.append(c)
        return out

    def _leaves(self, node):
        for i in range(node.childCount()):
            c = node.child(i)
            if c.data(0, Qt.UserRole) is None:
                yield from self._leaves(c)
            else:
                yield c

    def _expanded_paths(self):
        return {g.data(0, Qt.UserRole + 1) for g in self._all_groups() if g.isExpanded()}

    def _restore_expanded(self, expanded, count):
        first = not expanded
        for g in self._all_groups():
            path = g.data(0, Qt.UserRole + 1)
            top = g.parent() is None or g.parent() is self.tree.invisibleRootItem()
            g.setExpanded(path in expanded or (first and (top or count <= 120)))

    def _fill(self, it, item: S.OutlinerItem):
        if item.source == "gameplay":
            it.setText(0, item.label)
            it.setIcon(0, icon("dot", C["warn"] if item.disabled else C["accent"]))
            it.setText(1, item.model_short if item.model_tag is not None else "")
            it.setText(2, item.badge.lower())
            it.setIcon(3, QIcon())
            it.setIcon(4, QIcon())
            it.setText(5, "off" if item.disabled else "")
            it.setForeground(5, QBrush(QColor(C["warn"])))
            tip = item.tooltip
            for c in (0, 1, 2, 5):
                it.setToolTip(c, tip)
            return
        card = item.shown_as == "card"
        it.setText(0, item.label)
        it.setIcon(0, icon("card" if card else "model", C["card"] if card else C["model"]))
        it.setText(1, item.model_short)
        it.setText(2, "Card" if card else "Model")
        it.setForeground(2, QBrush(QColor(C["card"] if card else C["model"])))
        font = it.font(2)
        font.setBold(item.override is not None)
        it.setFont(2, font)
        if item.override:
            it.setIcon(3, icon("dot", C["card"] if item.override == "card" else C["model"]))
            it.setToolTip(3, f"Override: {S.REP_LABEL[item.override]}")
        else:
            it.setIcon(3, QIcon())
            it.setToolTip(3, "No override (Default)")
        if item.card_state:
            name, color = STATE_ICON[item.card_state]
            if item.stale_card and item.card_state == cp.READY:
                name, color = "warn", C["warn"]
            it.setIcon(4, icon(name, color))
            it.setToolTip(4, S.STATE_TEXT.get(item.card_state, item.card_state) + (f"\n{item.card_reason}" if item.card_reason else ""))
        else:
            it.setIcon(4, QIcon())
        flags = []
        if item.disabled:
            flags.append("off")
        if item.source == "placement" and not item.in_campaign:
            flags.append("unused")
        if item.script_created:
            flags.append("script")
        if item.vehicle:
            flags.append("vehicle")
        if item.cull_distance is not None and not item.disabled:
            flags.append(f"{item.cull_distance:g}wu")
        it.setText(5, " ".join(flags))
        it.setForeground(5, QBrush(QColor(C["warn"] if "unused" in flags or "off" in flags else C["dim"])))
        tip = item.tooltip
        for c in (0, 1, 2, 5):
            it.setToolTip(c, tip)

    def update_items(self, items, alive=None):
        """Refresh the visible rows in place (override/card changes) without rebuilding; rebuild when a filter is on."""
        self._items = list(items)
        if self.filter.active:
            sel = self.selected_keys()
            self.set_items(items, sel, alive)
            return
        self._syncing = True
        for item in items:
            for it in self._by_key.get(item.key, ()):
                self._fill(it, item)
        self._syncing = False
        if alive is not None:
            self.set_alive(alive)

    def set_alive(self, alive):
        """Dim actors that do not exist at the playhead (alive: set of keys, None = all alive)."""
        dim = QBrush(QColor(C["faint"]))
        norm = QBrush(QColor(C["text"]))
        self._syncing = True
        for key, its in self._by_key.items():
            on = alive is None or key in alive
            for it in its:
                it.setForeground(0, norm if on else dim)
                it.setForeground(1, QBrush(QColor(C["dim"])) if on else dim)
        self._syncing = False

    # -- selection
    def selected_keys(self):
        seen, out = set(), []
        for it in self.tree.selectedItems():
            nodes = [it] if it.data(0, Qt.UserRole) is not None else list(self._leaves(it))
            for n in nodes:
                k = n.data(0, Qt.UserRole)
                if k not in seen:
                    seen.add(k)
                    out.append(k)
        return out

    def set_selection(self, keys, scroll=False):
        self._syncing = True
        self.tree.clearSelection()
        first = None
        for k in keys:
            for it in self._by_key.get(k, ()):
                it.setSelected(True)
                if first is None:
                    first = it
        if first is not None and scroll:
            p = first.parent()
            while p is not None:
                p.setExpanded(True)
                p = p.parent()
            self.tree.scrollToItem(first)
        self._syncing = False

    def _on_selection(self):
        if not self._syncing:
            self.selectionChanged.emit(self.selected_keys())

    def _on_context(self, pos):
        it = self.tree.itemAt(pos)
        if it is not None and not it.isSelected():
            self.tree.clearSelection()
            it.setSelected(True)
        self.contextRequested.emit(self.tree.viewport().mapToGlobal(pos), self.selected_keys())

    def _on_double(self, it, _col):
        keys = self.selected_keys()
        if keys:
            self.activated.emit(keys)


# -------------------------------------------------------------------------------------------------------------- details
class CardRow(QFrame):
    """One model's card status: state, VRAM, clips, reason and its Bake button (disabled with the reason when excluded)."""
    bakeRequested = Signal(object)

    def __init__(self, req: S.CardRequirement, parent=None):
        super().__init__(parent)
        self.req = req
        self.setProperty("role", "card")
        lay = QVBoxLayout(self)
        lay.setContentsMargins(10, 8, 10, 8)
        lay.setSpacing(4)
        top = QHBoxLayout()
        top.setSpacing(6)
        glyph, color = STATE_ICON[req.state]
        pm = QLabel()
        pm.setPixmap(icon(glyph, color).pixmap(16, 16))
        top.addWidget(pm)
        title = make_label(req.title)
        title.setStyleSheet("font-weight:600;")
        title.setToolTip(req.model_name)
        top.addWidget(title, 1)
        top.addWidget(Chip(req.state_text, STATE_COLOR.get(req.state, C["dim"])))
        lay.addLayout(top)
        bits = [f"{len(req.keys)} selected"]
        if req.scene:
            bits.append(req.scene)
        if req.bytes:
            bits.append(f"~{fmt_bytes(req.bytes)} VRAM")
        if req.clips_text:
            bits.append(req.clips_text)
        lay.addWidget(make_label("  -  ".join(bits), "dim"))
        if req.reason and not req.ready:
            lay.addWidget(make_label(req.reason, "dim", wrap=True))
        elif req.ready and req.stale:
            lay.addWidget(make_label("Baked from an older version of this model; rebake recommended.", "dim", wrap=True))
        if req.can_bake or req.excluded:
            btn = QPushButton(icon("bake", C["warn"]), " " + (req.bake_label if req.can_bake else "Cannot be baked"))
            btn.setEnabled(req.can_bake)
            if req.excluded:
                btn.setToolTip(req.disabled_reason)
            else:
                btn.setToolTip("Runs the bake commands for this model. You see a live log and can cancel.")
            btn.clicked.connect(lambda: self.bakeRequested.emit(self.req))
            lay.addWidget(btn)


class DetailsPanel(QWidget):
    """Shows only the controls shared by every selected item (state.shared_fields decides which)."""
    representationChosen = Signal(str)
    lodChosen = Signal(str)             # 'auto' | 'high' | 'low'
    modelChosen = Signal(object)
    variantChanged = Signal(object)
    cullChanged = Signal(object)        # float wu or None (Default)
    enabledChanged = Signal(bool)
    bakeRequested = Signal(object)
    bakeAllRequested = Signal()
    showAllModelsChanged = Signal(bool)
    CARDS_MAX_HEIGHT = 230

    def __init__(self, parent=None):
        super().__init__(parent)
        self._updating = False
        outer = QVBoxLayout(self)
        outer.setContentsMargins(0, 0, 0, 0)
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QFrame.NoFrame)
        scroll.setStyleSheet("QScrollArea { border: none; background: transparent; }")
        outer.addWidget(scroll, 1)
        body = QWidget()
        scroll.setWidget(body)
        self.lay = QVBoxLayout(body)
        self.lay.setContentsMargins(12, 12, 12, 12)
        self.lay.setSpacing(8)
        self.header = make_label("Nothing selected", "title")
        self.sub = make_label("", "dim", wrap=True)
        self.lay.addWidget(self.header)
        self.lay.addWidget(self.sub)
        self.info = QFormLayout()
        self.info.setLabelAlignment(Qt.AlignRight)
        self.info.setHorizontalSpacing(12)
        self.info.setVerticalSpacing(3)
        self.info_host = QWidget()
        self.info_host.setLayout(self.info)
        self.lay.addWidget(self.info_host)
        # representation
        self.rep_title = make_label("REPRESENTATION", "section")
        self.rep = SegmentedControl()
        self.rep.chosen.connect(self._rep_chosen)
        self.shown = make_label("", "dim", wrap=True)
        self.rep_note = make_label("", "dim", wrap=True)
        for w in (self.rep_title, self.rep, self.shown, self.rep_note):
            self.lay.addWidget(w)
        # character LOD (Dreamcast departure: src/level.c draw_models character LOD rule)
        self.lod_title = make_label("LOD", "section")
        self.lod = SegmentedControl(options=SegmentedControl.LOD_OPTIONS)
        self.lod.setToolTip("Auto: the low version past 9 wu or while the frame is over 5000 triangles. "
                            "High: never lowered. Low: always the low version.")
        self.lod.chosen.connect(self._lod_chosen)
        self.lod_note = make_label("", "dim", wrap=True)
        for w in (self.lod_title, self.lod, self.lod_note):
            self.lay.addWidget(w)
            w.setVisible(False)
        # model swap
        self.model_title = make_label("MODEL", "section")
        self.model = QComboBox()
        self.model.setEditable(True)
        self.model.setInsertPolicy(QComboBox.NoInsert)
        comp = self.model.completer()
        comp.setFilterMode(Qt.MatchContains)
        comp.setCaseSensitivity(Qt.CaseInsensitive)
        self.model.activated.connect(self._model_activated)
        model_row = QHBoxLayout()
        model_row.addWidget(self.model, 1)
        self.model_reset = QToolButton()
        self.model_reset.setIcon(icon("reset"))
        self.model_reset.setToolTip("Back to the scenario's model")
        self.model_reset.clicked.connect(lambda: self.modelChosen.emit(None))
        model_row.addWidget(self.model_reset)
        self.model_all = QCheckBox("Show all models")
        self.model_all.setToolTip("Normally only models of the families this kind uses (advisory; the validator only warns).")
        self.model_all.toggled.connect(lambda v: None if self._updating else self.showAllModelsChanged.emit(v))
        self.model_note = make_label("", "dim", wrap=True)
        self.model_box = QWidget()
        mb = QVBoxLayout(self.model_box)
        mb.setContentsMargins(0, 0, 0, 0)
        mb.setSpacing(4)
        mb.addWidget(self.model_title)
        mb.addLayout(model_row)
        mb.addWidget(self.model_all)
        mb.addWidget(self.model_note)
        self.lay.addWidget(self.model_box)
        # variant
        self.variant_box = QWidget()
        vb = QVBoxLayout(self.variant_box)
        vb.setContentsMargins(0, 0, 0, 0)
        vb.setSpacing(4)
        vb.addWidget(make_label("VARIANT (PERMUTATION)", "section"))
        vrow = QHBoxLayout()
        self.variant_override = QCheckBox("Override")
        self.variant_override.toggled.connect(self._variant_toggled)
        self.variant = QSpinBox()
        self.variant.setRange(-32768, 32767)
        self.variant.valueChanged.connect(self._variant_changed)
        vrow.addWidget(self.variant_override)
        vrow.addWidget(self.variant, 1)
        vb.addLayout(vrow)
        self.variant_note = make_label("", "dim", wrap=True)
        vb.addWidget(self.variant_note)
        self.lay.addWidget(self.variant_box)
        # Dreamcast-only placement tuning: draw distance and enabled (departures from OpenCE the user chooses)
        self.dc_box = QWidget()
        db = QVBoxLayout(self.dc_box)
        db.setContentsMargins(0, 0, 0, 0)
        db.setSpacing(4)
        db.addWidget(make_label("DREAMCAST TUNING", "section"))
        self.enabled = QCheckBox("Exists on the Dreamcast")
        self.enabled.setToolTip("Unticked: the placement is left out of the .pl files, the object is not in the build. "
                                "OpenCE creates it; this is a user departure. Devices cannot be disabled.")
        self.enabled.toggled.connect(self._enabled_toggled)
        db.addWidget(self.enabled)
        crow = QHBoxLayout()
        self.cull_override = QCheckBox("Draw distance")
        self.cull_override.setToolTip("Stop drawing the placement beyond this many world units (src/level.c placement_reach). "
                                      "Default: 15 wu as a model, 88 wu as a card.")
        self.cull_override.toggled.connect(self._cull_toggled)
        self.cull = QDoubleSpinBox()
        self.cull.setRange(0.1, 6553.5)
        self.cull.setDecimals(1)
        self.cull.setSingleStep(1.0)
        self.cull.setSuffix(" wu")
        self.cull.setKeyboardTracking(False)
        self.cull.valueChanged.connect(self._cull_changed)
        crow.addWidget(self.cull_override)
        crow.addWidget(self.cull, 1)
        db.addLayout(crow)
        self.dc_note = make_label("", "dim", wrap=True)
        db.addWidget(self.dc_note)
        self.lay.addWidget(self.dc_box)
        self.dc_box.setVisible(False)
        self.notes = make_label("", "dim", wrap=True)
        self.lay.addWidget(self.notes)
        self.lay.addStretch(1)
        # cards: a footer pinned under the scrolling controls, so the card state and the Bake button are never below the fold
        self.footer = QFrame()
        self.footer.setObjectName("detailsFooter")
        self.footer.setStyleSheet(f"QFrame#detailsFooter {{ border-top: 1px solid {C['border']}; }}")
        fl = QVBoxLayout(self.footer)
        fl.setContentsMargins(12, 8, 12, 10)
        fl.setSpacing(6)
        self.cards_title = make_label("CARD STATUS", "section")
        fl.addWidget(self.cards_title)
        self.cards_host = QWidget()
        self.cards_lay = QVBoxLayout(self.cards_host)
        self.cards_lay.setContentsMargins(0, 0, 0, 0)
        self.cards_lay.setSpacing(6)
        self.cards_scroll = QScrollArea()
        self.cards_scroll.setWidgetResizable(True)
        self.cards_scroll.setFrameShape(QFrame.NoFrame)
        self.cards_scroll.setStyleSheet("QScrollArea { border: none; background: transparent; }")
        self.cards_scroll.setWidget(self.cards_host)
        fl.addWidget(self.cards_scroll)
        self.bake_all = QPushButton(icon("bake", C["warn"]), " Bake all missing for selection")
        self.bake_all.clicked.connect(self.bakeAllRequested)
        fl.addWidget(self.bake_all)
        outer.addWidget(self.footer)
        self.footer.setVisible(False)
        self._variant_source = 0

    # -- slots
    def _rep_chosen(self, oid):
        if not self._updating:
            self.representationChosen.emit(oid)

    def _lod_chosen(self, oid):
        if not self._updating:
            self.lodChosen.emit(oid)

    def _model_activated(self, index):
        if self._updating:
            return
        tag = self.model.itemData(index)
        if tag is not None:
            self.modelChosen.emit(int(tag))

    def _variant_toggled(self, on):
        self.variant.setEnabled(on)
        if self._updating:
            return
        self.variantChanged.emit(self.variant.value() if on else None)

    def _variant_changed(self, value):
        if not self._updating and self.variant_override.isChecked():
            self.variantChanged.emit(int(value))

    def _cull_toggled(self, on):
        self.cull.setEnabled(on)
        if self._updating:
            return
        self.cullChanged.emit(float(self.cull.value()) if on else None)

    def _cull_changed(self, value):
        if not self._updating and self.cull_override.isChecked():
            self.cullChanged.emit(float(value))

    def _enabled_toggled(self, on):
        if not self._updating:
            self.enabledChanged.emit(bool(on))

    # -- display
    def show_fields(self, f: S.SharedFields, show_all_models=False):
        self._updating = True
        try:
            self._show(f, show_all_models)
        finally:
            self._updating = False

    def _clear_form(self):
        while self.info.rowCount():
            self.info.removeRow(0)

    def _value_text(self, v):
        return "mixed" if v is S.MIXED else str(v)

    def _show(self, f, show_all_models):
        self.header.setText(f.header)
        one = f.count == 1
        self.sub.setVisible(one)
        self._clear_form()
        for label, value in [*f.info, *f.extras]:
            lab = make_label(f"{self._value_text(value)}")
            if value is S.MIXED:
                lab.setStyleSheet(f"color:{C['warn']}; font-style:italic;")
            lab.setWordWrap(True)
            lab.setTextInteractionFlags(Qt.TextSelectableByMouse)
            key = make_label(label, "dim")
            self.info.addRow(key, lab)
        self.info_host.setVisible(f.count > 0)
        has_rep = f.representation.visible
        for w in (self.rep_title, self.rep, self.shown):
            w.setVisible(has_rep)
        if has_rep:
            value = f.representation.value
            sel = None if value is S.MIXED else {None: "default", "mesh": "model", "card": "card"}[value]
            self.rep.set_state(sel, f.representation.choices)
            shown = f.shown_as
            if shown is S.MIXED:
                self.shown.setText("Shown on the Dreamcast as: mixed")
            else:
                self.shown.setText(f"Shown on the Dreamcast as: {'a card (impostor)' if shown == 'card' else 'the model'}")
            reasons = [c[3] for c in f.representation.choices if not c[2] and c[3]]
            self.rep_note.setText(" ".join(dict.fromkeys(reasons)) if reasons else "")
            if value is S.MIXED:
                self.rep_note.setText(("The selection disagrees: pick one to apply it to all. " + self.rep_note.text()).strip())
        self.rep_note.setVisible(bool(self.rep_note.text()) and has_rep)
        # character LOD
        has_lod = f.lod.visible
        self.lod_title.setVisible(has_lod)
        self.lod.setVisible(has_lod)
        note = ""
        if has_lod:
            value = f.lod.value
            self.lod.set_state(None if value is S.MIXED else {None: "auto", "high": "high", "low": "low"}[value], f.lod.choices)
            note = f.lod.reason
            if value is S.MIXED:
                note = ("The selection disagrees: pick one to apply it to all. " + note).strip()
        self.lod_note.setText(note)
        self.lod_note.setVisible(has_lod and bool(note))
        # model swap
        self.model_box.setVisible(f.model.visible)
        if f.model.visible:
            self.model.clear()
            for tag, label, _en, tip in f.model.choices:
                self.model.addItem(f"{label}   ({tip.split(chr(92))[0]})", tag)
            idx = self.model.findData(f.model.value)
            self.model.setCurrentIndex(max(0, idx))
            self.model_all.setChecked(show_all_models)
            self.model_note.setText(f.model.reason)
            self.model_note.setVisible(bool(f.model.reason))
        # variant
        self.variant_box.setVisible(f.variant.visible)
        if f.variant.visible:
            v = f.variant.value
            effective = next((c[1] for c in f.variant.choices if c[0] == "effective"), 0)
            mixed = v is S.MIXED
            on = v is not None and not mixed
            self.variant_override.setChecked(on)
            self.variant.setEnabled(on)
            self.variant.setValue(int(v) if on else (int(effective) if effective is not S.MIXED else 0))
            self.variant_note.setText("Variants differ across the selection; set one to apply it to all." if mixed else
                                      ("Using the scenario's variant." if not on else "Overridden for the selected actors."))
        # Dreamcast tuning (placements only)
        self.dc_box.setVisible(f.cull.visible or f.enabled.visible)
        self.enabled.setVisible(f.enabled.visible)
        self.cull_override.setVisible(f.cull.visible)
        self.cull.setVisible(f.cull.visible)
        notes = []
        if f.enabled.visible:
            v = f.enabled.value
            self.enabled.setTristate(v is S.MIXED)
            self.enabled.setCheckState(Qt.PartiallyChecked if v is S.MIXED else (Qt.Checked if v else Qt.Unchecked))
            self.enabled.setEnabled(f.enabled.enabled)
            if f.enabled.reason:
                notes.append(f.enabled.reason)
            if v is S.MIXED:
                notes.append("Some selected placements are disabled; tick or untick to apply to all.")
        if f.cull.visible:
            v = f.cull.value
            mixed = v is S.MIXED
            on = v is not None and not mixed
            self.cull_override.setChecked(on)
            self.cull_override.setEnabled(f.cull.enabled)
            self.cull.setEnabled(on and f.cull.enabled)
            self.cull.setValue(float(v) if on else S.DEFAULT_REACH_MODEL)
            if mixed:
                notes.append("Draw distances differ across the selection; set one to apply it to all.")
            if f.cull.reason:
                notes.append(f.cull.reason)
        self.dc_note.setText(" ".join(dict.fromkeys(notes)))
        self.dc_note.setVisible(bool(notes))
        # cards
        while self.cards_lay.count():
            w = self.cards_lay.takeAt(0).widget()
            if w is not None:
                w.deleteLater()
        self.cards_title.setVisible(bool(f.cards))
        self.cards_scroll.setVisible(bool(f.cards))
        rows_height = 0
        for req in f.cards[:40]:
            row = CardRow(req)
            row.bakeRequested.connect(self.bakeRequested)
            self.cards_lay.addWidget(row)
            rows_height += row.sizeHint().height() + self.cards_lay.spacing()
        if len(f.cards) > 40:
            self.cards_lay.addWidget(make_label(f"... and {len(f.cards) - 40} more models", "dim"))
            rows_height += 24
        self.cards_scroll.setFixedHeight(max(0, min(rows_height, self.CARDS_MAX_HEIGHT)))      # the card list scrolls inside the footer
        self.bake_all.setVisible(f.bake_all.visible)
        self.bake_all.setEnabled(f.bake_all.enabled)
        self.bake_all.setToolTip(f.bake_all.reason or "Bake every model above that needs it, in one run.")
        n = f.bake_all.value if isinstance(f.bake_all.value, int) else 0
        self.bake_all.setText(f" Bake all missing for selection ({n})" if n else " Bake all missing for selection")
        self.footer.setVisible(bool(f.cards) or f.bake_all.visible)
        self.notes.setText("\n".join(f.notes))
        self.notes.setVisible(bool(f.notes))
        if one:
            self.sub.setText("")


# ---------------------------------------------------------------------------------------------------- issues / budget
class BarDelegate(QStyledItemDelegate):
    """Draws the card-VRAM bar of a budget row: fill = bytes / cap, mark = where the free-VRAM reserve starts."""

    def paint(self, painter, option, index):
        data = index.data(Qt.UserRole)
        if not data:
            return super().paint(painter, option, index)
        fraction, reserve_at, level = data
        painter.save()
        painter.setRenderHint(QPainter.Antialiasing)
        if option.state & QtWidgets.QStyle.State_Selected:
            painter.fillRect(option.rect, option.palette.highlight())
        r = QRectF(option.rect).adjusted(6, 7, -6, -7)
        painter.setPen(Qt.NoPen)
        painter.setBrush(QColor(C["base"]))
        painter.drawRoundedRect(r, 3, 3)
        color = {"ok": C["ok"], "tight": C["warn"], "over": C["error"]}[level]
        painter.setBrush(QColor(color))
        painter.drawRoundedRect(QRectF(r.left(), r.top(), max(2.0, r.width() * min(1.0, fraction)), r.height()), 3, 3)
        painter.setPen(QPen(QColor(255, 255, 255, 170), 1))
        x = r.left() + r.width() * reserve_at
        painter.drawLine(QPointF(x, r.top() - 2), QPointF(x, r.bottom() + 2))
        painter.restore()


class IssuesPanel(QTabWidget):
    """Bottom dock: validator issues (click selects the offenders) and the per-scene/BSP card VRAM budget."""
    keysActivated = Signal(list)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setDocumentMode(True)
        self._issues = []
        page = QWidget()
        pl = QVBoxLayout(page)
        pl.setContentsMargins(8, 8, 8, 8)
        top = QHBoxLayout()
        self.summary = make_label("", "dim")
        top.addWidget(self.summary, 1)
        self.show_info = QCheckBox("Show info")
        self.show_info.toggled.connect(lambda _: self._fill())
        top.addWidget(self.show_info)
        pl.addLayout(top)
        self.issue_tree = QTreeWidget()
        self.issue_tree.setHeaderLabels(["", "Where", "Message"])
        self.issue_tree.setRootIsDecorated(False)
        self.issue_tree.setAlternatingRowColors(True)
        self.issue_tree.setUniformRowHeights(True)
        self.issue_tree.setIconSize(QSize(14, 14))
        self.issue_tree.header().setSectionResizeMode(0, QHeaderView.Fixed)
        self.issue_tree.setColumnWidth(0, 26)
        self.issue_tree.setColumnWidth(1, 150)
        self.issue_tree.header().setStretchLastSection(True)
        self.issue_tree.itemClicked.connect(self._issue_clicked)
        self.issue_tree.itemActivated.connect(self._issue_clicked)
        pl.addWidget(self.issue_tree, 1)
        self.addTab(page, "Issues")
        bpage = QWidget()
        bl = QVBoxLayout(bpage)
        bl.setContentsMargins(8, 8, 8, 8)
        self.budget_note = make_label("", "dim", wrap=True)
        bl.addWidget(self.budget_note)
        self.budget_tree = QTreeWidget()
        self.budget_tree.setHeaderLabels(["Scope", "Cards", "VRAM (cap 4 MB cutscene / 2 MB level; line = free-VRAM reserve)", "Status"])
        self.budget_tree.setAlternatingRowColors(True)
        self.budget_tree.setUniformRowHeights(True)
        self.budget_tree.setIconSize(QSize(14, 14))
        self.budget_tree.setItemDelegateForColumn(2, BarDelegate(self.budget_tree))
        self.budget_tree.header().setStretchLastSection(False)
        self.budget_tree.header().setSectionResizeMode(0, QHeaderView.Interactive)
        self.budget_tree.header().setSectionResizeMode(2, QHeaderView.Stretch)
        self.budget_tree.setColumnWidth(0, 240)
        self.budget_tree.setColumnWidth(1, 110)
        self.budget_tree.setColumnWidth(3, 190)
        self.budget_tree.itemClicked.connect(self._budget_clicked)
        bl.addWidget(self.budget_tree, 1)
        self.addTab(bpage, "Budget")

    # -- issues
    def set_issues(self, issues):
        self._issues = list(issues)
        self._fill()

    def _fill(self):
        self.issue_tree.clear()
        counts = {cp.ERROR: 0, cp.WARNING: 0, cp.INFO: 0}
        for i in self._issues:
            counts[i.severity] += 1
        for issue in self._issues:
            if issue.severity == cp.INFO and not self.show_info.isChecked():
                continue
            it = QTreeWidgetItem(self.issue_tree)
            name, color = SEVERITY_ICON[issue.severity]
            it.setIcon(0, icon(name, color))
            it.setText(1, issue.code.replace("_", " "))
            it.setText(2, issue.message)
            it.setToolTip(2, issue.message + (f"\n{len(issue.keys)} item(s): click to select" if issue.keys else ""))
            it.setData(0, Qt.UserRole, list(issue.keys))
            if issue.severity == cp.INFO:
                for c in (1, 2):
                    it.setForeground(c, QBrush(QColor(C["dim"])))
        e, w, n = counts[cp.ERROR], counts[cp.WARNING], counts[cp.INFO]
        self.summary.setText(f"{e} error{'s' * (e != 1)}, {w} warning{'s' * (w != 1)}, {n} info" + ("   -  nothing wrong" if not (e or w) else ""))
        color = C["error"] if e else C["warn"] if w else C["ok"]
        self.setTabIcon(0, icon("error" if e else "warn" if w else "check", color))
        self.setTabText(0, f"Issues ({e + w})" if e + w else "Issues")

    def _issue_clicked(self, item, _col=0):
        keys = item.data(0, Qt.UserRole) or []
        if keys:
            self.keysActivated.emit(list(keys))

    # -- budget
    def set_budget(self, budget, scene_name=None, bsp_names=()):
        t = self.budget_tree
        t.clear()
        notes = list(budget.get("notes", []))
        caps = budget.get("caps", {})
        reserve = caps.get("reserve_bytes", 786432)

        def add(parent, scope, entry, cap, note=""):
            total = entry["card_bytes"]
            level = "over" if entry["over_cap"] else "tight" if entry["tight"] else "ok"
            row = QTreeWidgetItem(parent)
            row.setText(0, scope)
            row.setText(1, f"{len(entry['card_models'])} / {fmt_bytes(total)}")
            row.setData(2, Qt.UserRole, (total / cap if cap else 0.0, max(0.0, (cap - reserve) / cap) if cap else 1.0, level))
            row.setText(3, {"over": f"over the cap by {fmt_bytes(total - cap)}", "tight": f"within {fmt_bytes(reserve)} of the cap",
                            "ok": f"{fmt_bytes(cap - total)} headroom"}[level])
            row.setForeground(3, QBrush(QColor({"over": C["error"], "tight": C["warn"], "ok": C["dim"]}[level])))
            row.setIcon(0, icon({"over": "error", "tight": "warn", "ok": "check"}[level], {"over": C["error"], "tight": C["warn"], "ok": C["ok"]}[level]))
            keys = []
            for m in entry["card_models"]:
                child = QTreeWidgetItem(row)
                child.setText(0, S.short_name(m["name"]) or f"tag {m['tag']}")
                child.setText(1, fmt_bytes(m["bytes"]))
                glyph, color = STATE_ICON.get(m.get("state", cp.READY), ("check", C["ok"]))
                child.setIcon(0, icon(glyph, color))
                child.setText(3, S.STATE_TEXT.get(m.get("state"), ""))
                child.setForeground(3, QBrush(QColor(C["dim"])))
                child.setData(0, Qt.UserRole + 2, list(m.get("keys", [])))
                keys += list(m.get("keys", []))
            row.setData(0, Qt.UserRole + 2, keys)
            if scene_name and scope.startswith(scene_name + " "):
                font = row.font(0)
                font.setBold(True)
                row.setFont(0, font)
            return row

        cut = QTreeWidgetItem(t, ["Cutscenes"])
        cut.setForeground(0, QBrush(QColor(C["dim"])))
        for entry in budget.get("scenes", []):
            add(cut, f"{entry['scene']} / {entry['bsp_name']}", entry, entry["cap_bytes"])
        if not budget.get("scenes"):
            QTreeWidgetItem(cut, ["no cards in any cutscene BSP"])
        lvl = QTreeWidgetItem(t, ["Level (gameplay)"])
        lvl.setForeground(0, QBrush(QColor(C["dim"])))
        for entry in budget.get("gameplay", []):
            add(lvl, f"level / {entry['bsp_name']}", entry, entry["cap_bytes"])
        if not budget.get("gameplay"):
            QTreeWidgetItem(lvl, ["no data (placements.json missing)"])
        t.expandAll()
        self.budget_note.setText("Estimates from the baked blob sizes (upper bound). The runtime also needs the free-VRAM reserve left "
                                 "after BSP and mesh textures, so a row near the cap may still fall back to models. " + " ".join(notes))

    def _budget_clicked(self, item, _col=0):
        keys = item.data(0, Qt.UserRole + 2) or []
        if keys:
            self.keysActivated.emit(list(keys))


# -------------------------------------------------------------------------------------------------------------- timeline
class TimelinePanel(QWidget):
    """Cutscene transport: scrub, play/pause (real time, 30 ticks/s), step, loop, pilot the shot camera."""
    tickChanged = Signal(int)
    playToggled = Signal(bool)
    stepRequested = Signal(int)
    pilotToggled = Signal(bool)
    loopToggled = Signal(bool)

    def __init__(self, parent=None):
        super().__init__(parent)
        lay = QHBoxLayout(self)
        lay.setContentsMargins(10, 6, 10, 6)
        lay.setSpacing(6)

        def tool(glyph, tip, checkable=False):
            b = QToolButton()
            b.setIcon(icon(glyph))
            b.setIconSize(QSize(18, 18))
            b.setToolTip(tip)
            b.setCheckable(checkable)
            return b

        self.b_start = tool("to_start", "Jump to start (Home of the timeline)")
        self.b_back = tool("step_back", "Step back one tick (Alt+Left)")
        self.b_play = tool("play", "Play / pause in real time, 30 ticks per second (Alt+P)")
        self.b_fwd = tool("step_fwd", "Step forward one tick (Alt+Right)")
        self.b_end = tool("to_end", "Jump to the end")
        self.b_loop = tool("loop", "Loop the scene", True)
        for b in (self.b_start, self.b_back, self.b_play, self.b_fwd, self.b_end):
            lay.addWidget(b)
        self.scrub = TimelineScrubber()
        lay.addWidget(self.scrub, 1)
        self.spin = QSpinBox()
        self.spin.setPrefix("tick ")
        self.spin.setMaximumWidth(120)
        self.spin.setKeyboardTracking(False)
        lay.addWidget(self.spin)
        self.time = make_label("0:00.0 / 0:00.0")
        self.time.setMinimumWidth(110)
        lay.addWidget(self.time)
        lay.addWidget(self.b_loop)
        self.b_pilot = QToolButton()
        self.b_pilot.setCheckable(True)
        self.b_pilot.setIcon(icon("camera"))
        self.b_pilot.setText(" Pilot camera")
        self.b_pilot.setToolButtonStyle(Qt.ToolButtonTextBesideIcon)
        self.b_pilot.setToolTip("Look through the cinematic camera at the playhead (read only). Untick to return to the free camera.")
        lay.addWidget(self.b_pilot)
        self._ticks = 1
        self._playing = False
        self.b_start.clicked.connect(lambda: self.tickChanged.emit(0))
        self.b_end.clicked.connect(lambda: self.tickChanged.emit(self._ticks))
        self.b_back.clicked.connect(lambda: self.stepRequested.emit(-1))
        self.b_fwd.clicked.connect(lambda: self.stepRequested.emit(1))
        self.b_play.clicked.connect(lambda: self.playToggled.emit(not self._playing))
        self.b_loop.toggled.connect(self.loopToggled)
        self.b_pilot.toggled.connect(self.pilotToggled)
        self.scrub.tickChanged.connect(self.tickChanged)
        self.spin.valueChanged.connect(self._spin_changed)
        self._blocked = False

    def _spin_changed(self, v):
        if not self._blocked:
            self.tickChanged.emit(int(v))

    def configure(self, ticks, bsp_marks, cam_marks):
        self._ticks = max(1, int(ticks))
        self._blocked = True
        self.spin.setRange(0, self._ticks)
        self._blocked = False
        self.scrub.configure(self._ticks, bsp_marks, cam_marks)
        self.set_tick(0)

    def set_tick(self, tick):
        self._blocked = True
        self.spin.setValue(int(tick))
        self._blocked = False
        self.scrub.set_tick(int(tick))
        self.time.setText(f"{fmt_time(int(tick))} / {fmt_time(self._ticks)}")

    def set_playing(self, playing):
        self._playing = playing
        self.b_play.setIcon(icon("pause" if playing else "play"))

    def set_pilot(self, on, enabled=True):
        self.b_pilot.blockSignals(True)
        self.b_pilot.setChecked(on)
        self.b_pilot.setEnabled(enabled)
        self.b_pilot.blockSignals(False)


# --------------------------------------------------------------------------------------------------------------- dialogs
CONTROLS_ROWS = (
    ("Hold Right Mouse", "Fly mode: the cursor hides, the mouse looks (drag right turns right, drag up looks up). Release ends it, Esc cancels."),
    ("W / S / A / D (while flying)", "Forward / back / strafe left / strafe right"),
    ("E or Space / Q or C (while flying)", "Up / down"),
    ("Shift (while flying)", "Boost x4"),
    ("Mouse wheel (while flying)", "Camera speed, levels 1 to 8"),
    ("Mouse wheel", "Dolly along the view direction"),
    ("Middle Mouse drag", "Pan (truck / pedestal), the scene follows the cursor"),
    ("Left Mouse drag", "Left/right turns, up/down moves forward and back"),
    ("Alt + Left Mouse drag", "Orbit around the pivot (selection centre, else the last focus point)"),
    ("Alt + Right Mouse drag", "Dolly toward / away from the pivot"),
    ("Alt + Middle Mouse drag", "Pan"),
    ("Click", "Select; Ctrl+click toggles, Shift+click adds, click on empty space deselects"),
    ("Ctrl + A", "Select all"),
    ("Ctrl + Alt + Left Mouse drag", "Marquee select (Shift adds). B toggles the box-select tool: plain drag then marquees (an addition to UE)."),
    ("Double-click", "Focus the item"),
    ("F  /  Home", "Focus the selection  /  frame everything"),
    ("Ctrl + 1..9  /  1..9", "Store / jump to a camera bookmark"),
    ("G", "Game view: hides the grid, labels and overlays"),
    ("Ctrl+Z / Ctrl+Y", "Undo / redo any representation, LOD, model, variant, draw-distance or enabled edit"),
    ("Alt+P, Alt+Left, Alt+Right", "Cutscene: play/pause, step back, step forward one tick"),
)


class ControlsDialog(QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Viewport controls")
        self.resize(760, 560)
        lay = QVBoxLayout(self)
        lay.addWidget(make_label("Viewport navigation (Unreal Engine 5)", "title"))
        rows = "".join(f"<tr><td style='padding:4px 14px 4px 0; color:{C['card']}; white-space:nowrap;'><b>{a}</b></td>"
                       f"<td style='padding:4px 0;'>{b}</td></tr>" for a, b in CONTROLS_ROWS)
        view = QLabel(f"<table>{rows}</table>")
        view.setWordWrap(True)
        view.setTextFormat(Qt.RichText)
        scroll = QScrollArea()
        scroll.setWidget(view)
        scroll.setWidgetResizable(True)
        lay.addWidget(scroll, 1)
        keys_note = make_label("Viewport hotkeys only fire while the viewport has keyboard focus, never while you type in a field.", "dim", wrap=True)
        lay.addWidget(keys_note)
        close = QPushButton("Close")
        close.clicked.connect(self.accept)
        lay.addWidget(close, 0, Qt.AlignRight)


class ConvertCardDialog(QDialog):
    """'N models have no card': Bake now / Keep as Model / Cancel."""

    def __init__(self, plan: S.ConvertPlan, parent=None):
        super().__init__(parent)
        self.choice = "cancel"
        self.setWindowTitle("Models without a card")
        self.setMinimumWidth(520)
        lay = QVBoxLayout(self)
        reqs, excl = plan.requirements, plan.excluded
        n = len(reqs) + len(excl)
        head = make_label(f"{n} model{'s' if n != 1 else ''} {'has' if n == 1 else 'have'} no usable card", "title")
        lay.addWidget(head)
        lay.addWidget(make_label("A model without a card is drawn as a model on the Dreamcast even when it is set to Card. "
                                 "Bake the card now, or keep these as Model and convert only the rest.", "dim", wrap=True))
        lst = QListWidget()
        lst.setSelectionMode(QAbstractItemView.NoSelection)
        for r in reqs:
            it = QListWidgetItem(icon(*STATE_ICON[r.state]), f"{r.title}   -   {r.state_text}   ({len(r.keys)} selected, ~{fmt_bytes(max(r.bytes, 91574))})")
            it.setToolTip(r.reason)
            lst.addItem(it)
        for r in excl:
            it = QListWidgetItem(icon("lock", C["faint"]), f"{r.title}   -   cannot be a card: {r.reason}")
            it.setToolTip(r.reason)
            lst.addItem(it)
        lst.setMinimumHeight(min(260, 40 + 24 * n))
        lay.addWidget(lst)
        if excl:
            lay.addWidget(make_label("Models that can never be cards stay as Model.", "dim", wrap=True))
        row = QHBoxLayout()
        row.addStretch(1)
        self.bake = QPushButton(icon("bake", "#ffffff"), " Bake now")
        self.bake.setProperty("primary", True)
        self.bake.setVisible(bool(reqs))
        self.keep = QPushButton("Keep as Model")
        cancel = QPushButton("Cancel")
        for b, c in ((self.bake, "bake"), (self.keep, "keep"), (cancel, "cancel")):
            b.clicked.connect(lambda _=False, c=c: self._pick(c))
            row.addWidget(b)
        lay.addLayout(row)
        (self.bake if reqs else self.keep).setDefault(True)

    def _pick(self, choice):
        self.choice = choice
        self.accept()


class BakeDialog(QDialog):
    """Live bake log with progress and Cancel. Closes itself on success; stays open with the error on failure."""

    def __init__(self, plan: B.BakePlanSet, parent=None):
        super().__init__(parent)
        self.plan = plan
        self.result = (False, "Cancelled")
        self.setWindowTitle("Baking cards")
        self.resize(760, 480)
        lay = QVBoxLayout(self)
        self.title = make_label("Baking " + ", ".join(plan.models[:4]) + (" ..." if len(plan.models) > 4 else ""), "title")
        lay.addWidget(self.title)
        self.step = make_label("Starting...", "dim")
        lay.addWidget(self.step)
        self.warning = make_label("\n".join(plan.notes), wrap=True)     # e.g. cinematics.bin comes from the working profile
        self.warning.setStyleSheet(f"color:{C['warn']};")
        self.warning.setVisible(bool(plan.notes))
        lay.addWidget(self.warning)
        self.bar = QProgressBar()
        self.bar.setRange(0, 1000)
        lay.addWidget(self.bar)
        self.log = QPlainTextEdit()
        self.log.setProperty("role", "log")
        self.log.setReadOnly(True)
        self.log.setMaximumBlockCount(5000)
        lay.addWidget(self.log, 1)
        row = QHBoxLayout()
        self.note = make_label("", "dim", wrap=True)
        row.addWidget(self.note, 1)
        self.button = QPushButton("Cancel")
        self.button.clicked.connect(self._button)
        row.addWidget(self.button)
        lay.addLayout(row)
        self.runner = B.BakeRunner(self)
        self.runner.stepStarted.connect(lambda i, n, label: self.step.setText(f"Step {i + 1} of {n}: {label}"))
        self.runner.log.connect(self._log)
        self.runner.progress.connect(lambda f, text: (self.bar.setValue(int(f * 1000)), self.note.setText(text)))
        self.runner.finished.connect(self._finished)
        self._done = False
        QTimer.singleShot(0, lambda: self.runner.start(plan.steps))

    def _log(self, text):
        self.log.appendPlainText(text)

    def _button(self):
        if self._done:
            self.accept()
        else:
            self.button.setEnabled(False)
            self.runner.cancel()

    def _finished(self, ok, message):
        self._done = True
        self.result = (ok, message)
        self.button.setEnabled(True)
        self.button.setText("Close")
        self.bar.setValue(1000 if ok else self.bar.value())
        self.step.setText(message)
        if ok:
            QTimer.singleShot(500, self.accept)

    def reject(self):
        if not self._done:
            self._button()
            return
        super().reject()


class VersionsDialog(QDialog):
    """Saved versions: load into the working copy or pin as the build version."""
    loadRequested = Signal(str)
    pinRequested = Signal(str)

    def __init__(self, state: S.EditorState, parent=None):
        super().__init__(parent)
        self.state = state
        self.setWindowTitle("Saved versions")
        self.resize(520, 420)
        lay = QVBoxLayout(self)
        lay.addWidget(make_label("Saved versions are immutable snapshots. Load copies one into the working copy; Build with this "
                                 "version pins it for the next disc build.", "dim", wrap=True))
        self.list = QListWidget()
        self.list.itemDoubleClicked.connect(lambda _: self._emit_load())
        lay.addWidget(self.list, 1)
        self.detail = make_label("", "dim", wrap=True)
        lay.addWidget(self.detail)
        row = QHBoxLayout()
        self.b_load = QPushButton(icon("load"), " Load into working copy")
        self.b_pin = QPushButton(icon("pin", "#ffffff"), " Build with this version")
        self.b_pin.setProperty("primary", True)
        close = QPushButton("Close")
        self.b_load.clicked.connect(self._emit_load)
        self.b_pin.clicked.connect(self._emit_pin)
        close.clicked.connect(self.accept)
        row.addStretch(1)
        for b in (self.b_load, self.b_pin, close):
            row.addWidget(b)
        lay.addLayout(row)
        self.list.currentItemChanged.connect(self._current)
        self.populate()

    def populate(self):
        cur = self.list.currentItem().data(Qt.UserRole) if self.list.currentItem() else None
        self.list.clear()
        for v in self.state.versions():
            tags = [t for t, on in (("pinned for build", v.pinned), ("working copy", v.working), ("STALE", v.stale)) if on]
            it = QListWidgetItem(icon("pin", C["ok"]) if v.pinned else icon("save", C["dim"]), v.name + (f"   [{', '.join(tags)}]" if tags else ""))
            it.setData(Qt.UserRole, v.id)
            if v.stale:
                it.setIcon(icon("warn", C["warn"]))
                it.setToolTip("; ".join(v.reasons[:4]))
            self.list.addItem(it)
            if v.id == cur or (cur is None and v.working):
                self.list.setCurrentItem(it)
        self._current()

    def _current(self, *_):
        it = self.list.currentItem()
        ok = it is not None
        self.b_load.setEnabled(ok)
        v = next((x for x in self.state.versions() if ok and x.id == it.data(Qt.UserRole)), None)
        self.b_pin.setEnabled(bool(v) and not v.stale)
        if v and v.stale:
            self.detail.setText("This version no longer matches the scenario: " + "; ".join(v.reasons[:3]) + ". Load it, review, and save a new version.")
        elif v and v.status in ("legacy", "accepted"):
            self.detail.setText("Saved before the scenario assets were rebuilt; every actor still matches, so it is usable.")
        else:
            self.detail.setText("")

    def _emit_load(self):
        it = self.list.currentItem()
        if it:
            self.loadRequested.emit(it.data(Qt.UserRole))

    def _emit_pin(self):
        it = self.list.currentItem()
        if it:
            self.pinRequested.emit(it.data(Qt.UserRole))


class ImportActorDialog(QDialog):
    """Name, rig donor and whether the actor is used on the selected instances right away."""

    def __init__(self, meta, donors, selected, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Import actor")
        self.values = None
        lay = QVBoxLayout(self)
        lay.addWidget(make_label("Import actor", "title"))
        lay.addWidget(make_label(f"From: {meta.get('origin') or 'an actor package'}\n"
                                 "The actor joins the project's library: every map, scene and saved version can use it. "
                                 "Only the instances you pick below get it.", "dim", wrap=True))
        form = QFormLayout()
        self.name = QLineEdit(str(meta.get("name") or "actor"))
        form.addRow("Name", self.name)
        self.donor = QComboBox()
        wanted = meta.get("donor")
        for tag, name in donors:
            self.donor.addItem(name, tag)
            if name == wanted:
                self.donor.setCurrentIndex(self.donor.count() - 1)
        self.donor.setToolTip("The retail character the new mesh borrows its skeleton, bone weights and animations from.")
        form.addRow("Rig donor", self.donor)
        lay.addLayout(form)
        self.apply = QCheckBox(f"Use it now on the {selected} selected actor{'s' if selected != 1 else ''} (with the package's settings)")
        self.apply.setEnabled(selected > 0)
        self.apply.setChecked(selected > 0)
        lay.addWidget(self.apply)
        buttons = QDialogButtonBox(QDialogButtonBox.Ok | QDialogButtonBox.Cancel)
        buttons.accepted.connect(self._accept)
        buttons.rejected.connect(self.reject)
        lay.addWidget(buttons)
        self.ok = buttons.button(QDialogButtonBox.Ok)
        self.ok.setEnabled(self.donor.count() > 0)

    def _accept(self):
        self.values = {"name": self.name.text().strip(), "donor": self.donor.currentData(), "apply": self.apply.isChecked()}
        self.accept()


class DialogProvider:
    """Every blocking dialog goes through here, so tests (and scripts) can substitute answers."""

    def error(self, parent, title, text, details=""):
        box = QMessageBox(QMessageBox.Critical, title, text, QMessageBox.Ok, parent)
        if details:
            box.setDetailedText(details)
        box.exec()

    def warn(self, parent, title, text, details=""):
        box = QMessageBox(QMessageBox.Warning, title, text, QMessageBox.Ok, parent)
        if details:
            box.setDetailedText(details)
        box.exec()

    def info(self, parent, title, text):
        QMessageBox.information(parent, title, text)

    def confirm(self, parent, title, text, yes="OK", no="Cancel") -> bool:
        box = QMessageBox(QMessageBox.Question, title, text, QMessageBox.NoButton, parent)
        y = box.addButton(yes, QMessageBox.AcceptRole)
        box.addButton(no, QMessageBox.RejectRole)
        box.exec()
        return box.clickedButton() is y

    def get_text(self, parent, title, label, default=""):
        text, ok = QInputDialog.getText(parent, title, label, QLineEdit.Normal, default)
        return text if ok else None

    def pick_open(self, parent, title, start, filters):
        path, _ = QFileDialog.getOpenFileName(parent, title, start, filters)
        return path or None

    def pick_save(self, parent, title, start, filters):
        path, _ = QFileDialog.getSaveFileName(parent, title, start, filters)
        return path or None

    def import_actor(self, parent, meta, donors, selected) -> "dict | None":
        dlg = ImportActorDialog(meta, donors, selected, parent)
        return dlg.values if dlg.exec() else None

    def convert_card(self, parent, plan) -> str:
        dlg = ConvertCardDialog(plan, parent)
        dlg.exec()
        return dlg.choice

    def run_bake(self, parent, plan) -> tuple:
        dlg = BakeDialog(plan, parent)
        dlg.exec()
        return dlg.result

    def versions(self, parent, state, on_load, on_pin):
        dlg = VersionsDialog(state, parent)
        dlg.loadRequested.connect(lambda i: (on_load(i), dlg.populate()))
        dlg.pinRequested.connect(lambda i: (on_pin(i), dlg.populate()))
        dlg.exec()

    def controls(self, parent):
        ControlsDialog(parent).exec()


# ------------------------------------------------------------------------------------------------------------ first run
class EmptyState(QWidget):
    """Shown instead of the editor when the asset build is missing: what is missing and the exact commands to run."""
    retry = Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("root")
        outer = QVBoxLayout(self)
        outer.setAlignment(Qt.AlignCenter)
        self.card = QFrame()
        self.card.setProperty("role", "card")
        self.card.setMaximumWidth(760)
        self.lay = QVBoxLayout(self.card)
        self.lay.setContentsMargins(28, 24, 28, 24)
        self.lay.setSpacing(10)
        outer.addWidget(self.card)

    def show_error(self, error):
        while self.lay.count():
            w = self.lay.takeAt(0).widget()
            if w is not None:
                w.deleteLater()
        pm = QLabel()
        pm.setPixmap(icon("bake", C["warn"]).pixmap(40, 40))
        self.lay.addWidget(pm)
        if isinstance(error, AssetsMissing):
            self.lay.addWidget(make_label("The map editor needs the Dreamcast asset build", "title"))
            self.lay.addWidget(make_label("These files are missing. The editor shows exactly what the Dreamcast build contains, so it "
                                          "reads them from assets_build/a10 (nothing is copied or invented).", "dim", wrap=True))
            for label, path in error.missing[:12]:
                self.lay.addWidget(make_label(f"  {label}", wrap=True))
            self.lay.addWidget(make_label("Run these from the project root, in this order (needs your retail map: HALO_XISO in config/config.local):", "dim", wrap=True))
            for cmd in error.commands:
                row = QHBoxLayout()
                code = QLineEdit(cmd)
                code.setReadOnly(True)
                code.setStyleSheet("font-family: Consolas, monospace;")
                copy = QPushButton("Copy")
                copy.clicked.connect(lambda _=False, c=cmd: QApplication.clipboard().setText(c))
                row.addWidget(code, 1)
                row.addWidget(copy)
                self.lay.addLayout(row)
        else:
            self.lay.addWidget(make_label("The map editor could not start", "title"))
            self.lay.addWidget(make_label(str(error), wrap=True, selectable=True))
        btn = QPushButton(icon("reset", "#ffffff"), " Check again")
        btn.setProperty("primary", True)
        btn.clicked.connect(self.retry)
        self.lay.addWidget(btn, 0, Qt.AlignLeft)


# ------------------------------------------------------------------------------------------------------------ main window
VIEW_MODES = (("lit", "Lit"), ("unlit", "Unlit"), ("wireframe", "Wireframe"), ("representation", "Representation (card/model tint)"))
# How the baked BSP light is shown. The Dreamcast draws it unchanged in cutscenes and on the a10_space BSP; only campaign walk
# mode lifts the darkest vertices to a 0.10 floor (src/level.c:215 flash_active, src/flashlight.h FLASHLIGHT_FLOOR).
LIGHT_MODES = (("auto", "As the game (per view)", None), ("dc", "Dreamcast, no lift", 0.0),
               ("walk", "Campaign walk floor (0.10)", 0.10), ("assist", "Editor assist (0.45)", 0.45))


class MainWindow(QMainWindow):
    """The editor. `state` (EditorState) owns every decision; this class wires widgets to it and the viewport."""

    def __init__(self, catalog=None, *, error=None, project_dir=None, settings=None, dialogs=None, scene=None,
                 force_fallback=False):
        super().__init__()
        self.setWindowTitle(APP_NAME)
        self.setMinimumSize(1100, 700)
        self.resize(1680, 980)
        self.ui = dialogs or DialogProvider()
        self.settings = settings or QSettings(SETTINGS_ORG, SETTINGS_APP)
        self.project_dir = project_dir
        self.catalog = None
        self.state = None
        self.log_lines = []
        self._origin = None
        self._shown_bsp = "unset"
        self._alive = None
        self._show_all_models = False
        self._playing = False
        self._loop = False
        self._pilot = False
        self._bake_busy = False
        self._status_cache = ""
        self._build_central(force_fallback)
        self._build_docks()
        self._build_actions()
        self._build_menus()
        self._build_toolbars()
        self._build_status()
        self._play_clock = QElapsedTimer()
        self._play_timer = QTimer(self)
        self._play_timer.setInterval(15)
        self._play_timer.timeout.connect(self._play_step)
        self._panel_timer = QTimer(self)
        self._panel_timer.setSingleShot(True)
        self._panel_timer.setInterval(60)
        self._panel_timer.timeout.connect(self._refresh_panels)
        self._default_layout = self.saveState(LAYOUT_VERSION)
        self._restore_layout()
        if catalog is not None:
            self.attach(catalog, scene)
        else:
            self.show_empty(error)

    # ------------------------------------------------------------------------------------------------ plumbing
    def _run(self, fn, *args):
        """Call a UI action; an exception becomes a dialog with the traceback behind 'Details', never a crash."""
        try:
            return fn(*args)
        except AssetsMissing as error:
            self.log(str(error))
            self.ui.error(self, "Assets missing", str(error).split("\n")[0], str(error))
        except Exception as error:   # noqa: BLE001
            self.report_error("Something went wrong", error)
        return None

    def slot(self, fn, *args):
        return lambda *_: self._run(fn, *args)

    def log(self, text):
        self.log_lines.append(text)
        del self.log_lines[:-500]

    def report_error(self, title, error):
        details = "".join(traceback.format_exception(type(error), error, error.__traceback__))
        self.log(details)
        self.ui.error(self, title, f"{type(error).__name__}: {error}\n\nThe editor is still running; your working copy is unchanged.", details)

    def say(self, text, ms=6000):
        self.statusBar().showMessage(text, ms)

    def _vp(self, name, *args, **kwargs):
        """Viewport call that cannot take the editor down: a viewport failure is logged and shown in the status bar."""
        fn = getattr(self.viewport, name, None)
        if fn is None:
            return None
        try:
            return fn(*args, **kwargs)
        except Exception as error:   # noqa: BLE001
            self.log(f"viewport.{name} failed: {error}\n{traceback.format_exc()}")
            self.say(f"Viewport error in {name}: {error}")
            return None

    # --------------------------------------------------------------------------------------------------- building
    def _make_viewport(self, force_fallback):
        reason = VIEWPORT_IMPORT_ERROR
        if force_fallback or os.environ.get("MAPEDITOR_FALLBACK_VIEWPORT"):
            reason = reason or "2D plan view requested"
        elif _RealViewport is not None:
            try:
                return _RealViewport()
            except Exception as error:   # noqa: BLE001
                reason = f"{type(error).__name__}: {error}"
                self.log("OpenGL viewport failed to start:\n" + traceback.format_exc())
        return FallbackViewport(reason)

    def _build_central(self, force_fallback):
        self.stack = QStackedWidget()
        self.setCentralWidget(self.stack)
        page = QWidget()
        page.setObjectName("root")
        v = QVBoxLayout(page)
        v.setContentsMargins(0, 0, 0, 0)
        v.setSpacing(0)
        self.viewport = self._make_viewport(force_fallback)
        self.viewport.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Expanding)
        v.addWidget(self.viewport, 1)
        self.timeline = TimelinePanel()
        self.timeline.setVisible(False)
        self.timeline.setStyleSheet(f"TimelinePanel {{ background:{C['panel']}; border-top:1px solid {C['border']}; }}")
        v.addWidget(self.timeline)
        self.stack.addWidget(page)
        self.empty = EmptyState()
        self.empty.retry.connect(self.slot(self.retry_open))
        self.stack.addWidget(self.empty)
        self.editor_page = page
        vp = self.viewport
        for sig, slot in (("selectionChanged", self._viewport_selection), ("entityDoubleClicked", self._viewport_double),
                          ("statusMessage", self._viewport_status), ("frameFailed", self._frame_failed),
                          ("gameViewChanged", self._game_view_changed), ("labelsModeChanged", self._labels_mode_changed),
                          ("boxToolChanged", self._box_tool_changed)):
            if hasattr(vp, sig):
                getattr(vp, sig).connect(slot)
        tl = self.timeline
        tl.tickChanged.connect(self.slot_arg(self._set_tick))
        tl.stepRequested.connect(self.slot_arg(lambda d: self._set_tick(self.state.tick + d)))
        tl.playToggled.connect(self.slot_arg(self.set_playing))
        tl.pilotToggled.connect(self.slot_arg(self.set_pilot))
        tl.loopToggled.connect(lambda on: setattr(self, "_loop", on))

    def slot_arg(self, fn):
        return lambda *a: self._run(fn, *a)

    def _dock(self, title, widget, name, area):
        dock = QDockWidget(title, self)
        dock.setObjectName(name)
        dock.setWidget(widget)
        dock.setFeatures(QDockWidget.DockWidgetMovable | QDockWidget.DockWidgetFloatable | QDockWidget.DockWidgetClosable)
        self.addDockWidget(area, dock)
        return dock

    def _build_docks(self):
        self.outliner = OutlinerPanel()
        self.details = DetailsPanel()
        self.issues = IssuesPanel()
        self.dock_outliner = self._dock("Outliner", self.outliner, "outliner", Qt.RightDockWidgetArea)
        self.dock_details = self._dock("Details", self.details, "details", Qt.RightDockWidgetArea)
        self.dock_issues = self._dock("Budget && Issues", self.issues, "issues", Qt.BottomDockWidgetArea)
        self.setCorner(Qt.BottomRightCorner, Qt.RightDockWidgetArea)    # Outliner/Details run the full height beside the bottom dock
        self.setCorner(Qt.TopRightCorner, Qt.RightDockWidgetArea)
        self.splitDockWidget(self.dock_outliner, self.dock_details, Qt.Vertical)
        self.resizeDocks([self.dock_outliner, self.dock_details], [420, 580], Qt.Vertical)
        self.resizeDocks([self.dock_outliner], [560], Qt.Horizontal)
        self.resizeDocks([self.dock_issues], [210], Qt.Vertical)
        o = self.outliner
        o.selectionChanged.connect(self.slot_arg(self._outliner_selection))
        o.filterChanged.connect(self.slot_arg(self._refresh_outliner))
        o.contextRequested.connect(self.slot_arg(self._outliner_menu))
        o.activated.connect(self.slot_arg(lambda keys: (self.state.set_selection(keys), self.focus_selection(seek=True))))
        o.tree.installEventFilter(self)
        d = self.details
        d.representationChosen.connect(self.slot_arg(self._rep_chosen))
        d.lodChosen.connect(self.slot_arg(lambda oid: self._report(self.state.set_lod(self.state.selection, S.LOD_IDS[oid]))))
        d.modelChosen.connect(self.slot_arg(lambda tag: self.state.set_model(self.state.selection, tag)))
        d.variantChanged.connect(self.slot_arg(lambda v: self.state.set_variant(self.state.selection, v)))
        d.cullChanged.connect(self.slot_arg(lambda v: self._report(self.state.set_cull_distance(self.state.selection, v))))
        d.enabledChanged.connect(self.slot_arg(lambda on: self._report(self.state.set_enabled(self.state.selection, on))))
        d.bakeRequested.connect(self.slot_arg(lambda req: self.bake([req])))
        d.bakeAllRequested.connect(self.slot_arg(self.bake_selection))
        d.showAllModelsChanged.connect(self.slot_arg(self._set_show_all_models))
        self.issues.keysActivated.connect(self.slot_arg(self._select_keys_and_focus))

    def _act(self, text, slot, shortcut=None, glyph=None, tip=None, checkable=False, checked=False, color=None):
        a = QAction(text, self)
        if glyph:
            a.setIcon(icon(glyph, color))
        if shortcut:
            a.setShortcut(QKeySequence(shortcut))
            a.setShortcutContext(Qt.WindowShortcut)
        if tip:
            a.setToolTip(tip)
            a.setStatusTip(tip)
        if checkable:
            a.setCheckable(True)
            a.setChecked(checked)
            a.toggled.connect(self.slot_arg(slot))
        else:
            a.triggered.connect(self.slot(slot))
        return a

    def _build_actions(self):
        A = self._act
        self.a_save = A("Save as version...", self.save_version, "Ctrl+S", "save", "Save the working copy as a new immutable version")
        self.a_versions = A("Versions...", self.show_versions, "Ctrl+O", "load", "Load a saved version into the working copy, or pin one for the build")
        self.a_defaults = A("Reset to source defaults", self.reset_defaults, None, "reset", "Working copy back to the scenario defaults (undoable). Saved versions are untouched.")
        self.a_pin = A("Build with this version", self.pin_working, "Ctrl+B", "pin", "Pin the working version so the next disc build uses it")
        self.a_reload = A("Reload assets", self.reload_assets, "F5", "reset", "Re-read assets_build (after a rebuild or a bake)")
        self.a_export_actor = A("Export actor...", self.export_actor, None, None,
                                "Save the selected actor's model, textures and settings as a .dcactor package (edit it in Blender, import it back)")
        self.a_import_actor = A("Import actor...", self.import_actor, None, None,
                                "Add a .dcactor package to the project's library; every map, scene and saved version can use it")
        self.a_quit = A("Quit", self.close, "Ctrl+Q")
        self.a_undo = A("Undo", self.undo, "Ctrl+Z", "undo")
        self.a_redo = A("Redo", self.redo, "Ctrl+Y", "redo")
        self.a_redo2 = A("Redo", self.redo, "Ctrl+Shift+Z")
        self.addAction(self.a_redo2)
        self.a_select_all = A("Select all", self.select_all, "Ctrl+A")
        self.a_select_none = A("Select none", self.select_none, "Ctrl+Shift+A")
        self.a_card = A("Convert to Card", self.convert_selection_to_card, "Ctrl+Shift+C", "card", "Draw the selection as impostor cards", color=C["card"])
        self.a_model = A("Convert to Model", self.convert_selection_to_model, "Ctrl+Shift+M", "model", "Draw the selection as models", color=C["model"])
        self.a_default = A("Reset to Default", self.convert_selection_to_default, "Ctrl+Shift+D", "default", "Remove the override: the port's own policy decides")
        self.a_bake = A("Bake cards for selection...", self.bake_selection, None, "bake", "Bake every selected model that has no usable card", color=C["warn"])
        self.a_focus = A("Focus selection", lambda: self._vp("frame_selection"), None, "focus", "Frame the selection (F in the viewport)")
        self.a_frame_all = A("Frame all", lambda: self._vp("frame_all"), None, "box", "Frame everything (Home in the viewport)")
        self.a_controls = A("Viewport controls...", lambda: self.ui.controls(self), "F1", "info")
        self.a_play = A("Play / pause", lambda: self.set_playing(not self._playing), "Alt+P", "play")
        self.a_step_back = A("Step back", lambda: self._set_tick(self.state.tick - 1), "Alt+Left")
        self.a_step_fwd = A("Step forward", lambda: self._set_tick(self.state.tick + 1), "Alt+Right")
        self.a_pilot = A("Pilot cinematic camera", self.set_pilot, None, "camera", checkable=True)
        self.a_reset_layout = A("Reset layout", self.reset_layout)
        self.show_actions = {}
        for key, text, glyph, on in (("grid", "Grid", "grid", True), ("bsp", "Level geometry (BSP)", "bsp", True),
                                     ("labels", "Labels", None, True), ("bounds", "Bounds", "box", False),
                                     ("cards_as_cards", "Preview cards as cards", "card", True),
                                     ("context", "Cutscene scene props (static .pl rows)", "box", True)):
            a = A(text, self._apply_show, None, glyph, checkable=True, checked=on)
            self.show_actions[key] = a
        self.layer_actions = {}
        for key, text in S.LAYERS:
            a = A(text, self._apply_layers, None, "dot", checkable=True, checked=True)
            a.setToolTip("Gameplay layer of the level view: what campaign/a10.dccp holds (read-only; AI spawns can be disabled)")
            self.layer_actions[key] = a
        self.a_game_view = A("Game view", self._toggle_game_view, None, None, checkable=True)
        self.a_game_view.setToolTip("Hide the grid, labels and overlays (G in the viewport)")
        self.a_box_tool = A("Box select tool", self._toggle_box_tool, None, None, checkable=True)
        self.a_box_tool.setToolTip("Plain left-drag selects a region instead of moving the camera (B in the viewport)")
        for a in (self.a_select_all, self.a_select_none, self.a_undo, self.a_redo, self.a_play, self.a_step_back, self.a_step_fwd,
                  self.a_save, self.a_versions, self.a_pin, self.a_reload, self.a_card, self.a_model, self.a_default, self.a_controls):
            self.addAction(a)
        self.light_group = QActionGroup(self)
        self.light_actions = {}
        for mode, text, _floor in LIGHT_MODES:
            a = QAction(text, self)
            a.setCheckable(True)
            a.setChecked(mode == "auto")
            a.triggered.connect(lambda _=False, m=mode: self._run(self._set_light_mode, m))
            self.light_group.addAction(a)
            self.light_actions[mode] = a
        self.a_full_textures = A("Full-resolution textures", self._toggle_full_textures, None, None, checkable=True)
        self.a_full_textures.setToolTip("Off (default): the textures the Dreamcast build contains (VQ, at most 128 px). "
                                        "On: the full-resolution exports when present, which the console never shows.")
        self.view_mode_group = QActionGroup(self)
        self.view_mode_actions = {}
        for mode, text in VIEW_MODES:
            a = QAction(text, self)
            a.setCheckable(True)
            a.setChecked(mode == "lit")
            a.triggered.connect(lambda _=False, m=mode: self._run(self._set_view_mode, m))
            self.view_mode_group.addAction(a)
            self.view_mode_actions[mode] = a

    def _build_menus(self):
        mb = self.menuBar()
        f = mb.addMenu("&File")
        for a in (self.a_save, self.a_versions, self.a_defaults, None, self.a_pin, None, self.a_export_actor, self.a_import_actor,
                  None, self.a_reload, None, self.a_quit):
            f.addSeparator() if a is None else f.addAction(a)
        e = mb.addMenu("&Edit")
        for a in (self.a_undo, self.a_redo, None, self.a_select_all, self.a_select_none, None, self.a_card, self.a_model,
                  self.a_default, None, self.a_bake):
            e.addSeparator() if a is None else e.addAction(a)
        self.menu_edit = e
        v = mb.addMenu("&View")
        for a in (self.a_focus, self.a_frame_all, None):
            v.addSeparator() if a is None else v.addAction(a)
        vm = v.addMenu("View mode")
        for a in self.view_mode_actions.values():
            vm.addAction(a)
        sh = v.addMenu("Show")
        for a in self.show_actions.values():
            sh.addAction(a)
        sh.addSeparator()
        sh.addSection("Gameplay layers (level views)")
        for a in self.layer_actions.values():
            sh.addAction(a)
        lm = v.addMenu("BSP light")
        for a in self.light_actions.values():
            lm.addAction(a)
        v.addAction(self.a_full_textures)
        v.addAction(self.a_game_view)
        v.addAction(self.a_box_tool)
        v.addSeparator()
        for dock in (self.dock_outliner, self.dock_details, self.dock_issues):
            v.addAction(dock.toggleViewAction())
        v.addAction(self.a_reset_layout)
        c = mb.addMenu("&Cutscene")
        for a in (self.a_play, self.a_step_back, self.a_step_fwd, None, self.a_pilot):
            c.addSeparator() if a is None else c.addAction(a)
        self.menu_cutscene = c
        h = mb.addMenu("&Help")
        h.addAction(self.a_controls)

    def _build_toolbars(self):
        tb = QToolBar("Version", self)
        tb.setObjectName("tb_version")
        tb.setMovable(False)
        tb.setIconSize(QSize(18, 18))
        tb.setToolButtonStyle(Qt.ToolButtonTextBesideIcon)
        for a in (self.a_save, self.a_versions, self.a_defaults):
            tb.addAction(a)
        tb.addSeparator()
        tb.addAction(self.a_undo)
        tb.addAction(self.a_redo)
        tb.addSeparator()
        for a in (self.a_card, self.a_model, self.a_default, self.a_bake):
            tb.addAction(a)
        tb.addSeparator()
        tb.addAction(self.a_pin)
        self.pin_chip = Chip("", C["dim"])
        tb.addWidget(self.pin_chip)
        self.addToolBar(Qt.TopToolBarArea, tb)
        self.addToolBarBreak(Qt.TopToolBarArea)
        vb = QToolBar("View", self)
        vb.setObjectName("tb_view")
        vb.setMovable(False)
        vb.setIconSize(QSize(18, 18))
        self.scene_combo = QComboBox()
        self.scene_combo.setMinimumWidth(220)
        self.scene_combo.setToolTip("Level placements (per BSP) or a cutscene timeline")
        self.scene_combo.activated.connect(self.slot_arg(lambda i: self._switch_scene(self.scene_combo.itemData(i))))
        vb.addWidget(make_label("  Scene "))
        vb.addWidget(self.scene_combo)
        vb.addSeparator()
        self.mode_combo = QComboBox()
        for mode, text in VIEW_MODES:
            self.mode_combo.addItem(text, mode)
        self.mode_combo.activated.connect(self.slot_arg(lambda i: self.view_mode_actions[self.mode_combo.itemData(i)].trigger()))
        vb.addWidget(make_label("View "))
        vb.addWidget(self.mode_combo)
        vb.addSeparator()
        for key in ("grid", "bsp", "labels", "bounds", "cards_as_cards"):
            a = self.show_actions[key]
            if a.icon().isNull():
                vb.addWidget(self._text_toggle(a))
            else:
                vb.addAction(a)
        vb.addWidget(self._text_toggle(self.a_box_tool))
        vb.addSeparator()
        vb.addAction(self.a_focus)
        vb.addAction(self.a_frame_all)
        self.speed_box = QWidget()
        sl = QHBoxLayout(self.speed_box)
        sl.setContentsMargins(6, 0, 0, 0)
        sl.addWidget(make_label("Speed"))
        self.speed_level = QSpinBox()
        self.speed_level.setRange(1, 8)
        self.speed_level.setValue(4)
        self.speed_level.setToolTip("Camera speed level 1..8 (also the mouse wheel while flying)")
        self.speed_scalar = QDoubleSpinBox()
        self.speed_scalar.setRange(0.1, 10.0)
        self.speed_scalar.setSingleStep(0.1)
        self.speed_scalar.setValue(1.0)
        self.speed_scalar.setPrefix("x")
        self.speed_scalar.setToolTip("Camera speed scalar")
        sl.addWidget(self.speed_level)
        sl.addWidget(self.speed_scalar)
        self.speed_level.valueChanged.connect(self._speed_changed)
        self.speed_scalar.valueChanged.connect(self._speed_changed)
        self.speed_action = vb.addWidget(self.speed_box)
        self.speed_action.setVisible(self._viewport_camera() is not None)
        self.addToolBar(Qt.TopToolBarArea, vb)
        self.tb_version, self.tb_view = tb, vb

    def _viewport_camera(self):
        cam = getattr(self.viewport, "camera", None)
        return cam if cam is not None and hasattr(cam, "set_speed_level") else None

    def _speed_changed(self, *_):
        cam = self._viewport_camera()
        if cam is not None:
            cam.set_speed_level(self.speed_level.value())
            cam.speed_scalar = float(self.speed_scalar.value())
            self.viewport.update()

    def _sync_speed(self):
        """The wheel changes the speed while flying: reflect it in the toolbar without echoing it back."""
        cam = self._viewport_camera()
        if cam is None:
            return
        for box, value in ((self.speed_level, int(cam.speed_level)), (self.speed_scalar, float(cam.speed_scalar))):
            if box.value() != value:
                box.blockSignals(True)
                box.setValue(value)
                box.blockSignals(False)

    def _text_toggle(self, action):
        b = QToolButton()
        b.setDefaultAction(action)
        b.setToolButtonStyle(Qt.ToolButtonTextOnly)
        return b

    def _build_status(self):
        sb = QStatusBar()
        self.setStatusBar(sb)
        self.sb_scene = make_label("")
        self.sb_sel = make_label("")
        self.sb_tick = make_label("")
        self.sb_light = make_label("", "dim")
        self.sb_view = make_label(getattr(self.viewport, "renderer_string", "") or "", "dim")
        self.sb_view_text = self.sb_view
        for w in (self.sb_scene, self.sb_sel, self.sb_tick, self.sb_light, self.sb_view):
            sb.addPermanentWidget(w)
            w.setContentsMargins(8, 0, 8, 0)

    # ---------------------------------------------------------------------------------------------- persistence
    def _restore_layout(self):
        try:
            geo = self.settings.value("geometry")
            st = self.settings.value("windowState")
            if geo:
                self.restoreGeometry(geo)
            if st:
                self.restoreState(st, LAYOUT_VERSION)
        except Exception as error:   # noqa: BLE001
            self.log(f"layout restore failed: {error}")

    def _restore_view_settings(self):
        s = self.settings
        for key, a in self.show_actions.items():
            v = s.value(f"show/{key}")
            if v is not None:
                a.blockSignals(True)
                a.setChecked(str(v).lower() in ("1", "true"))
                a.blockSignals(False)
        light = s.value("light_mode")
        if light in self.light_actions:
            self.light_actions[light].setChecked(True)
        self.a_full_textures.blockSignals(True)
        self.a_full_textures.setChecked(str(s.value("full_textures", False)).lower() in ("1", "true"))
        self.a_full_textures.blockSignals(False)
        self._vp("set_texture_source", "auto" if self.a_full_textures.isChecked() else "pak")
        mode = s.value("view_mode")
        if mode in self.view_mode_actions:
            self.view_mode_actions[mode].setChecked(True)
            self.mode_combo.setCurrentIndex(self.mode_combo.findData(mode))
        self._apply_show()
        self._vp("set_view_mode", mode if mode in self.view_mode_actions else "lit")

    def _save_settings(self):
        s = self.settings
        try:
            s.setValue("geometry", self.saveGeometry())
            s.setValue("windowState", self.saveState(LAYOUT_VERSION))
            if self.state is not None and self.state.scene is not None:
                s.setValue("last_scene", self.state.scene.id)
                self._save_scene_camera()
            for key, a in self.show_actions.items():
                s.setValue(f"show/{key}", a.isChecked())
            s.setValue("view_mode", next((m for m, a in self.view_mode_actions.items() if a.isChecked()), "lit"))
            s.setValue("light_mode", self._light_mode())
            s.setValue("full_textures", self.a_full_textures.isChecked())
            s.sync()
        except Exception as error:   # noqa: BLE001
            self.log(f"settings save failed: {error}")

    def _save_scene_camera(self):
        cam = self._vp("camera_state")
        if cam is None or self.state is None or self.state.scene is None:
            return
        try:
            text = json.dumps(cam, default=lambda o: o.tolist() if hasattr(o, "tolist") else list(o))
            self.settings.setValue(f"camera/{self.state.scene.id}", text)
        except (TypeError, ValueError):
            pass

    def _restore_scene_camera(self) -> bool:
        text = self.settings.value(f"camera/{self.state.scene.id}")
        if not text:
            return False
        try:
            self._vp("set_camera_state", json.loads(text))
            return True
        except (TypeError, ValueError):
            return False

    def reset_layout(self):
        self.restoreState(self._default_layout, LAYOUT_VERSION)

    def closeEvent(self, event):
        self._stop_play()
        self._save_settings()
        super().closeEvent(event)

    # ----------------------------------------------------------------------------------------------- open / empty
    def show_empty(self, error):
        self.empty.show_error(error or RuntimeError("No assets found."))
        self.stack.setCurrentWidget(self.empty)
        for d in (self.dock_outliner, self.dock_details, self.dock_issues):
            d.setVisible(False)
        for a in self._state_actions():
            a.setEnabled(False)
        self.scene_combo.setEnabled(False)

    def _state_actions(self):
        """Every action that dereferences the editor state: disabled (with its shortcut) while no assets are open."""
        return (self.a_save, self.a_versions, self.a_defaults, self.a_pin, self.a_reload, self.a_card, self.a_model, self.a_default,
                self.a_bake, self.a_undo, self.a_redo, self.a_focus, self.a_frame_all, self.a_select_all, self.a_select_none,
                self.a_step_back, self.a_step_fwd)

    def retry_open(self):
        from .catalog import Catalog
        try:
            catalog = Catalog.open()
        except AssetsMissing as error:
            self.empty.show_error(error)
            self.say("Still missing: run the commands shown, then check again.")
            return
        self.attach(catalog)

    def attach(self, catalog, scene=None):
        self.catalog = catalog
        self.state = S.EditorState(catalog, project_dir=self.project_dir)
        self.state.subscribe(self._on_event)
        self._vp("set_catalog", catalog)
        self.stack.setCurrentWidget(self.editor_page)
        for d in (self.dock_outliner, self.dock_details, self.dock_issues):
            d.setVisible(True)
        for a in (self.a_save, self.a_versions, self.a_defaults, self.a_pin, self.a_reload, self.a_frame_all, self.a_select_all,
                  self.a_select_none, self.a_step_back, self.a_step_fwd):
            a.setEnabled(True)
        self.scene_combo.setEnabled(True)
        self.scene_combo.clear()
        levels = [s for s in self.state.scenes if s.kind == "level"]
        for s in levels:
            self.scene_combo.addItem(icon("bsp"), s.title, s.id)
        if levels:
            self.scene_combo.insertSeparator(self.scene_combo.count())
        for s in self.state.scenes:
            if s.kind == "cutscene":
                self.scene_combo.addItem(icon("camera"), s.title, s.id)
        self._restore_view_settings()
        for note in self.state.load_notes:
            self.say(note, 15000)
        ids = {s.id for s in self.state.scenes}
        wanted = None
        if scene:   # an explicit request: 'cutscene:x10', 'x10' or 'a10b'
            wanted = next((c for c in (scene, f"level:{scene}", f"cutscene:{scene}") if c in ids), None)
            if wanted is None:
                self.say(f"Unknown scene '{scene}'; known: {', '.join(s.name for s in self.state.scenes)}", 12000)
        wanted = wanted or next((v for v in (self.settings.value("last_scene"),) if v in ids), None)
        wanted = wanted or (levels[0].id if levels else self.state.scenes[0].id)
        if wanted != self.state.scene.id:
            self.state.set_scene(wanted)
        else:
            self._on_scene()
        self._update_version_ui()
        self._update_actions()
        if self.catalog.warnings:
            self.log("\n".join(self.catalog.warnings))
            self.say(self.catalog.warnings[0], 12000)

    # ------------------------------------------------------------------------------------------------ events
    def _on_event(self, event, payload):
        try:
            if event == "scene":
                self._on_scene()
            elif event == "tick":
                self._on_tick()
            elif event == "selection":
                self._on_selection()
            elif event == "profile":
                self._on_profile(payload)
            elif event == "layers":
                self._on_layers()
            elif event == "versions":
                self._update_version_ui()
            elif event == "reload":
                self._on_reload()
            elif event == "error":
                self.say(str(payload), 15000)
                self.log(str(payload))
        except Exception as error:   # noqa: BLE001 - a repaint problem must not abort the state change that caused it
            self.report_error("The view could not be updated", error)

    def _switch_scene(self, scene_id):
        if scene_id is None or (self.state.scene and scene_id == self.state.scene.id):
            return
        self._save_scene_camera()
        self.state.set_scene(scene_id)

    def _on_scene(self):
        s = self.state
        self._stop_play()
        ref = s.scene
        idx = self.scene_combo.findData(ref.id)
        if idx >= 0 and idx != self.scene_combo.currentIndex():
            self.scene_combo.setCurrentIndex(idx)
        cut = s.is_cutscene
        self._vp("set_show_options", cinematic=cut)
        self._apply_light()
        self.timeline.setVisible(cut)
        self.a_pilot.setEnabled(cut and bool(s.timeline.camera_events if cut else False))
        self.menu_cutscene.setEnabled(cut)
        self.set_pilot(False, quiet=True)
        if cut:
            names = self.catalog.bsp_names
            self.timeline.configure(s.ticks, [(t, names[b] if b < len(names) else str(b)) for t, b in s.timeline.bsp_events], s.camera_markers())
            self.timeline.set_tick(s.tick)
            self.timeline.set_pilot(False, bool(s.timeline.camera_events))
        self._shown_bsp = "unset"
        self._push_environment()
        self._push_entities()
        self._alive = s.alive_keys() if cut else None
        self._refresh_outliner()
        self._vp("set_selection", set(s.selection))
        if not self._restore_scene_camera():
            self._vp("frame_all")
        self._refresh_details()
        self._refresh_panels()
        self._update_actions()
        self._update_status()
        self.setWindowTitle(self._title())
        self.say(f"{ref.title}: {len(s.all_keys())} {'actors' if cut else 'placements'}")

    def _on_tick(self):
        s = self.state
        self.timeline.set_tick(s.tick)
        self._push_environment()
        self._push_entities()
        alive = s.alive_keys()
        if alive != self._alive:
            self._alive = alive
            self.outliner.set_alive(alive)
        if self._pilot:
            self._look_through()
        self._update_status()

    def _on_selection(self):
        s = self.state
        if self._origin != "outliner":
            self.outliner.set_selection(s.selection, scroll=self._origin == "viewport")
        if self._origin != "viewport":
            self._vp("set_selection", set(s.selection))
        self._refresh_details()
        self._update_actions()
        self._update_status()

    def _on_profile(self, keys):
        self._push_entities()
        self.outliner.update_items(self.state.outliner_items(), self._alive)
        self._refresh_details()
        self._panel_timer.start()
        self._update_actions()
        self._update_version_ui()
        self.setWindowTitle(self._title())

    def _on_reload(self):
        self._vp("set_catalog", self.catalog)
        self._shown_bsp = "unset"
        self._push_environment()
        self._push_entities()
        self._refresh_outliner()
        self._refresh_details()
        self._refresh_panels()
        self._update_version_ui()

    # ----------------------------------------------------------------------------------------- viewport sync
    def _push_entities(self):
        self._vp("set_entities", self.state.entities())

    def _push_environment(self):
        bsp = self.state.bsp_at_tick()
        if bsp == self._shown_bsp:
            return
        self._shown_bsp = bsp
        data = None
        if bsp is not None:
            try:
                data = self.catalog.bsp(bsp)
            except Exception as error:   # noqa: BLE001 - missing .dcb: keep editing without the level geometry
                self.say(f"Level geometry unavailable: {error}", 12000)
                self.log(traceback.format_exc())
        self._vp("set_environment", data)

    def _apply_show(self, *_):
        flags = {k: a.isChecked() for k, a in self.show_actions.items()}
        mode = getattr(getattr(self.viewport, "renderer", None), "show", {}).get("labels")
        if mode is not None and flags["labels"] == (mode != "off"):
            flags.pop("labels")              # the toolbar toggle already says so: do not turn L's 'all' back into 'selected'
        self._vp("set_show_options", **flags)

    def _apply_layers(self, *_):
        if self.state is not None:
            self.state.set_layers(**{k: a.isChecked() for k, a in self.layer_actions.items()})

    def _on_layers(self):
        self._push_entities()
        self._refresh_outliner()
        self._refresh_details()
        self.say("Layers: " + ", ".join(S.LAYER_TITLE[k] for k, on in self.state.layers.items() if on) if any(self.state.layers.values()) else "Layers: none")

    def _toggle_game_view(self, on):
        """The menu item and the G key share one switch: the viewport's. Its gameViewChanged signal mirrors it back."""
        self._vp("set_game_view", on)
        self._set_game_view_ui(on)

    def _set_game_view_ui(self, on):
        self.a_game_view.blockSignals(True)
        self.a_game_view.setChecked(bool(on))
        self.a_game_view.blockSignals(False)
        for a in self.show_actions.values():     # the renderer hides grid, labels and overlays itself while game view is on
            a.setEnabled(not on)

    def _game_view_changed(self, on):
        self._set_game_view_ui(on)

    def _toggle_box_tool(self, on):
        self._vp("set_box_tool", on)

    def _box_tool_changed(self, on):
        self.a_box_tool.blockSignals(True)
        self.a_box_tool.setChecked(bool(on))
        self.a_box_tool.blockSignals(False)

    def _labels_mode_changed(self, mode):
        """L cycles off / selected / all in the viewport: the toolbar toggle shows whether labels are on and the mode in its tip."""
        a = self.show_actions["labels"]
        a.blockSignals(True)
        a.setChecked(mode != "off")
        a.blockSignals(False)
        a.setToolTip(f"Labels: {mode} (L in the viewport cycles off / selected / all)")

    def _light_mode(self):
        return next((m for m, a in self.light_actions.items() if a.isChecked()), "auto")

    def light_floor(self):
        """The BSP brightness lift in force: the chosen one, or (auto) what the game does in this view: nothing in a cutscene or on the
        a10_space BSP, the 0.10 campaign floor everywhere else."""
        mode = self._light_mode()
        explicit = {m: floor for m, _t, floor in LIGHT_MODES}[mode]
        if explicit is not None:
            return explicit
        s = self.state
        if s is None or s.is_cutscene:
            return 0.0
        names = self.catalog.bsp_names if self.catalog is not None else []
        bsp = s.scene.bsp
        return 0.0 if bsp is not None and 0 <= bsp < len(names) and names[bsp] == "a10_space" else 0.10

    def _apply_light(self):
        floor = self.light_floor()
        self._vp("set_show_options", bsp_floor=floor)
        label = {m: t for m, t, _f in LIGHT_MODES}[self._light_mode()]
        self.sb_light.setText(f"BSP light: {label.split(' (')[0]}" + (f" {floor:.2f}" if floor else ""))
        self.sb_light.setToolTip("How the baked level light is shown (View > BSP light). The Dreamcast draws it unchanged in cutscenes; "
                                 "campaign walk mode lifts the darkest vertices to 0.10.")

    def _set_light_mode(self, mode):
        self.light_actions[mode].setChecked(True)
        self._apply_light()

    def _toggle_full_textures(self, on):
        self._vp("set_texture_source", "auto" if on else "pak")
        self.say("Full-resolution textures: not what the Dreamcast shows" if on else "Textures as the Dreamcast build contains them")

    def _set_view_mode(self, mode):
        self._vp("set_view_mode", mode)
        self.mode_combo.setCurrentIndex(max(0, self.mode_combo.findData(mode)))

    def _viewport_selection(self, keys):
        self._origin = "viewport"
        try:
            self.state.set_selection(sorted(keys))
        finally:
            self._origin = None

    def _viewport_double(self, key):
        self._origin = "viewport"
        try:
            self.state.set_selection([key])
        finally:
            self._origin = None
        self._vp("frame_selection")

    def _viewport_status(self, text):
        gl = getattr(getattr(self.viewport, "renderer", None), "gl_info", "")
        if gl and text == gl:
            self.sb_view.setText(text)        # the renderer string lives in its own status-bar slot
        else:
            self.statusBar().showMessage(text, 4000)
            self._sync_speed()

    # ------------------------------------------------------------------------------------------------ panels
    def _refresh_outliner(self):
        self.outliner.set_items(self.state.outliner_items(), self.state.selection, self._alive)

    def _refresh_details(self):
        self.details.show_fields(self.state.shared_fields(), self._show_all_models)

    def _refresh_panels(self):
        if self.state is None:
            return
        self.issues.set_issues(self.state.issues())
        self.issues.set_budget(self.state.budget(), self.state.scene.name if self.state.scene else None)

    def _set_show_all_models(self, on):
        self._show_all_models = on
        self._refresh_details()

    def _outliner_selection(self, keys):
        self._origin = "outliner"
        try:
            self.state.set_selection(keys)
        finally:
            self._origin = None

    def _select_keys_and_focus(self, keys):
        known = [k for k in keys if self.state.lookup(k) is not None]
        self.state.set_selection(known)
        if known:
            self.focus_selection(seek=True)

    def select_matching(self, text, seek=True):
        """Select every item whose name contains `text` (--select) and frame them; with seek, a cutscene selection that does not
        exist at the playhead moves the playhead to where most of it does."""
        self.state.set_selection([i.key for i in self.state.outliner_items() if text.lower() in i.label.lower()])
        self.focus_selection(seek=seek)

    def focus_selection(self, seek=False):
        """Frame the selection. With seek (outliner double click, Issues, --select) a cutscene selection that does not exist at
        the playhead first moves the playhead to where most of it does; plain F never moves the playhead (it only says why
        nothing was framed)."""
        s = self.state
        if s is None:
            return
        if seek:
            tick = s.nearest_alive_tick()
            if tick is not None:
                s.set_tick(tick)
                self.say(f"Jumped to tick {tick}: the selection is alive there")
        self._vp("frame_selection")

    def _frame_failed(self):
        s = self.state
        if s is None:
            return
        self.say(s.alive_message() or ("Nothing selected: press Home to frame everything." if not s.selection
                                       else "The selection is not drawn in this view."))

    def _update_actions(self):
        s = self.state
        if s is None:
            return
        has = bool(s.selection)
        for a in (self.a_card, self.a_model, self.a_default, self.a_focus):
            a.setEnabled(has)
        self.a_bake.setEnabled(has and any(r.can_bake for r in s.card_requirements(s.selection)))
        self.a_undo.setEnabled(s.can_undo)
        self.a_redo.setEnabled(s.can_redo)
        self.a_undo.setText(f"Undo {s.undo_label}" if s.can_undo else "Undo")
        self.a_redo.setText(f"Redo {s.redo_label}" if s.can_redo else "Redo")

    def _update_status(self):
        s = self.state
        self.sb_scene.setText(s.scene.title if s.scene else "")
        n = len(s.selection)
        self.sb_sel.setText(f"{n} selected" if n else "nothing selected")
        self.sb_tick.setText(f"tick {s.tick} / {s.ticks}  ({fmt_time(s.tick)})" if s.is_cutscene else "")
        if not self.sb_view.text():
            self.sb_view.setText(getattr(self.viewport, "renderer_string", "") or getattr(getattr(self.viewport, "renderer", None), "gl_info", "") or "")

    def _title(self):
        s = self.state
        mark = "*" if s.modified_since_saved else ""
        return f"{s.working_name()}{mark} - {s.scene.title} - {APP_NAME}"

    def _update_version_ui(self):
        s = self.state
        if s is None:
            return
        pinned = next((v for v in s.versions() if v.pinned), None)
        name = pinned.name if pinned else "none"
        if s.pinned_problem:
            self.pin_chip.set(f"Pin stale: {name}", C["error"])
            self.pin_chip.setToolTip(s.pinned_problem)
        elif s.dirty_vs_pinned:
            self.pin_chip.set(f"Working differs from pinned: {name}", C["warn"])
            self.pin_chip.setToolTip("The next disc build uses the pinned version, not this working copy.\n"
                                     "Save as a version, then Build with this version to use these edits.")
        else:
            self.pin_chip.set(f"Pinned: {name}", C["ok"])
            self.pin_chip.setToolTip("The working copy equals the version the next disc build uses.")
        self.a_pin.setEnabled(True)
        self.setWindowTitle(self._title())

    # ------------------------------------------------------------------------------------------------- commands
    def undo(self):
        if self.state.undo():
            self.say(f"Undid {self.state.redo_label}")

    def redo(self):
        if self.state.redo():
            self.say(f"Redid {self.state.undo_label}")

    def select_all(self):
        self.state.select_all()

    def select_none(self):
        self.state.clear_selection()

    def select_keys(self, keys):
        """Select by key (also used by tests and scripts)."""
        self.state.set_selection(keys)

    def _rep_chosen(self, oid):
        sel = list(self.state.selection)
        if not sel:
            return
        rep = S.REP_IDS[oid]
        if rep == "card":
            self.convert_to_card(sel)
        else:
            self._report(self.state.set_representation(sel, rep))

    def _report(self, result):
        self.say(result.summary())
        return result

    def convert_selection_to_card(self):
        self.convert_to_card(list(self.state.selection))

    def convert_selection_to_model(self):
        self._report(self.state.convert_to_model(list(self.state.selection)))

    def convert_selection_to_default(self):
        self._report(self.state.convert_to_default(list(self.state.selection)))

    def convert_to_card(self, keys):
        """Convert to Card; models without a card get the 'Bake now / Keep as Model / Cancel' choice first."""
        s = self.state
        plan = s.plan_convert_to_card(keys)
        if not plan.keys:
            self.say("Nothing selected.")
            return None
        unresolved = [*plan.requirements, *plan.excluded]
        if not unresolved:
            return self._report(s.convert_to_card(keys))
        choice = self.ui.convert_card(self, plan)
        if choice == "cancel":
            self.say("Convert to Card cancelled")
            return None
        if choice == "bake":
            if not self.bake(plan.requirements):
                self.say("Bake did not finish; nothing was converted.")
                return None
            plan = s.plan_convert_to_card(keys)
            unresolved = [*plan.requirements, *plan.excluded]
        skip = {r.model_tag for r in unresolved}
        return self._report(s.convert_to_card(keys, skip_models=skip))

    def bake_selection(self):
        reqs = [r for r in self.state.card_requirements(self.state.selection) if r.can_bake]
        if not reqs:
            self.say("Every selected model already has a card.")
            return False
        return self.bake(reqs)

    def bake(self, requirements) -> bool:
        """Run the bake commands for these requirements (prerequisites are checked before anything launches)."""
        if self._bake_busy:
            self.say("A bake is already running.")
            return False
        plan = self.state.bake_plan(requirements)
        if not plan.steps:
            self.ui.warn(self, "Nothing to bake", "\n".join(plan.problems) or "These models cannot be baked.")
            return False
        if plan.problems:
            self.ui.warn(self, "The bake cannot start", B.prerequisite_text(plan.problems), plan.describe())
            return False
        self._bake_busy = True
        try:
            ok, message = self.ui.run_bake(self, plan)
        finally:
            self._bake_busy = False
        if ok:
            self.state.reload()
            self.say(f"Baked: {', '.join(plan.models)}" + (f". Note: {' '.join(plan.notes)}" if plan.notes else ""), 20000)
            return True
        if message != "Cancelled":
            self.ui.error(self, "Bake failed", message, plan.describe())
        else:
            self.say("Bake cancelled")
        self.state.reload()      # a cancelled bake may still have written some cards
        return False

    def reload_assets(self):
        self.state.reload()
        self.say("Assets reloaded")

    # -- actors (export / import packages, tools/mapeditor/actors.py)
    def _actor_keys(self):
        """Selected cutscene actors and AI spawns: the instances a model can be swapped on."""
        out = []
        for key in self.state.selection:
            e = self.state.lookup(key)
            if e is not None and e.model_tag is not None and (e.source == "cutscene" or (e.source == "gameplay" and e.marker is not None
                                                                                           and e.marker.spawn_id is not None)):
                out.append(key)
        return out

    def export_actor(self):
        from . import actors as AC
        ents = [self.state.lookup(k) for k in self.state.selection]
        tags = sorted({e.model_tag for e in ents if e is not None and e.model_tag is not None})
        if len(tags) != 1:
            self.say("Select actors that share one model to export it." if tags else "Select an actor with a model to export.")
            return None
        first = next(e for e in ents if e is not None and e.model_tag == tags[0])
        short = (first.model_name or f"model_{tags[0]}").split("\\")[-1]
        path = self.ui.pick_save(self, "Export actor", f"{short}.dcactor", "Actor package (*.dcactor)")
        if not path:
            return None
        try:
            out = AC.export_package(self.catalog, tags[0], Path(path), AC.settings_of(self.state, first.key), short)
        except Exception as error:   # noqa: BLE001
            self.ui.error(self, "Export failed", f"{type(error).__name__}: {error}")
            return None
        self.say(f"Exported {short} to {out}")
        return out

    def import_actor(self):
        from . import actors as AC
        path = self.ui.pick_open(self, "Import actor", "", "Actor package (*.dcactor);;All files (*)")
        if not path:
            return None
        try:
            meta = AC.peek(Path(path))
        except Exception as error:   # noqa: BLE001
            self.ui.warn(self, "Not an actor package", str(error))
            return None
        keys = self._actor_keys()
        choice = self.ui.import_actor(self, meta, AC.donor_choices(self.catalog), len(keys))
        if choice is None:
            return None
        try:
            record = AC.import_package(self.catalog, Path(path), choice["name"], choice["donor"])
        except Exception as error:   # noqa: BLE001
            self.ui.warn(self, "Import failed", str(error))
            return None
        self.state.reload()
        summaries = AC.apply_to(self.state, keys, record) if choice["apply"] and keys else []
        self.say(f"Imported {record['name']} as model {record['tag']}" + (": " + "; ".join(summaries) if summaries else
                                                                     ". Pick it in the Details model list."))
        return record

    # -- versions
    def suggest_version_name(self):
        from datetime import datetime
        return datetime.now().strftime("Version %Y-%m-%d %H:%M")

    def save_version(self):
        name = self.ui.get_text(self, "Save as version", "Name for this version:", self.suggest_version_name())
        if name is None:
            return None
        try:
            info = self.state.save_version(name)
        except ValueError as error:
            self.ui.warn(self, "Cannot save version", str(error))
            return None
        self.say(f"Saved version '{info.name}'. Use Build with this version to make the disc build use it.")
        return info

    def show_versions(self):
        self.ui.versions(self, self.state, lambda i: self._run(self._load_version, i), lambda i: self._run(self._pin_version, i))

    def _load_version(self, version_id):
        self.state.load_version(version_id)
        self.say(f"Loaded '{self.state.working_name()}' into the working copy (Ctrl+Z to go back)")

    def _pin_version(self, version_id):
        info = self.state.versions_by_id().get(version_id)
        if info is None:
            return
        if info.stale:
            self.ui.warn(self, "Version is stale", "This version no longer matches the scenario assets:\n" + "\n".join(info.reasons[:6]))
            return
        self.state.pin_version(version_id)
        self.say(f"The next disc build uses '{info.name}'")

    def pin_working(self):
        s = self.state
        state, reasons = s.profile_status()
        if state == "stale":
            self.ui.warn(self, "Working copy is stale", "Some overrides no longer match the scenario:\n" + "\n".join(reasons[:6]))
            return
        if s.modified_since_saved or not s.working_version_id:
            if not self.ui.confirm(self, "Build with this version",
                                   "The working copy has changes that are not saved as a version, and a build can only use a saved "
                                   "version.\n\nSave them as a new version and build with it?", "Save and build with it", "Cancel"):
                return
            name = self.ui.get_text(self, "Save as version", "Name for this version:", self.suggest_version_name())
            if name is None:
                return
            try:
                info = s.save_and_pin(name)
            except ValueError as error:
                self.ui.warn(self, "Cannot save version", str(error))
                return
            self.say(f"Saved and pinned '{info.name}': the next disc build uses it")
            return
        if s.working_version_id == s.pinned_id:
            self.say("This version is already the one the build uses.")
            return
        self._pin_version(s.working_version_id)

    def reset_defaults(self):
        self.state.reset_defaults()
        self.say("Working copy reset to the source defaults (Ctrl+Z to undo). Saved versions are unchanged.")

    # -- outliner menu
    def _outliner_menu(self, pos, keys):
        s = self.state
        if not keys:
            return
        m = QMenu(self)
        m.addAction(self.a_card)
        m.addAction(self.a_model)
        m.addAction(self.a_default)
        m.addSeparator()
        tags = {s.lookup(k).model_tag for k in keys if s.lookup(k)}
        sel_model = m.addAction(icon("box"), "Select all of this model")
        sel_model.setEnabled(len(tags) == 1 and None not in tags)
        sel_model.triggered.connect(self.slot(lambda: s.select_model(next(iter(tags)))))
        m.addAction(self.a_focus)
        if any(r.can_bake for r in s.card_requirements(keys)):
            m.addSeparator()
            m.addAction(self.a_bake)
        m.exec(pos)

    OUTLINER_DIGITS = tuple(getattr(Qt, f"Key_{i}") for i in range(1, 10))

    def eventFilter(self, obj, event):
        if obj is self.outliner.tree and event.type() == QEvent.KeyPress:
            key, mods = event.key(), event.modifiers()
            if key == Qt.Key_Delete:
                self.convert_selection_to_default()
                return True
            if self.state is not None and not mods & (Qt.AltModifier | Qt.MetaModifier):
                plain = not mods & ~Qt.KeypadModifier
                digit = key in self.OUTLINER_DIGITS
                if (plain and key in (Qt.Key_F, Qt.Key_Home, Qt.Key_G, Qt.Key_L, Qt.Key_B)) or (digit and (plain or mods & Qt.ControlModifier)):
                    # the viewport's single-key commands mean the same thing after a pick in the outliner
                    if key == Qt.Key_F:
                        self._vp("frame_selection")
                    elif key == Qt.Key_Home:
                        self._vp("frame_all")
                    else:
                        self._vp("hotkey", key, mods)
                    return True
        return super().eventFilter(obj, event)

    # ----------------------------------------------------------------------------------------------- timeline
    def _set_tick(self, tick):
        self.state.set_tick(tick)

    def set_playing(self, on, quiet=False):
        s = self.state
        if on and (s is None or not s.is_cutscene):
            on = False
        if on == self._playing:
            return
        self._playing = on
        self.timeline.set_playing(on)
        if on:
            if s.tick >= s.ticks:
                s.set_tick(0)
            self._play_start_tick = s.tick
            self._play_clock.restart()
            self._play_timer.start()
        else:
            self._play_timer.stop()

    def _stop_play(self):
        self.set_playing(False)

    def _play_step(self):
        s = self.state
        t = self._play_start_tick + int(self._play_clock.elapsed() * S.TICKS_PER_SECOND / 1000.0)
        if t >= s.ticks:
            if self._loop:
                self._play_start_tick = 0
                self._play_clock.restart()
                t = 0
            else:
                s.set_tick(s.ticks)
                self._stop_play()
                return
        s.set_tick(t)

    def set_pilot(self, on=False, quiet=False):
        s = self.state
        on = bool(on) and s is not None and s.is_cutscene and bool(s.timeline.camera_events)
        self._pilot = on
        self.timeline.set_pilot(on, bool(s and s.is_cutscene and s.timeline.camera_events))
        self.a_pilot.blockSignals(True)
        self.a_pilot.setChecked(on)
        self.a_pilot.blockSignals(False)
        if on:
            self._look_through()
        else:
            self._vp("look_through", None)

    def _look_through(self):
        cam = self.state.camera_at_tick()
        self._vp("look_through", cam)
        if cam is None:
            self.say("No shot camera has started yet at this tick.")

    # --------------------------------------------------------------------------------------------- screenshots
    def grab_png(self, path):
        """Save a screenshot of the whole window (the OpenGL viewport is grabbed through the window system)."""
        self.repaint()
        QApplication.processEvents()
        return self.grab().save(str(path))


# ------------------------------------------------------------------------------------------------------------- entry
def parse_args(argv):
    import argparse
    p = argparse.ArgumentParser(prog="python -m tools.mapeditor", description="dce-map-editor: Halo Dreamcast map, gameplay and cutscene editor (PySide6, UE5-style viewport).")
    p.add_argument("--scene", help="start in this scene: a10a..x10hangar (level placements) or x10/x20/x30 (cutscene)")
    p.add_argument("--workspace", help="project root (default: this repository)")
    p.add_argument("--project-dir", help="profile project directory (default: assets_editable/dce-map-editor)")
    p.add_argument("--select", metavar="TEXT", help="select the items whose name contains TEXT (with --screenshot: for documentation images)")
    p.add_argument("--tick", type=int, help="cutscene tick to open at")
    p.add_argument("--check", action="store_true", help="check the install and the assets, print the result, open no window")
    p.add_argument("--screenshot", metavar="PNG", help="open the window, save a screenshot and exit")
    p.add_argument("--size", default="1680x980", help="window size for --screenshot, WxH")
    p.add_argument("--fallback-viewport", action="store_true", help="use the 2D plan viewport instead of OpenGL")
    p.add_argument("--reset-settings", action="store_true", help="forget the saved window layout and last scene")
    return p.parse_args(argv)


def check_install(workspace=None) -> int:
    """Print what is installed and what the assets lack. Exit code 0 only when the editor can open."""
    from .catalog import Catalog
    print(f"python {sys.version.split()[0]} at {sys.executable}")
    print(f"PySide6 {QtCore.__version__ if hasattr(QtCore, '__version__') else ''}".strip())
    try:
        import OpenGL  # noqa: F401
        print(f"PyOpenGL {OpenGL.__version__}")
    except ImportError:
        print("PyOpenGL missing: the 3D viewport needs it (python -m pip install PyOpenGL); the 2D plan view still works")
    print("viewport: " + ("OpenGL viewport available" if _RealViewport else f"2D plan view only ({VIEWPORT_IMPORT_ERROR or 'viewport module missing'})"))
    try:
        cat = Catalog.open(workspace)
    except AssetsMissing as error:
        print(str(error))
        return 2
    print(f"assets ok: {len(cat.models)} models, {len(cat.bsp_names)} BSPs, scenes {', '.join(cat.scenes)}")
    for w in cat.warnings:
        print("note: " + w)
    return 0


def main(argv=None) -> int:
    args = parse_args(sys.argv[1:] if argv is None else argv)
    if args.check:
        return check_install(args.workspace)
    from .catalog import Catalog
    if hasattr(QtCore.Qt, "HighDpiScaleFactorRoundingPolicy"):
        QApplication.setHighDpiScaleFactorRoundingPolicy(QtCore.Qt.HighDpiScaleFactorRoundingPolicy.PassThrough)
    try:   # the GL format (core profile, MSAA) is set before the first window exists
        from .render import make_surface_format
        QtGui.QSurfaceFormat.setDefaultFormat(make_surface_format())
    except Exception:   # noqa: BLE001 - the viewport sets its own format; this only helps the first context
        pass
    app = QApplication.instance() or QApplication(["dce-map-editor"])
    app.setApplicationName(APP_NAME)
    apply_theme(app)
    settings_file = os.environ.get("MAPEDITOR_SETTINGS_FILE")   # a portable/test settings file instead of the registry
    settings = QSettings(settings_file, QSettings.IniFormat) if settings_file else QSettings(SETTINGS_ORG, SETTINGS_APP)
    if args.reset_settings:
        settings.clear()
    catalog, error = None, None
    try:
        catalog = Catalog.open(args.workspace)
    except AssetsMissing as e:
        error = e
    except Exception as e:   # noqa: BLE001 - damaged asset file: show it in the window, not as a traceback
        error = e
    win = MainWindow(catalog, error=error, project_dir=args.project_dir, settings=settings, scene=args.scene,
                     force_fallback=args.fallback_viewport)
    if args.screenshot:
        w, _, h = args.size.partition("x")
        win.resize(int(w), int(h or 900))
    win.show()
    if win.state is not None:
        if args.tick is not None and win.state.is_cutscene:
            win.state.set_tick(args.tick)
        if args.select:
            win.select_matching(args.select, seek=args.tick is None)    # an explicit --tick wins over the jump to where the actors exist
    if args.screenshot:
        def shoot():
            ok = win.grab_png(args.screenshot)
            print(f"screenshot {'saved' if ok else 'FAILED'}: {args.screenshot}")
            app.exit(0 if ok else 1)
        QTimer.singleShot(2500, shoot)
    return app.exec()
