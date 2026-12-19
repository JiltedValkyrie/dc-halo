"""Halo Dreamcast map editor window (PySide6): Outliner, Details, Budget/Issues, Timeline, viewport, toolbar, menus.

Everything stateful lives in tools/mapeditor/state.py (EditorState, no Qt); this module only shows it and forwards user
intent. Layout follows Unreal Engine 5: viewport centre, Outliner top right, Details below it, Budget/Issues docked at
the bottom, a timeline bar under the viewport for cutscenes, dark theme.

Run:  python -m tools.mapeditor     or     python tools/mapeditor/main.py     (dce-map-editor.bat on Windows)
"""
from __future__ import annotations

import base64
import functools
import html
import json
import math
import os
import re
import sys
import traceback
from pathlib import Path

from . import ROOT

try:
    from PySide6 import QtCore, QtGui, QtWidgets
    from PySide6.QtCore import QBuffer, QByteArray, QElapsedTimer, QEvent, QIODevice, QPointF, QRectF, QSettings, QSize, Qt, QTimer, Signal
    from PySide6.QtGui import (QAction, QActionGroup, QBrush, QColor, QFont, QIcon, QKeySequence, QPainter, QPainterPath,
                               QPalette, QPen, QPixmap, QPolygonF, QImage)
    from PySide6.QtWidgets import (QAbstractItemView, QApplication, QCheckBox, QComboBox, QDialog, QDockWidget, QFormLayout, QFrame,
                                   QHBoxLayout, QHeaderView, QInputDialog, QLabel, QLineEdit, QListWidget, QListWidgetItem,
                                   QMainWindow, QMenu, QMessageBox, QPlainTextEdit, QProgressBar, QPushButton, QScrollArea,
                                   QSizePolicy, QSpinBox, QSplitter, QStackedWidget, QStatusBar, QTabWidget, QToolBar, QToolButton,
                                   QTreeWidget, QTreeWidgetItem, QVBoxLayout, QWidget, QCompleter, QStyledItemDelegate,
                                   QDoubleSpinBox, QFileDialog, QDialogButtonBox, QToolTip)
except ImportError as _error:   # pragma: no cover - message for machines without PySide6
    raise ImportError("The map editor needs PySide6. Install: python -m pip install PySide6-Essentials PyOpenGL numpy pillow") from _error

from . import state as S
from . import bake as B
from . import groups as MG
from . import mpstarts as MS_KEYS
from . import viewstats as VS
from . import charlod
from .paths import AssetsMissing

DEFAULT_MAP = "a10"


def _import_3d():
    """tools/assets/import_3d.py (on sys.path through tools.mapeditor); a function so tests can substitute it."""
    import importlib
    return importlib.import_module("import_3d")


def _export_3d():
    import importlib
    return importlib.import_module("export_3d")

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
    elif name == "disc":
        p.drawEllipse(QPointF(12, 12), 9, 9)
        p.drawEllipse(QPointF(12, 12), 2.5, 2.5)
        p.drawArc(QRectF(6.5, 6.5, 11, 11), 100 * 16, 70 * 16)
    elif name == "help":
        p.drawEllipse(QPointF(12, 12), 9, 9)
        p.drawArc(QRectF(9, 6.5, 6, 6), -60 * 16, 240 * 16)
        p.drawLine(QPointF(13.5, 12), QPointF(12, 14))
        p.setBrush(fill)
        p.drawEllipse(QPointF(12, 17.3), 0.7, 0.7)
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

    def __init__(self, text="", color=C["dim"], parent=None, big=False):
        super().__init__(parent)
        self.big = big
        self.color = color
        self.set(text, color)

    def set(self, text, color):
        self.setText(text)
        self.color = color
        size = "font-size: 11pt; padding: 4px 14px; border-radius: 12px;" if self.big else "padding: 1px 8px; border-radius: 8px;"
        self.setStyleSheet(f"QLabel {{ background: {rgba(color, 0.18)}; color: {color}; border: 1px solid {rgba(color, 0.5)};"
                           f" {size} font-weight: 600; }}")
        self.setSizePolicy(QSizePolicy.Maximum, QSizePolicy.Fixed)


class SegmentedControl(QWidget):
    """Default | Model | Card (or the `options` given). `chosen(id)` fires on a click (also on the current one); value MIXED
    shows no selection."""
    chosen = Signal(str)

    # (id, label, icon glyph, icon colour key[, tooltip])
    OPTIONS = (("model", "3D model", "model", "model", "Always draw the real 3D model."),
               ("card", "Flat picture (card)", "card", "card",
                "Draw a flat picture of the model that turns to face the camera: much cheaper, looks flat up close. "
                "Needs a baked card."),
               ("default", "Automatic", "default", "dim", "Let the game decide (it draws the 3D model)."))
    LOD_OPTIONS = (("auto", "Automatic", "default", "dim",
                    "The game picks: the low version when far away or when the frame is busy (people past the Character LOD distance: about "
                    f"{S.wu_to_m(S.ACTOR_LOW_DISTANCE):.0f} m / {S.ACTOR_LOW_DISTANCE:g} world units unless View > Detail preview changes it)."),
                   ("high", "Always high", "model", "model",
                    "Always the detailed version, even far away or when the frame is busy (only when the frame has no room "
                    "left does the game still use the low one)."),
                   ("low", "Always low", "model", "dim", "Always the simple, cheaper version, even up close."))

    def __init__(self, parent=None, options=None):
        super().__init__(parent)
        lay = QHBoxLayout(self)
        lay.setContentsMargins(0, 0, 0, 0)
        lay.setSpacing(0)
        self.buttons = {}
        options = options or self.OPTIONS
        self.tips = {}
        for i, (oid, text, glyph, color, *tip) in enumerate(options):
            b = QToolButton()
            b.setText(" " + text)
            self.tips[oid] = tip[0] if tip else ""
            b.setToolTip(self.tips[oid])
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
            b.setToolTip(reason or self.tips.get(oid, ""))
            b.setChecked(value == oid)
        for b in self.buttons.values():
            if value is None:
                b.setChecked(False)


# ---- wheel-safe input boxes (2026-10-22) ----
# A combo or spin box takes the mouse wheel only once it has focus (a click or Tab): over an unfocused box the wheel scrolls the
# panel it sits in, as it does over a label. Qt's default (Qt.WheelFocus) let a wheel pass both grab focus and change the value.
def pass_wheel_to_scroll_area(widget, event):
    """Give a wheel event the box does not take to the nearest scroll area around it (its viewport scrolls); outside any scroll
    area the event is ignored (Qt then offers it to the parents)."""
    from PySide6.QtGui import QWheelEvent
    area = widget.parentWidget()
    while area is not None and not isinstance(area, QtWidgets.QAbstractScrollArea):
        area = area.parentWidget()
    if area is None:
        event.ignore()
        return
    view = area.viewport()
    glob = event.globalPosition()
    QApplication.sendEvent(view, QWheelEvent(QPointF(view.mapFromGlobal(glob.toPoint())), glob, event.pixelDelta(), event.angleDelta(),
                                             event.buttons(), event.modifiers(), event.phase(), event.inverted()))
    event.accept()


class NoWheelComboBox(QComboBox):
    """QComboBox that ignores the wheel until it has focus (the event then goes to the parent scroll area)."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setFocusPolicy(Qt.StrongFocus)

    def wheelEvent(self, event):
        if self.hasFocus():
            super().wheelEvent(event)
        else:
            pass_wheel_to_scroll_area(self, event)


class _ScrubMixin:
    """Wheel only with focus (as NoWheelComboBox), plus drag scrubbing: Alt + press-drag in the box, or a press-drag on a label given
    to attach_scrub_label: right raises, left lowers, one singleStep per SCRUB_PIXELS of travel; Shift = SCRUB_FINE times the travel per
    step (10x finer), Ctrl = SCRUB_COARSE steps at a time. The world-unit boxes step 0.1 wu (the profile's own unit), so a drag moves
    0.1 wu per 10 px and Shift 0.1 wu per 100 px. A plain press-drag in the box still selects its text. The value is committed once, on
    release (valueChanged fires one time: one undo step); while dragging the box shows the value with its signals blocked."""
    SCRUB_PIXELS = 10
    SCRUB_FINE = 10
    SCRUB_COARSE = 10

    def _scrub_init(self):
        self.setFocusPolicy(Qt.StrongFocus)
        self._scrub_press = None    # global x of the press, None when no button is down
        self._scrub_from = None     # the value the drag started from, None when not scrubbing
        self._scrub_handles = set()
        self.lineEdit().installEventFilter(self)

    def attach_scrub_label(self, label):
        """Make `label` a scrub handle for this box (a press-drag on it scrubs at once)."""
        label.setCursor(Qt.SizeHorCursor)
        label.installEventFilter(self)
        self._scrub_handles.add(label)

    def wheelEvent(self, event):
        if self.hasFocus():
            super().wheelEvent(event)
        else:
            pass_wheel_to_scroll_area(self, event)

    def _scrub_low(self):
        """The lowest value a scrub may reach: one step above the minimum when that minimum is a special text ("mixed")."""
        return self.minimum() + (self.singleStep() if self.specialValueText() else 0)

    def _scrub_begin(self):
        start = self.value()
        if self.specialValueText() and start <= self.minimum():
            start = min(max(0, self._scrub_low()), self.maximum())
        self._scrub_from = start
        self.lineEdit().deselect()
        QApplication.setOverrideCursor(Qt.SizeHorCursor)

    def _scrub_move(self, x, modifiers):
        travel = x - self._scrub_press
        pixels = self.SCRUB_PIXELS * (self.SCRUB_FINE if modifiers & Qt.ShiftModifier else 1)
        steps = int(travel / pixels)
        steps *= self.SCRUB_COARSE if modifiers & Qt.ControlModifier else 1
        value = min(max(self._scrub_from + steps * self.singleStep(), self._scrub_low()), self.maximum())
        self.blockSignals(True)
        self.setValue(value)
        self.blockSignals(False)

    def _scrub_end(self):
        final = self.value()
        self.blockSignals(True)
        self.setValue(self._scrub_from)
        self.blockSignals(False)
        self._scrub_from = None
        QApplication.restoreOverrideCursor()
        self.setValue(final)        # one valueChanged, only when the value moved

    def eventFilter(self, obj, event):
        kind = event.type()
        handle = obj in self._scrub_handles
        if (kind == QEvent.MouseButtonPress and event.button() == Qt.LeftButton and self.isEnabled() and
                (handle or event.modifiers() & Qt.AltModifier)):
            self._scrub_press = event.globalPosition().x()
            self.setFocus(Qt.MouseFocusReason)
            self._scrub_begin()
            return True
        if kind == QEvent.MouseMove and self._scrub_from is not None:
            self._scrub_move(event.globalPosition().x(), event.modifiers())
            return True
        if kind == QEvent.MouseButtonRelease and event.button() == Qt.LeftButton and self._scrub_from is not None:
            self._scrub_press = None
            self._scrub_end()
            return True
        return super().eventFilter(obj, event)


class ScrubSpinBox(_ScrubMixin, QSpinBox):
    def __init__(self, parent=None):
        super().__init__(parent)
        self._scrub_init()


class ScrubDoubleSpinBox(_ScrubMixin, QDoubleSpinBox):
    def __init__(self, parent=None):
        super().__init__(parent)
        self._scrub_init()


class LodCombo(NoWheelComboBox):
    """The Detail choice as a dropdown (was a row of buttons): `chosen(id)` on a , the same ids and tooltips as
    SegmentedControl.LOD_OPTIONS. A choice the selection cannot take is greyed (kept in its place, its tooltip says why); a mixed
    selection shows no entry."""
    chosen = Signal(str)

    def __init__(self, options, parent=None):
        super().__init__(parent)
        self.tips = {}
        for oid, text, glyph, color, *tip in options:
            self.addItem(icon(glyph, C[color]), text, oid)
            self.tips[oid] = tip[0] if tip else ""
            self.setItemData(self.count() - 1, self.tips[oid], Qt.ToolTipRole)
        self.setPlaceholderText("mixed")
        self.insertSeparator(self.count())
        self.addItem("Model detail levels (the game's OBJECT DETAIL setting picks):")
        self._tier_header = self.count() - 1
        self._tier_rows = {}
        for name in S.TIER_NAMES:
            self.addItem(name.capitalize())
            self._tier_rows[name] = self.count() - 1
        for row in range(len(options), self.count()):   # information only: never a choice
            item = self.model().item(row)
            if item is not None:
                item.setEnabled(False)
        self.set_tiers(())
        self.activated.connect(lambda index: self.chosen.emit(self.itemData(index)))

    def item_enabled(self, oid):
        return bool(self.model().item(self.findData(oid)).isEnabled())

    TIER_TEXT = {"all": "{0}: in this model", "some": "{0}: in some of the selected models", "none": "{0}: not in this model"}
    TIER_TIP = {"all": "This model has a {0} version. The game's OBJECT DETAIL setting picks it; it cannot be chosen per thing here.",
                "some": "Only some of the selected models have a {0} version.",
                "none": "This model has no {0} version."}

    def set_tiers(self, rows):
        """rows: ((tier name, 'all' | 'some' | 'none'), ...) from SharedFields.lod_tiers; () hides the tier list (no model data).
        The rows keep their places whatever a model holds."""
        known = dict(rows)
        view = self.view()
        view.setRowHidden(self._tier_header, not known)
        view.setRowHidden(self._tier_header - 1, not known)   # the separator
        for name, row in self._tier_rows.items():
            have = known.get(name, "none")
            self.setItemText(row, self.TIER_TEXT[have].format(name.capitalize()))
            self.setItemData(row, self.TIER_TIP[have].format(name), Qt.ToolTipRole)
            view.setRowHidden(row, not known)

    def set_state(self, value, choices):
        """value: an option id, or None (nothing chosen: a mixed selection); choices: ((id, label, enabled, reason), ...)."""
        for oid, _, enabled, reason in choices:
            item = self.model().item(self.findData(oid))
            item.setEnabled(bool(enabled))
            item.setToolTip(reason or self.tips.get(oid, ""))
        self.setCurrentIndex(self.findData(value) if value is not None else -1)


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
    contextMenuRequested = Signal(object, object)   # (global point, key or None): right click
    hoverChanged = Signal(object)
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
            if e.disabled:
                color.setAlpha(70)                   # removed from the game: a ghost
            p.setPen(QPen(QColor("#ffffff"), 2) if e.key in self.selection else Qt.NoPen)
            p.setBrush(color)
            p.drawEllipse(pt, 5, 5)
            if self.show_flags.get("labels") and self._zoom > 4:
                p.setPen(QColor(C["dim"]))
                p.drawText(pt + QPointF(7, 4), e.label + ("  [REMOVED]" if e.disabled else ""))

    def key_at(self, x, y):
        best, best_d = None, 144.0
        for e in self.entities:
            if getattr(e, "context", False):
                continue
            pt = self._screen(e.position[0], e.position[1])
            d = (pt.x() - x) ** 2 + (pt.y() - y) ** 2
            if d < best_d:
                best, best_d = e.key, d
        return best

    def mousePressEvent(self, ev):
        if ev.button() == Qt.RightButton:            # the plan view has no fly: a right click is the context menu
            key = self.key_at(ev.position().x(), ev.position().y())
            if key is not None and key not in self.selection:
                self.selection = {key}
                self.update()
                self.selectionChanged.emit({key})
            self.contextMenuRequested.emit(ev.globalPosition().toPoint(), key)
            return
        if ev.button() != Qt.LeftButton:
            return
        best = self.key_at(ev.position().x(), ev.position().y())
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
    """Scene-wide tree: plain category (People, Enemies & allies, Vehicles, Doors & switches, Props, ...) -> model or group ->
    thing, with category chips, search, filters, plain badges (Removed, Script uses it, Not in campaign) and a right-click menu."""
    selectionChanged = Signal(list)          # keys, user driven only
    contextRequested = Signal(object, list)  # global pos, keys
    filterChanged = Signal()
    activated = Signal(list)                 # double click / Enter: focus these keys

    COLS = ("Name", "Model", "Shown as", "", "", "Notes")
    CHIP_COLUMNS = 3

    def __init__(self, parent=None):
        super().__init__(parent)
        self.filter = S.OutlinerFilter()
        self._items = []
        self._by_key = {}
        self._syncing = False
        self._kinds = []
        self._categories = []
        self.chips = {}
        lay = QVBoxLayout(self)
        lay.setContentsMargins(8, 8, 8, 8)
        lay.setSpacing(6)
        row = QHBoxLayout()
        row.setSpacing(6)
        self.search = QLineEdit()
        self.search.setPlaceholderText("Search: name, model, category...")
        self.search.setToolTip("Type part of a name (crewman, door, crate...). Every word must match.")
        self.search.setClearButtonEnabled(True)
        self.search.addAction(icon("search", C["dim"]), QLineEdit.LeadingPosition)
        self.search.textChanged.connect(self._on_filter_changed)
        row.addWidget(self.search, 1)
        self.filter_button = QToolButton()
        self.filter_button.setIcon(icon("filter"))
        self.filter_button.setToolTip("More filters: removed from the game, kind, shown as, has a choice, card missing")
        self.filter_button.setPopupMode(QToolButton.InstantPopup)
        self.filter_menu = QMenu(self.filter_button)
        self.filter_button.setMenu(self.filter_menu)
        row.addWidget(self.filter_button)
        lay.addLayout(row)
        self.chip_host = QWidget()
        self.chip_host.setToolTip("Show only these categories (click again to show everything)")
        self.chip_grid = QtWidgets.QGridLayout(self.chip_host)
        self.chip_grid.setContentsMargins(0, 0, 0, 0)
        self.chip_grid.setSpacing(4)
        lay.addWidget(self.chip_host)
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
        head.setSectionResizeMode(5, QHeaderView.Interactive)
        for c, width in ((2, 70), (3, 24), (4, 24)):
            head.setSectionResizeMode(c, QHeaderView.Fixed)
            self.tree.setColumnWidth(c, width)
        self.tree.setColumnWidth(1, 96)
        self.tree.setColumnWidth(5, 100)
        self.tree.setTextElideMode(Qt.ElideMiddle)                  # 'h gun rack #12' loses its middle, never its number
        self.tree.setIndentation(14)
        self.tree.setHeaderLabels(["Name", "Model", "Shown as", "", "", "Notes"])
        hi = self.tree.headerItem()
        for c, tip in ((0, "Plain name; the level's own name is in brackets"), (1, "The model it is drawn with"),
                       (2, "3D model or flat picture (card); for markers what they are"),
                       (3, "A dot: you made a choice for it (not Automatic)"), (4, "Card state, when it is a flat picture"),
                       (5, "Removed = left out of the game. Script uses it = a mission script or cutscene needs it. "
                           "Not in campaign = the campaign never loads it.")):
            hi.setToolTip(c, tip)
        self.tree.itemSelectionChanged.connect(self._on_selection)
        self.tree.customContextMenuRequested.connect(self._on_context)
        self.tree.itemDoubleClicked.connect(self._on_double)
        lay.addWidget(self.tree, 1)
        self._build_filter_menu()

    # -- filter UI
    def _build_chips(self, categories):
        """One checkable chip per category present (none checked = everything)."""
        while self.chip_grid.count():
            w = self.chip_grid.takeAt(0).widget()
            if w is not None:
                w.deleteLater()
        self.chips = {}
        for i, cat in enumerate(categories):
            b = QToolButton()
            b.setText(cat)
            b.setCheckable(True)
            b.setChecked(cat in self.filter.categories)
            b.setToolTip(f"Show only {cat.lower()} (several chips can be on; none on shows everything)")
            b.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Fixed)
            b.setStyleSheet(f"QToolButton {{ background:{C['panel2']}; border:1px solid {C['border']}; border-radius:9px; "
                            f"padding:1px 8px; }} QToolButton:checked {{ background:{C['select_dim']}; border-color:{C['select']}; "
                            "color:white; }")
            b.toggled.connect(self._on_filter_changed)
            self.chip_grid.addWidget(b, i // self.CHIP_COLUMNS, i % self.CHIP_COLUMNS)
            self.chips[cat] = b
        self.chip_host.setVisible(bool(categories))

    def _build_filter_menu(self, kinds=()):
        m = self.filter_menu
        m.clear()
        self._kind_actions = {}
        self._removed_action = m.addAction("Removed from game (only those)")
        self._removed_action.setCheckable(True)
        self._removed_action.setChecked(self.filter.removed)
        self._removed_action.setToolTip("Show only the things you removed from the game, to put them back")
        self._removed_action.toggled.connect(self._on_filter_changed)
        m.addSeparator()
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
        for key, text in (("", "Any"), ("model", "3D model"), ("card", "Flat picture (card)")):
            a = shown.addAction(text)
            a.setCheckable(True)
            a.setChecked(self.filter.shown_as == key)
            group.addAction(a)
            a.toggled.connect(self._on_filter_changed)
            self._shown_actions[key] = a
        self._override_action = m.addAction("You made a choice (not Automatic)")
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
        self._build_chips(self._categories)
        self._update_filter_button()
        self.filterChanged.emit()

    def set_category_filter(self, categories):
        """Turn the category chips on for exactly `categories` (tests and scripts)."""
        for cat, b in self.chips.items():
            b.blockSignals(True)
            b.setChecked(cat in categories)
            b.blockSignals(False)
        self._on_filter_changed()

    def _on_filter_changed(self, *_):
        kinds = frozenset(k for k, a in self._kind_actions.items() if a.isChecked())
        shown = next((k for k, a in self._shown_actions.items() if a.isChecked() and k), "")
        cats = frozenset(c for c, b in self.chips.items() if b.isChecked())
        self.filter = S.OutlinerFilter(self.search.text(), kinds, shown, self._override_action.isChecked(),
                                       self._missing_action.isChecked(), cats, self._removed_action.isChecked())
        self._update_filter_button()
        self.filterChanged.emit()

    def _update_filter_button(self):
        f = self.filter
        active = bool(f.kinds or f.shown_as or f.has_override or f.card_missing or f.removed)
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
        order = {c: i for i, c in enumerate(S.CATEGORIES)}
        categories = sorted({i.category for i in items if i.category}, key=lambda c: order.get(c, 99))
        if categories != self._categories:
            self._categories = categories
            self._build_chips(categories)
        expanded = self._expanded_paths()
        scroll = self.tree.verticalScrollBar().value()
        shown = S.filter_items(self._items, self.filter)
        shown.sort(key=lambda i: order.get(i.category, 99))         # categories in their fixed order, stable inside
        self._syncing = True
        self.tree.setUpdatesEnabled(False)
        self.tree.clear()
        self._by_key = {}
        bsp_groups = {}
        multi = len({b for i in shown for b in (i.bsp_names or ("",))}) > 1
        for item in shown:
            if item.group:                                   # category > model or group > thing
                parent = self.tree.invisibleRootItem()
                path = ("cat",)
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
        name = item.display or item.label
        if item.source == "gameplay":
            it.setText(0, name)
            it.setIcon(0, icon("dot", C["warn"] if item.disabled else C["accent"]))
            it.setText(1, item.model_short if item.model_tag is not None else "")
            it.setText(2, item.badge.lower())
            it.setIcon(3, QIcon())
            it.setIcon(4, QIcon())
            it.setText(5, ", ".join(item.badges))
            it.setForeground(5, QBrush(QColor(C["warn"])))
            self._ghost(it, item.disabled)
            tip = item.tooltip
            for c in (0, 1, 2, 5):
                it.setToolTip(c, tip)
            return
        card = item.shown_as == "card"
        it.setText(0, name)
        it.setIcon(0, icon("card" if card else "model", C["card"] if card else C["model"]))
        it.setText(1, item.model_short)
        it.setText(2, "Picture" if card else "3D model")
        it.setForeground(2, QBrush(QColor(C["card"] if card else C["model"])))
        font = it.font(2)
        font.setBold(item.override is not None)
        it.setFont(2, font)
        if item.override:
            it.setIcon(3, icon("dot", C["card"] if item.override == "card" else C["model"]))
            it.setToolTip(3, f"Your choice: {S.REP_PLAIN[item.override]}")
        else:
            it.setIcon(3, QIcon())
            it.setToolTip(3, "Automatic (no choice made)")
        if item.card_state:
            name, color = STATE_ICON[item.card_state]
            if item.stale_card and item.card_state == cp.READY:
                name, color = "warn", C["warn"]
            it.setIcon(4, icon(name, color))
            it.setToolTip(4, S.STATE_TEXT.get(item.card_state, item.card_state) + (f"\n{item.card_reason}" if item.card_reason else ""))
        else:
            it.setIcon(4, QIcon())
        flags = list(item.badges)
        if item.cull_distance is not None and not item.disabled:
            flags.append(f"up to {S.wu_to_m(item.cull_distance):.0f} m")
        it.setText(5, ", ".join(flags))
        it.setForeground(5, QBrush(QColor(C["warn"] if "Removed" in flags or "Not in campaign" in flags else C["dim"])))
        self._ghost(it, item.disabled)
        tip = item.tooltip
        for c in (0, 1, 2, 5):
            it.setToolTip(c, tip)

    @staticmethod
    def _ghost(it, removed):
        """A thing removed from the game: its name in italics (the viewport draws it as a ghost)."""
        font = it.font(0)
        font.setItalic(bool(removed))
        it.setFont(0, font)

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
    """One model's card status: state, VRAM, clips and the reason."""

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


INFO_HELP = {
    "What": "The category it is listed under on the left (People, Props, Doors & switches...).",
    "Name": "The level's own name for it (the scenario name).",
    "Kind": "The level's object type (biped = person, scenery = prop, machine = door or lift, control = switch).",
    "Model": "The 3D model it is drawn with.",
    "Scene": "The cutscene it belongs to.",
    "BSP": "The part of the level it is in.",
    "Layer": "Which mission data it comes from.",
    "Alive": "When it exists in the cutscene (in ticks, 30 per second).",
    "In campaign": "No: the campaign never loads this kind of level row, so changes here do nothing in the campaign.",
    "Script created": "A mission script creates it (it is not there from the start).",
    "Script uses it": "A mission script or cutscene needs it: removing it may break the mission.",
    "Draws out to": "How far away the game still draws it.",
    "Pickup at runtime": "What the game makes of it when you walk over it.",
}


def reflection_base_name(label):
    """A reflection row's group name: the label without a trailing ' (material N)'."""
    return re.sub(r"\s*\(material \d+\)\s*$", "", str(label), flags=re.I).strip() or str(label)


def reflection_name_key(text):
    """The material's file name the shared 'all maps' rule is keyed by (tools/assets/reflection_materials.name_key)."""
    text = str(text)
    m = re.match(r"\d+:(.*)$", text, re.S)
    if m:
        text = m.group(1)
    text = text.replace("/", "\\").rsplit("\\", 1)[-1].lower()
    return re.sub(r"\s*\(material \d+\)\s*$", "", text).strip()


def reflection_shader_path(key):
    """The shader path of a reflection row key ('<material index>:<path>' for a BSP, the path for a model)."""
    return re.sub(r"^\s*\d+:", "", str(key))


def reflection_material_index(row):
    m = re.search(r"\(material (\d+)\)\s*$", str(row.get("label", "")), re.I) or re.match(r"\s*(\d+):", str(row.get("key", "")))
    return int(m.group(1)) if m else None


def preview_png_uri(rgba, size=128, floor=64):
    """data: URI of a PNG preview of an RGBA (H, W, 4) texture: alpha over a dark checker, longest side <= size (small ones enlarged to floor)."""
    import numpy as np
    arr = np.asarray(rgba, dtype=np.uint8)
    h, w = arr.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    check = (((yy // 8 + xx // 8) % 2) * 20 + 40).astype(np.float32)[..., None]
    a = arr[..., 3:4].astype(np.float32) / 255.0
    out = np.empty((h, w, 4), np.uint8)
    out[..., :3] = (arr[..., :3] * a + check * (1.0 - a)).astype(np.uint8)
    out[..., 3] = 255
    img = QImage(out.data, w, h, w * 4, QImage.Format_RGBA8888)      # `out` must outlive img: scaled() below copies
    longest = max(w, h)
    if longest > size or longest < floor:
        target = size if longest > size else floor
        img = img.scaled(target, target, Qt.KeepAspectRatio,
                         Qt.SmoothTransformation if longest > size else Qt.FastTransformation)
    data = QByteArray()
    buf = QBuffer(data)
    buf.open(QIODevice.WriteOnly)
    img.save(buf, "PNG")
    buf.close()
    return "data:image/png;base64," + base64.b64encode(bytes(data)).decode("ascii")


class HoverCheck(QCheckBox):
    """A checkbox whose tooltip is built on hover by `tip()` (html or plain text; empty keeps the static tooltip)."""

    def __init__(self, text="", tip=None, parent=None):
        super().__init__(text, parent)
        self.tip = tip

    def event(self, e):
        if e.type() == QEvent.ToolTip and self.tip is not None:
            text = self.tip()
            if text:
                QToolTip.showText(e.globalPos(), text, self)
                return True
        return super().event(e)


class MasterCheck(HoverCheck):
    """Tri-state group master: a click turns everything on (from off or partial) or everything off (from on), never partial."""

    def __init__(self, text="", tip=None, parent=None):
        super().__init__(text, tip, parent)
        self.setTristate(True)

    def nextCheckState(self):
        self.setCheckState(Qt.Unchecked if self.checkState() == Qt.Checked else Qt.Checked)


class DetailsPanel(QWidget):
    """Shows only the controls shared by every selected item (state.shared_fields decides which)."""
    representationChosen = Signal(str)
    lodChosen = Signal(str)             # 'auto' | 'high' | 'low'
    modelChosen = Signal(object)
    variantChanged = Signal(object)
    cullChanged = Signal(object)        # float wu or None (Default)
    enabledChanged = Signal(bool)
    hiddenChanged = Signal(bool)
    drawOffChanged = Signal(bool)
    heroChanged = Signal(object)        # the Hero shadow choice: None (Automatic), 'on' or 'off'
    lightsChanged = Signal(object)      # the Dynamic lights choice (#318): None (Automatic) or 'off'
    lightMaskChanged = Signal(object)   # 'This light affects' (#299): the list of classes the light shines on (S.LIGHT_MASK_LABELS keys)
    offsetChanged = Signal(str, float)  # axis 'x' | 'y' | 'z' (wu) | 'yaw' (degrees) | 'reset' (all four to 0)
    haloChanged = Signal(str, object)   # field name ('brightness'|'size'|'feather'|'depth'|'hue'|'x'|'y'|'z'|'top') and its new value, or ('reset', None)
    skullFieldChanged = Signal(str, float)   # the selected skull place: 'x' | 'y' | 'z' (wu) | 'bsp' (index)
    mpStartFieldChanged = Signal(str, float)   # the selected multiplayer start: 'x' | 'y' | 'z' (wu) | 'facing' (degrees) | 'bsp' | 'team'
    mpStartAction = Signal(str)                # 'remove' | 'reset'
    haloCopyRequested = Signal()
    haloPasteRequested = Signal()
    showAllModelsChanged = Signal(bool)
    reflectionToggled = Signal(str, bool)      # shader key, wanted
    reflectionsChanged = Signal(list)          # [(shader key, wanted)] written in one save (a group master)
    reflectionsBulk = Signal(str)              # 'on' | 'off' | 'reset'
    reflectionsApply = Signal()
    reflectionAllMaps = Signal(str, object)    # material name key, True | False | None (the shared rule for every map)
    reflectionRebuildAll = Signal(str)         # material name key
    CARDS_MAX_HEIGHT = 230
    REFLECTION_NOTE = ("Build-time performance choice: every reflective surface is drawn twice. Untick a material to stop it "
                       "reflecting in the game. The original game files stay unchanged; Reset restores the default.")

    def __init__(self, parent=None):
        super().__init__(parent)
        self._updating = False
        outer = QVBoxLayout(self)
        outer.setContentsMargins(0, 0, 0, 0)
        scroll = self.scroll = QScrollArea()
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
        self.header.setToolTip("Click a thing in the 3D view or in the list above. Ctrl+click adds more.")
        self.sub = make_label("", "dim", wrap=True)
        self.lay.addWidget(self.header)
        self.lay.addWidget(self.sub)
        self.hint = make_label("Click a thing in the 3D view or the list to change it here.", "dim", wrap=True)
        self.lay.addWidget(self.hint)
        self.info = QFormLayout()
        self.info.setLabelAlignment(Qt.AlignRight)
        self.info.setHorizontalSpacing(12)
        self.info.setVerticalSpacing(3)
        self.info_host = QWidget()
        self.info_host.setLayout(self.info)
        self.lay.addWidget(self.info_host)
        # representation
        self.rep_title = make_label("SHOW AS", "section")
        self.rep_title.setToolTip("How the game draws it: the real 3D model, or a flat picture (card) that is much cheaper.")
        self.rep = SegmentedControl()
        self.rep.setObjectName("showAs")
        self.rep.chosen.connect(self._rep_chosen)
        self.shown = make_label("", "dim", wrap=True)
        self.rep_note = make_label("", "dim", wrap=True)
        for w in (self.rep_title, self.rep, self.shown, self.rep_note):
            self.lay.addWidget(w)
        # detail (LOD; a Dreamcast departure: src/level.c draw_models, the per-instance LOD rule)
        self.lod_title = make_label("DETAIL", "section")
        self.lod_title.setToolTip("Models have a detailed version and a simple one. Pick which one the game draws.")
        self.lod = LodCombo(SegmentedControl.LOD_OPTIONS)
        self.lod.setObjectName("detail")
        self.lod.setToolTip("Automatic: the game picks. Always high: the detailed version. Always low: the simple version.")
        self.lod.chosen.connect(self._lod_chosen)
        self.lod_note = make_label("", "dim", wrap=True)
        for w in (self.lod_title, self.lod, self.lod_note):
            self.lay.addWidget(w)
            w.setVisible(False)
        # model swap
        self.model_title = make_label("MODEL", "section")
        self.model_title.setToolTip("Draw this person with another model (only the look changes).")
        self.model = NoWheelComboBox()
        self.model.setToolTip("Pick another model from the list.")
        self.model.setMaxVisibleItems(24)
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
        variant_title = make_label("LOOK VARIANT", "section")
        variant_title.setToolTip("Some models have variants (another face, helmet or colour). The number picks one.")
        vb.addWidget(variant_title)
        vrow = QHBoxLayout()
        self.variant_override = QCheckBox("Choose")
        self.variant_override.setToolTip("Tick to pick the variant yourself; untick to use the level's own.")
        self.variant_override.toggled.connect(self._variant_toggled)
        self.variant = ScrubSpinBox()
        self.variant.setToolTip("The variant number (permutation) the model uses.")
        self.variant.setRange(-32768, 32767)
        self.variant.valueChanged.connect(self._variant_changed)
        vrow.addWidget(self.variant_override)
        vrow.addWidget(self.variant, 1)
        vb.addLayout(vrow)
        self.variant_note = make_label("", "dim", wrap=True)
        vb.addWidget(self.variant_note)
        self.lay.addWidget(self.variant_box)
        # reflections (per material, build-time opt-out; tools/assets/reflection_materials.py)
        self.refl_box = QWidget()
        self.refl_box.setObjectName("reflections")
        rb = QVBoxLayout(self.refl_box)
        rb.setContentsMargins(0, 0, 0, 0)
        rb.setSpacing(4)
        self.refl_title = make_label("REFLECTIONS", "section")
        self.refl_title.setToolTip(self.REFLECTION_NOTE)
        rb.addWidget(self.refl_title)
        self.refl_note = make_label(self.REFLECTION_NOTE, "dim", wrap=True)
        rb.addWidget(self.refl_note)
        self.refl_search = QLineEdit()
        self.refl_search.setPlaceholderText("Search materials")
        self.refl_search.setClearButtonEnabled(True)
        self.refl_search.setToolTip("Show only materials whose name, kind or shader path contains this text.")
        self.refl_search.textChanged.connect(self._refl_filter_changed)
        rb.addWidget(self.refl_search)
        self.refl_rows = QVBoxLayout()
        self.refl_rows.setSpacing(2)
        rb.addLayout(self.refl_rows)
        self.refl_empty = make_label("No material matches", "dim")
        self.refl_empty.setVisible(False)
        rb.addWidget(self.refl_empty)
        self.rebuild_all_ready = None   # callable(name key) -> bool: some map has this material to rebuild (asked when a menu opens)
        self.last_refl_menu = None
        self.bitmap_for = None          # callable(row key) -> bitmap tag | None (set by the app; asked on hover only)
        self.texture_for = None         # callable(bitmap tag) -> RGBA (H, W, 4) | None
        self._refl_target = None
        self._refl_groups = []
        self._refl_tags = {}
        self._refl_png = {}
        brow = QHBoxLayout()
        self.refl_buttons = {}
        scope = " Only the materials the search shows, when it is used."
        for oid, text, tip in (("on", "All on", "Every listed material reflects." + scope),
                               ("off", "All off", "None of the listed materials reflects (cheapest)." + scope),
                               ("reset", "Reset to default", "Forget this map's choices: the build reflects what it does today. "
                                      "Rules for all maps are not touched." + scope)):
            b = QPushButton(text)
            b.setToolTip(tip)
            b.clicked.connect(lambda _=False, o=oid: self.reflectionsBulk.emit(o))
            brow.addWidget(b)
            self.refl_buttons[oid] = b
        rb.addLayout(brow)
        self.refl_apply = QPushButton("Apply now (rebuild this item)")
        self.refl_apply.setToolTip("Rebuild this item in assets_build so the game uses the choices above.")
        self.refl_apply.clicked.connect(lambda _=False: self.reflectionsApply.emit())
        rb.addWidget(self.refl_apply)
        self.lay.addWidget(self.refl_box)
        self.refl_box.setVisible(False)
        # Dreamcast-only placement tuning: draw distance and enabled (departures from OpenCE the user chooses)
        self.dc_box = QWidget()
        db = QVBoxLayout(self.dc_box)
        db.setContentsMargins(0, 0, 0, 0)
        db.setSpacing(4)
        game_title = make_label("IN THE GAME", "section")
        game_title.setToolTip("Whether the game has it at all, and how far away you can still see it.")
        db.addWidget(game_title)
        self.enabled = QCheckBox("In the game")
        self.enabled.setToolTip("Untick (or press Delete) to remove it from the game: the Dreamcast build leaves it out. "
                                "Tick again (Edit > Put back) to bring it back. Doors and switches cannot be removed.")
        self.enabled.toggled.connect(self._enabled_toggled)
        db.addWidget(self.enabled)
        self.cine_hidden = QCheckBox("Hide in cutscene")
        self.cine_hidden.setToolTip("Tick (or press H) so cutscenes do not draw it: it still exists, moves and talks, and the game "
                                    "still draws a level object. A model nothing drawn in that cutscene uses keeps its textures "
                                    "out of video memory. Click a cutscene's level props to hide them too.")
        self.cine_hidden.toggled.connect(self._hidden_toggled)
        db.addWidget(self.cine_hidden)
        self.draw_off = QCheckBox("Draw: off (still in game)")
        self.draw_off.setToolTip("Tick so the game never draws it. It is still there: collision, doors and scripts work as ever. "
                                 "Saves drawing time. A cutscene still draws it.")
        self.draw_off.toggled.connect(self._draw_off_toggled)
        db.addWidget(self.draw_off)
        self.hero_title = make_label("Hero shadow", "dim")
        self.hero = NoWheelComboBox()
        self.hero.setObjectName("hero_shadow")
        for oid, label in (("auto", S.HERO_PLAIN[None]), ("on", S.HERO_PLAIN["on"]), ("off", S.HERO_PLAIN["off"])):
            self.hero.addItem(label, oid)
        self.hero.setToolTip("Which people get the full shadow volume on WORLD SERIES and CALIBUR. Automatic: the Chief, Keyes, Johnson and the "
                             "pilot, engineer or crew who speak. Always a hero: this one too. Never: not this one. Costs Dreamcast triangles.")
        self.hero.activated.connect(self._hero_activated)
        self.hero_note = make_label("", "dim", wrap=True)
        for w in (self.hero_title, self.hero, self.hero_note):
            db.addWidget(w)
        self.lights_title = make_label("Dynamic lights", "dim")
        self.lights = NoWheelComboBox()
        self.lights.setObjectName("dynamic_lights")
        for oid, label in (("auto", S.LIGHTS_PLAIN[None]), ("off", S.LIGHTS_PLAIN["off"])):
            self.lights.addItem(label, oid)
        self.lights.setToolTip("Automatic: lit by nearby lights. Off: keeps the room's glow only. Uses less CPU. Select several characters to set them together.")
        self.lights.activated.connect(self._lights_activated)
        self.lights_note = make_label("", "dim", wrap=True)
        for w in (self.lights_title, self.lights, self.lights_note):
            db.addWidget(w)
        self.lightmask_title = make_label("This light affects", "dim")
        self.lightmask_boxes = {}
        db.addWidget(self.lightmask_title)
        for cls, label in S.LIGHT_MASK_LABELS.items():
            box = QCheckBox(label)
            box.setObjectName("light_affects_" + cls)
            box.setToolTip("Tick what this light shines on; untick a kind and the light leaves it alone. All ticked is the default (nothing changes). Needs a lights rebake.")
            box.clicked.connect(self._lightmask_clicked)
            self.lightmask_boxes[cls] = box
            db.addWidget(box)
        self.lightmask_note = make_label("", "dim", wrap=True)
        db.addWidget(self.lightmask_note)
        crow = QHBoxLayout()
        self.cull_override = QCheckBox("Visible up to")
        self.cull_override.setToolTip("Tick to hide it when the camera is farther than this many metres "
                                      f"(normally about {S.wu_to_m(S.DEFAULT_REACH_MODEL):.0f} m as a 3D model, "
                                      f"{S.wu_to_m(S.DEFAULT_REACH_CARD):.0f} m as a picture). Untick for the normal distance.")
        self.cull_override.toggled.connect(self._cull_toggled)
        self.cull = ScrubDoubleSpinBox()
        self.cull.setToolTip("Metres (one world unit is 3.048 m). Smaller = it disappears sooner, the game draws less.")
        self.cull.setRange(1.0, math.floor(S.wu_to_m(cp.CULL_MAX)))
        self.cull.setDecimals(0)
        self.cull.setSingleStep(5.0)
        self.cull.setSuffix(" m")
        self.cull.setKeyboardTracking(False)
        self.cull.valueChanged.connect(self._cull_changed)
        crow.addWidget(self.cull_override)
        crow.addWidget(self.cull, 1)
        db.addLayout(crow)
        # Offset: nudge an actor that sits in a bad spot on the Dreamcast. A spin box also holds a "mixed" step one below its
        # range, so a selection whose things disagree shows it and a nudge changes only the axis the user touched.
        self.offset_box = QWidget()
        ob = QtWidgets.QGridLayout(self.offset_box)
        ob.setContentsMargins(0, 0, 0, 0)
        ob.setSpacing(4)
        move_title = make_label("MOVE", "section")
        move_title.setToolTip("Nudge it from where the level puts it. World units (1 wu = 3.048 m); yaw turns it about the up axis.")
        ob.addWidget(move_title, 0, 0, 1, 4)
        self.offset_spins = {}
        for col, (axis, title, limit, step, suffix, decimals) in enumerate((
                ("x", "X", cp.OFFSET_MAX, cp.OFFSET_UNIT, " wu", 1), ("y", "Y", cp.OFFSET_MAX, cp.OFFSET_UNIT, " wu", 1),
                ("z", "Z (up)", cp.OFFSET_MAX, cp.OFFSET_UNIT, " wu", 1), ("yaw", "Turn", cp.YAW_OFFSET_MAX, 1.0, " °", 0))):
            spin = ScrubDoubleSpinBox()
            spin.setRange(-limit - step, limit)       # the lowest step is the "mixed" display, never emitted
            spin.setDecimals(decimals)
            spin.setSingleStep(step if axis != "yaw" else 5.0)
            spin.setSuffix(suffix)
            spin.setSpecialValueText("mixed")
            spin.setKeyboardTracking(False)
            spin.valueChanged.connect(lambda value, a=axis: self._offset_changed(a, value))
            self.offset_spins[axis] = spin
            label = make_label(title, "dim")
            label.setToolTip("Drag sideways to change it (Shift: finer, Ctrl: 10 steps at a time). In the box: Alt + drag.")
            spin.attach_scrub_label(label)
            ob.addWidget(label, 1, col)
            ob.addWidget(spin, 2, col)
        self.offset_reset = QPushButton("Reset")
        self.offset_reset.setToolTip("Put it back where the level has it.")
        self.offset_reset.clicked.connect(lambda _=False: self.offsetChanged.emit("reset", 0.0))
        ob.addWidget(self.offset_reset, 3, 0, 1, 4)
        db.addWidget(self.offset_box)
        self.dc_note = make_label("", "dim", wrap=True)
        db.addWidget(self.dc_note)
        self.lay.addWidget(self.dc_box)
        self.dc_box.setVisible(False)
        # SKULL PLACE (GitHub #33, b1 report): where the selected skull rests, typed or nudged; every change is saved to skull_places.json and src/skull_places.h
        from . import skulls as SK
        self.skull_box = QWidget()
        kb = QtWidgets.QGridLayout(self.skull_box)
        kb.setContentsMargins(0, 0, 0, 0)
        kb.setSpacing(4)
        skull_title = make_label("SKULL PLACE", "section")
        skull_title.setToolTip("Where this skull rests. Type a number, press the arrows for one small step, or drag the label. Each change is saved at once.")
        kb.addWidget(skull_title, 0, 0, 1, 4)
        self.skull_spins = {}
        for col, (field_name, title, lo, hi, step, decimals) in enumerate((
                ("x", "X", -SK.FIELD_LIMIT, SK.FIELD_LIMIT, SK.STEP, 2), ("y", "Y", -SK.FIELD_LIMIT, SK.FIELD_LIMIT, SK.STEP, 2),
                ("z", "Z (up)", -SK.FIELD_LIMIT, SK.FIELD_LIMIT, SK.STEP, 2), ("bsp", "BSP", 0.0, 255.0, 1.0, 0))):
            spin = ScrubDoubleSpinBox()
            spin.setRange(lo, hi)
            spin.setDecimals(decimals)
            spin.setSingleStep(step)
            spin.setSuffix(" wu" if field_name != "bsp" else "")
            spin.setKeyboardTracking(False)
            spin.valueChanged.connect(lambda value, f=field_name: self._skull_field_changed(f, value))
            self.skull_spins[field_name] = spin
            label = make_label(title, "dim")
            label.setToolTip("Drag sideways to change it (Shift: finer, Ctrl: 10 steps at a time). In the box: Alt + drag.")
            spin.attach_scrub_label(label)
            kb.addWidget(label, 1, col)
            kb.addWidget(spin, 2, col)
        self.skull_reach = make_label("", "dim", wrap=True)
        kb.addWidget(self.skull_reach, 3, 0, 1, 4)
        self.lay.addWidget(self.skull_box)
        self.skull_box.setVisible(False)
        self._build_mp_start_box(SK)
        # FX: Dreamcast-only per-object effects (a camera-facing glow disc today; more may follow under this heading)
        self.fx_box = QWidget()
        fb = QVBoxLayout(self.fx_box)
        fb.setContentsMargins(0, 0, 0, 0)
        fb.setSpacing(4)
        fx_title = make_label("FX", "section")
        fx_title.setToolTip("Dreamcast-only visual effects for this object.")
        fb.addWidget(fx_title)
        self.glow_on = QCheckBox("Glow")
        self.glow_on.setToolTip("A soft glowing disc that always faces the camera, the same look used elsewhere in the game. "
                                "Untick to remove it.")
        self.glow_on.toggled.connect(self._glow_toggled)
        fb.addWidget(self.glow_on)
        self.glow_box = QWidget()
        gb = QtWidgets.QGridLayout(self.glow_box)
        gb.setContentsMargins(0, 0, 0, 0)
        gb.setSpacing(4)
        self.glow_spins = {}
        # field: (label text, range, step, suffix, decimals)
        for row, (field_name, title, lo, hi, step, suffix, decimals) in enumerate((
                ("brightness", "Brightness", 0.0, cp.HALO_BRIGHT_MAX, 0.1, "", 2),
                ("size", "Size", 0.0, cp.HALO_SIZE_MAX, 0.1, " wu", 2),
                ("feather", "Feather", 0.0, 1.0, 0.05, "", 2),
                ("depth", "Pull forward", 0.0, cp.HALO_DEPTH_MAX, 0.1, " wu", 2),
                ("hue", "Colour", 0.0, 360.0, 5.0, " °", 0))):
            spin = ScrubDoubleSpinBox()
            spin.setRange(lo, hi)
            spin.setDecimals(decimals)
            spin.setSingleStep(step)
            spin.setSuffix(suffix)
            spin.setKeyboardTracking(False)
            spin.valueChanged.connect(lambda value, f=field_name: self._glow_changed(f, value))
            self.glow_spins[field_name] = spin
            label = make_label(title, "dim")
            gb.addWidget(label, row, 0)
            gb.addWidget(spin, row, 1)
        for row, (field_name, title) in enumerate((("x", "X"), ("y", "Y"), ("z", "Z"))):
            spin = ScrubDoubleSpinBox()
            spin.setRange(-cp.HALO_OFFSET_MAX, cp.HALO_OFFSET_MAX)
            spin.setDecimals(1)
            spin.setSingleStep(cp.OFFSET_UNIT)
            spin.setSuffix(" wu")
            spin.setKeyboardTracking(False)
            spin.valueChanged.connect(lambda value, f=field_name: self._glow_changed(f, value))
            self.glow_spins[field_name] = spin
            label = make_label(title, "dim")
            gb.addWidget(label, 5 + row, 0)
            gb.addWidget(spin, 5 + row, 1)
        self.glow_top = QCheckBox("Draw over everything")
        self.glow_top.setToolTip("On: always shows, even through walls or people. Off (the usual choice): hidden by anything in front of it.")
        self.glow_top.toggled.connect(self._glow_top_toggled)
        gb.addWidget(self.glow_top, 8, 0, 1, 2)
        fb.addWidget(self.glow_box)
        glow_buttons = QHBoxLayout()
        self.glow_copy = QPushButton("Copy glow")
        self.glow_copy.setToolTip("Remember this glow so Paste glow can give it to other objects.")
        self.glow_copy.clicked.connect(lambda _=False: self.haloCopyRequested.emit())
        self.glow_paste = QPushButton("Paste glow")
        self.glow_paste.setToolTip("Give every selected object the last copied glow.")
        self.glow_paste.clicked.connect(lambda _=False: self.haloPasteRequested.emit())
        glow_buttons.addWidget(self.glow_copy)
        glow_buttons.addWidget(self.glow_paste)
        fb.addLayout(glow_buttons)
        self.glow_note = make_label("", "dim", wrap=True)
        fb.addWidget(self.glow_note)
        self.lay.addWidget(self.fx_box)
        self.fx_box.setVisible(False)
        self.notes = make_label("", "dim", wrap=True)
        self.lay.addWidget(self.notes)
        self.lay.addStretch(1)
        # cards: a footer pinned under the scrolling controls, so the card state is never below the fold
        self.footer = QFrame()
        self.footer.setObjectName("detailsFooter")
        self.footer.setStyleSheet(f"QFrame#detailsFooter {{ border-top: 1px solid {C['border']}; }}")
        fl = QVBoxLayout(self.footer)
        fl.setContentsMargins(12, 8, 12, 10)
        fl.setSpacing(6)
        self.cards_title = make_label("FLAT PICTURE (CARD) STATUS", "section")
        self.cards_title.setToolTip("A flat picture must exist once per model before the game can show it.")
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
        self.cullChanged.emit(S.m_to_wu(self.cull.value()) if on else None)    # the profile keeps world units

    def _cull_changed(self, value):
        if not self._updating and self.cull_override.isChecked():
            self.cullChanged.emit(S.m_to_wu(value))

    def _offset_changed(self, axis, value):
        spin = self.offset_spins[axis]
        if not self._updating and value > spin.minimum() + 1e-9:     # the lowest step is the "mixed" display
            self.offsetChanged.emit(axis, float(value))

    def _skull_field_changed(self, field_name, value):
        if not self._updating:
            self.skullFieldChanged.emit(field_name, float(value))

    # -- multiplayer start point (Details > MULTIPLAYER START)
    MP_START_FIELDS = (("x", "X", "wu", 2), ("y", "Y", "wu", 2), ("z", "Z (up)", "wu", 2),
                       ("facing", "Facing", " deg", 1), ("bsp", "BSP", "", 0))
    MP_TEAMS = ((-1, "No team"), (0, "Red"), (1, "Blue"))

    def _build_mp_start_box(self, SK):
        """Where the selected multiplayer start stands and faces: typed, scrubbed or set with Move start here. Each change is one undo step."""
        self.mp_box = QWidget()
        box = QtWidgets.QGridLayout(self.mp_box)
        box.setContentsMargins(0, 0, 0, 0)
        box.setSpacing(4)
        title = make_label("MULTIPLAYER START", "section")
        title.setToolTip("A place a player can start a multiplayer match. Edits are part of your saved version and reach the game build.")
        box.addWidget(title, 0, 0, 1, 5)
        self.mp_spins = {}
        for col, (name, text, suffix, decimals) in enumerate(self.MP_START_FIELDS):
            spin = ScrubDoubleSpinBox()
            limit = 360.0 if name == "facing" else 255.0 if name == "bsp" else SK.FIELD_LIMIT
            spin.setRange(-limit if name not in ("bsp",) else 0.0, limit)
            spin.setDecimals(decimals)
            spin.setSingleStep(SK.STEP if name in ("x", "y", "z") else 1.0)
            spin.setSuffix(suffix if suffix.startswith(" ") or not suffix else " " + suffix)
            spin.setKeyboardTracking(False)
            spin.valueChanged.connect(lambda value, f=name: self._mp_start_field_changed(f, value))
            self.mp_spins[name] = spin
            label = make_label(text, "dim")
            spin.attach_scrub_label(label)
            box.addWidget(label, 1, col)
            box.addWidget(spin, 2, col)
        self.mp_team = NoWheelComboBox()
        for value, text in self.MP_TEAMS:
            self.mp_team.addItem(text, value)
        self.mp_team.activated.connect(lambda i: self._mp_start_field_changed("team", self.mp_team.itemData(i)))
        box.addWidget(make_label("Team", "dim"), 3, 0)
        box.addWidget(self.mp_team, 3, 1, 1, 2)
        self.mp_remove = QPushButton("Remove start")
        self.mp_remove.clicked.connect(lambda: self.mpStartAction.emit("remove"))
        self.mp_reset = QPushButton("Put back")
        self.mp_reset.clicked.connect(lambda: self.mpStartAction.emit("reset"))
        box.addWidget(self.mp_remove, 4, 0, 1, 2)
        box.addWidget(self.mp_reset, 4, 2, 1, 2)
        self.mp_note = make_label("", "dim", wrap=True)
        box.addWidget(self.mp_note, 5, 0, 1, 5)
        self.lay.addWidget(self.mp_box)
        self.mp_box.setVisible(False)

    def _mp_start_field_changed(self, name, value):
        if not self._updating:
            self.mpStartFieldChanged.emit(name, float(value))

    def show_mp_start(self, view, note=""):
        """The MULTIPLAYER START boxes for one start (a mpstarts.StartView), or hidden for None. Filled without saving."""
        self.mp_box.setVisible(view is not None)
        if view is None:
            return
        self._updating = True
        try:
            x, y, z = view.pos
            values = {"x": x, "y": y, "z": z, "facing": math.degrees(view.facing), "bsp": view.bsp}
            for name, spin in self.mp_spins.items():
                spin.setValue(float(values[name]))
            self.mp_team.setCurrentIndex(max(0, self.mp_team.findData(view.team)))
            self.mp_remove.setEnabled(not view.removed)
            self.mp_reset.setEnabled(not view.added)
            self.mp_reset.setText("Put back" if view.removed else "Reset")
            self.mp_note.setText(note)
        finally:
            self._updating = False

    def show_skull(self, place, reach_text=""):
        """The SKULL PLACE boxes for one skull place (a skull_places.json row), or hidden for None. The boxes are filled without saving."""
        self.skull_box.setVisible(place is not None)
        if place is None:
            return
        self._updating = True
        try:
            for field_name, spin in self.skull_spins.items():
                spin.setValue(float(place[field_name]))
            self.skull_reach.setText(reach_text)
        finally:
            self._updating = False

    def _glow_toggled(self, on):
        self.glow_box.setEnabled(on)
        if not self._updating:
            self.haloChanged.emit("brightness", (1.0 if on else 0.0))    # 0 clears the glow; 1.0 is a sane starting brightness

    def _glow_changed(self, field_name, value):
        if not self._updating:
            self.haloChanged.emit(field_name, float(value))

    def _glow_top_toggled(self, on):
        if not self._updating:
            self.haloChanged.emit("top", bool(on))

    def _enabled_toggled(self, on):
        if not self._updating:
            self.enabledChanged.emit(bool(on))

    def _hero_activated(self, index):
        if not self._updating:
            self.heroChanged.emit(S.HERO_IDS[self.hero.itemData(index)])

    def _lights_activated(self, index):
        if not self._updating:
            self.lightsChanged.emit(S.LIGHTS_IDS[self.lights.itemData(index)])

    def _lightmask_clicked(self, _checked=False):
        """A click on one class: every box that is not UNchecked is ticked (a box left half ticked by a mixed selection counts as ticked), so one click only changes its own class."""
        if self._updating:
            return
        ticked = [cls for cls, box in self.lightmask_boxes.items() if box.checkState() != Qt.Unchecked]
        self.lightMaskChanged.emit(ticked)

    def _hidden_toggled(self, on):
        if not self._updating:
            self.hiddenChanged.emit(bool(on))

    def _draw_off_toggled(self, on):
        if not self._updating:
            self.drawOffChanged.emit(bool(on))

    # -- reflections: groups by material name, updated in place
    def show_reflections(self, title, rows, can_apply=True, target=None):
        """rows: dicts from Catalog.reflective_materials. No rows hides the group. The same target and row keys only update
        the widgets in place (state, markers, master); otherwise the list is rebuilt, keeping the scroll position and search."""
        target = title if target is None else target
        self.refl_box.setVisible(bool(rows))
        if not rows:
            self._refl_clear()
            self._refl_target = None
            return
        self.refl_title.setText(f"REFLECTIONS: {title}")
        self.refl_apply.setEnabled(can_apply)
        shown = {r["key"] for g in self._refl_groups for r in g["rows"]}
        if target == self._refl_target and {r["key"] for r in rows} == shown:
            self._refl_update(rows)
            return
        bar = self.scroll.verticalScrollBar()
        value = bar.value()
        if target != self._refl_target:
            self.refl_search.blockSignals(True)
            self.refl_search.clear()
            self.refl_search.blockSignals(False)
        self._refl_target = target
        self._refl_tags, self._refl_png = {}, {}
        self._refl_build(rows)
        bar.setValue(value)
        QTimer.singleShot(0, lambda: bar.setValue(value))

    def _refl_clear(self):
        while self.refl_rows.count():
            w = self.refl_rows.takeAt(0).widget()
            if w is not None:
                w.setParent(None)
                w.deleteLater()
        self._refl_groups = []

    @staticmethod
    def _refl_marker(r):
        return "  (rebuild needed)" if bool(r.get("built")) != bool(r["effective"]) else ""

    def _refl_text(self, r):
        return f"{r['label']}  ({r['kind']})" + self._refl_source_tag(r) + self._refl_marker(r)

    def _refl_child_text(self, r):
        idx = reflection_material_index(r)
        where = f"material {idx}" if idx is not None else "/".join(reflection_shader_path(r["key"]).split("\\")[-2:])
        return f"{r['kind']}  {where}" + self._refl_source_tag(r) + self._refl_marker(r)

    def _refl_build(self, rows):
        self._refl_clear()
        by_name = {}
        for r in rows:
            by_name.setdefault(reflection_base_name(r["label"]).lower(), []).append(r)
        for lower in sorted(by_name):
            members = sorted(by_name[lower], key=lambda r: (reflection_material_index(r) is None, reflection_material_index(r) or 0,
                                                            r["label"], r["key"]))
            name = reflection_base_name(members[0]["label"])
            host = QWidget()
            hl = QVBoxLayout(host)
            hl.setContentsMargins(0, 0, 0, 0)
            hl.setSpacing(0)
            g = dict(name=name, rows=members, host=host, open=False, fopen=True, arrow=None, box=None, children={}, master=None,
                     key=reflection_name_key(reflection_shader_path(members[0]["key"])), button=None, menu=None)
            self._refl_make_all_maps(g)
            host.setContextMenuPolicy(Qt.CustomContextMenu)
            host.customContextMenuRequested.connect(lambda pos, gg=g: self._refl_context_menu(gg, pos))
            if len(members) == 1:
                cb = HoverCheck(self._refl_text(members[0]), lambda rs=members, n=name: self.reflection_tooltip(rs, n))
                cb.toggled.connect(lambda on, k=members[0]["key"]: self.reflectionToggled.emit(k, bool(on)))
                head = QHBoxLayout()
                head.setContentsMargins(0, 0, 0, 0)
                head.setSpacing(2)
                head.addWidget(cb, 1)
                head.addWidget(g["button"])
                hl.addLayout(head)
                g["master"] = cb
                g["children"][members[0]["key"]] = cb
            else:
                head = QHBoxLayout()
                head.setContentsMargins(0, 0, 0, 0)
                head.setSpacing(2)
                arrow = QToolButton()
                arrow.setAutoRaise(True)
                arrow.setFixedSize(18, 18)
                arrow.setToolTip("Show or hide the materials of this name.")
                arrow.clicked.connect(lambda _=False, gg=g: self._refl_toggle_open(gg))
                master = MasterCheck(f"{name}  ({len(members)})", lambda rs=members, n=name: self.reflection_tooltip(rs, n))
                master.clicked.connect(lambda _=False, gg=g: self._refl_master_clicked(gg))
                head.addWidget(arrow)
                head.addWidget(master, 1)
                head.addWidget(g["button"])
                hl.addLayout(head)
                box = QWidget()
                bl = QVBoxLayout(box)
                bl.setContentsMargins(22, 0, 0, 0)
                bl.setSpacing(2)
                for r in members:
                    cb = HoverCheck(self._refl_child_text(r), lambda rs=[r], n=name: self.reflection_tooltip(rs, n))
                    cb.toggled.connect(lambda on, k=r["key"]: self.reflectionToggled.emit(k, bool(on)))
                    bl.addWidget(cb)
                    g["children"][r["key"]] = cb
                hl.addWidget(box)
                g.update(arrow=arrow, box=box, master=master)
            self._refl_groups.append(g)
            self.refl_rows.addWidget(host)
        self._refl_update(rows)

    ALL_MAPS_CHOICES = ((True, "Set for all maps: reflect"), (False, "Set for all maps: do not reflect"),
                        (None, "Set for all maps: clear (follow each map's default)"))

    def _refl_make_all_maps(self, g):
        """The group's 'All maps' button and its menu (also the right-click menu): shared rule on / off / clear, rebuild all."""
        button = QToolButton()
        button.setText("All maps")
        button.setPopupMode(QToolButton.InstantPopup)
        button.setToolTip("One rule for every map: this material (by its file name) reflects or not on all maps. A choice made on one "
                          "map still wins there. Applies when each map is rebuilt.")
        menu = QMenu(button)
        menu.setToolTipsVisible(True)
        grp = QActionGroup(menu)
        grp.setExclusive(True)
        g["rule_actions"] = {}
        for value, text in self.ALL_MAPS_CHOICES:
            a = menu.addAction(text)
            a.setCheckable(True)
            grp.addAction(a)
            a.triggered.connect(lambda _=False, v=value, gg=g: self.reflectionAllMaps.emit(gg["key"], v))
            g["rule_actions"][value] = a
        menu.addSeparator()
        rebuild = menu.addAction("Rebuild all maps that use this")
        rebuild.setToolTip("Rebuild every model and map that has a material with this name, so the game files use the rules.")
        rebuild.triggered.connect(lambda _=False, gg=g: self.reflectionRebuildAll.emit(gg["key"]))
        menu.aboutToShow.connect(lambda gg=g: self._refl_menu_opening(gg))
        button.setMenu(menu)
        g.update(button=button, menu=menu, rebuild_action=rebuild)

    def _refl_menu_opening(self, g):
        ready = True if self.rebuild_all_ready is None else bool(self.rebuild_all_ready(g["key"]))
        g["rebuild_action"].setEnabled(ready)

    def _refl_context_menu(self, g, pos):
        self._refl_menu_opening(g)
        self.last_refl_menu = g["menu"]
        g["menu"].popup(g["host"].mapToGlobal(pos))

    @staticmethod
    def _refl_source_tag(r):
        src = r.get("source")
        return "  (all maps)" if src == "all_maps" else "  (this map only)" if src == "map" and r.get("all_maps") is not None else ""

    @staticmethod
    def _refl_group_tag(rows):
        if rows[0].get("all_maps") is None:
            return ""
        mine = sum(r.get("source") == "map" for r in rows)
        return "  (all maps)" if not mine else "  (this map only)" if mine == len(rows) else f"  (all maps; {mine} this map only)"

    def _refl_update(self, rows):
        """Push the rows' state into the existing widgets (none is created, moved or deleted)."""
        by_key = {r["key"]: r for r in rows}
        for g in self._refl_groups:
            g["rows"] = [by_key[r["key"]] for r in g["rows"]]
            for r in g["rows"]:
                cb = g["children"][r["key"]]
                cb.blockSignals(True)
                cb.setChecked(bool(r["effective"]))
                cb.blockSignals(False)
                cb.setText(self._refl_text(r) if g["box"] is None else self._refl_child_text(r))
            rule = g["rows"][0].get("all_maps")
            g["button"].setText("All maps" if rule is None else "All maps: on" if rule else "All maps: off")
            for value, action in g["rule_actions"].items():
                action.setChecked(value is rule)
            if g["box"] is not None:
                on = sum(bool(r["effective"]) for r in g["rows"])
                g["master"].setText(f"{g['name']}  ({len(g['rows'])})" + self._refl_group_tag(g["rows"]))
                g["master"].blockSignals(True)
                g["master"].setCheckState(Qt.Checked if on == len(g["rows"]) else Qt.Unchecked if on == 0 else Qt.PartiallyChecked)
                g["master"].blockSignals(False)
        self._refl_apply_filter()

    @staticmethod
    def _refl_matches(r, text):
        return not text or any(text in str(v).lower() for v in (r["label"], r["kind"], reflection_shader_path(r["key"])))

    def _refl_filter_changed(self, _text=None):
        for g in self._refl_groups:
            g["fopen"] = True
        self._refl_apply_filter()

    def _refl_apply_filter(self):
        text = self.refl_search.text().strip().lower()
        shown = 0
        for g in self._refl_groups:
            hits = {r["key"] for r in g["rows"] if self._refl_matches(r, text)}
            g["host"].setVisible(bool(hits))
            shown += bool(hits)
            if g["box"] is None:
                continue
            for key, cb in g["children"].items():
                cb.setVisible(key in hits)
            opened = g["fopen"] if text else g["open"]
            g["box"].setVisible(opened)
            g["arrow"].setArrowType(Qt.DownArrow if opened else Qt.RightArrow)
        self.refl_empty.setVisible(bool(self._refl_groups) and not shown)

    def _refl_toggle_open(self, g):
        key = "fopen" if self.refl_search.text().strip() else "open"
        g[key] = not g[key]
        self._refl_apply_filter()

    def _refl_master_clicked(self, g):
        want = g["master"].checkState() == Qt.Checked
        self.reflectionsChanged.emit([(r["key"], want) for r in g["rows"]])

    def reflection_keys_shown(self):
        """Keys of the rows the search currently shows (every row when it is empty)."""
        text = self.refl_search.text().strip().lower()
        return [r["key"] for g in self._refl_groups for r in g["rows"] if self._refl_matches(r, text)]

    def reflection_tooltip(self, rows, name):
        """Hover text of a material or group: its base texture (when known) plus name, kind and shader path. Built on demand."""
        paths = [reflection_shader_path(r["key"]) for r in rows]
        kinds = ", ".join(sorted({str(r["kind"]) for r in rows}))
        uri = next((u for u in (self._refl_preview(r["key"]) for r in rows) if u), None)
        shown = paths[:3] + ([f"+{len(paths) - 3} more"] if len(paths) > 3 else [])
        why = {"map": "this map's choice", "all_maps": "the rule for all maps", "default": "the default"}
        decided = sorted({why[r["source"]] for r in rows if r.get("source") in why})
        lines = ([name, f"kind: {kinds}"] + ([f"{len(rows)} materials"] if len(rows) > 1 else [])
                 + ([f"decided by: {', '.join(decided)}"] if decided else []) + shown)
        if uri is None:
            return "\n".join(lines)
        lines = [f"<b>{html.escape(lines[0])}</b>"] + [html.escape(t) for t in lines[1:]]
        return f'<div><img src="{uri}"></div>' + "<br>".join(lines)

    def _refl_preview(self, row_key):
        """data: URI of the row's base texture, cached by bitmap tag; None when unknown (never raises)."""
        try:
            if self.bitmap_for is None or self.texture_for is None:
                return None
            if row_key not in self._refl_tags:
                self._refl_tags[row_key] = self.bitmap_for(row_key)
            tag = self._refl_tags[row_key]
            if tag is None:
                return None
            if tag not in self._refl_png:
                img = self.texture_for(tag)
                self._refl_png[tag] = None if img is None else preview_png_uri(img)
            return self._refl_png[tag]
        except Exception:   # noqa: BLE001 - a missing texture must not break hovering
            return None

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
        self.hint.setVisible(f.count == 0)
        self._clear_form()
        for label, value in [*f.info, *f.extras]:
            lab = make_label(f"{self._value_text(value)}")
            if value is S.MIXED:
                lab.setStyleSheet(f"color:{C['warn']}; font-style:italic;")
            lab.setWordWrap(True)
            lab.setTextInteractionFlags(Qt.TextSelectableByMouse)
            key = make_label(label, "dim")
            help_text = INFO_HELP.get(label, "Read only: what the level or mission data says.")
            key.setToolTip(help_text)
            lab.setToolTip(help_text)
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
                self.shown.setText("The game draws them: some as 3D models, some as flat pictures")
            else:
                self.shown.setText(f"The game draws it as: {'a flat picture (card)' if shown == 'card' else 'a 3D model'}")
            reasons = [c[3] for c in f.representation.choices if not c[2] and c[3]]
            self.rep_note.setText(" ".join(dict.fromkeys(reasons)) if reasons else "")
            if value is S.MIXED:
                self.rep_note.setText(("The selection disagrees: pick one to apply it to all. " + self.rep_note.text()).strip())
        self.rep_note.setVisible(bool(self.rep_note.text()) and has_rep)
        # detail
        has_lod = f.lod.visible
        self.lod_title.setVisible(has_lod)
        self.lod.setVisible(has_lod)
        note = ""
        if has_lod:
            value = f.lod.value
            self.lod.set_state(None if value is S.MIXED else {None: "auto", "high": "high", "low": "low"}[value], f.lod.choices)
            self.lod.set_tiers(f.lod_tiers)
            self.lod.setEnabled(f.lod.enabled)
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
                                      ("Using the level's own variant." if not on else "Your choice for the selected people."))
        # in the game: remove / put back, visible up to
        self.dc_box.setVisible(f.cull.visible or f.enabled.visible or f.hidden.visible or f.nodraw.visible or f.offset.visible or f.hero.visible or f.lights.visible or f.lightmask.visible)
        self.offset_box.setVisible(f.offset.visible)
        self.fx_box.setVisible(f.halo.visible)
        if f.halo.visible:
            halo = f.halo.value   # a dict (has a glow), None (no glow), or S.MIXED
            mixed = halo is S.MIXED
            has_glow = isinstance(halo, dict)
            self.glow_on.setChecked(has_glow)
            self.glow_box.setEnabled(has_glow)
            if has_glow:
                for field_name, spin in self.glow_spins.items():
                    spin.setValue(halo[field_name])
                self.glow_top.setChecked(bool(halo["top"]))
            self.glow_copy.setEnabled(not mixed)
            self.glow_paste.setEnabled(f.halo.enabled)
            self.glow_note.setText(f.halo.reason)
            self.glow_note.setVisible(bool(f.halo.reason))
        self.enabled.setVisible(f.enabled.visible)
        self.cine_hidden.setVisible(f.hidden.visible)
        self.draw_off.setVisible(f.nodraw.visible)
        for w in (self.hero_title, self.hero, self.hero_note):
            w.setVisible(f.hero.visible)
        if f.hero.visible:
            v = f.hero.value
            self.hero.setCurrentIndex(-1 if v is S.MIXED else self.hero.findData({None: "auto", "on": "on", "off": "off"}[v]))
            self.hero.setEnabled(f.hero.enabled)
            self.hero_note.setText(f.hero.reason)
        for w in (self.lights_title, self.lights, self.lights_note):
            w.setVisible(f.lights.visible)
        if f.lights.visible:
            v = f.lights.value
            self.lights.setCurrentIndex(-1 if v is S.MIXED else self.lights.findData({None: "auto", "off": "off"}[v]))
            self.lights.setEnabled(f.lights.enabled)
            self.lights_note.setText(f.lights.reason)
        for w in (self.lightmask_title, self.lightmask_note, *self.lightmask_boxes.values()):
            w.setVisible(f.lightmask.visible)
        if f.lightmask.visible:
            for cls, box in self.lightmask_boxes.items():
                v = f.lightmask.value[cls]
                box.setTristate(v is S.MIXED)
                box.setCheckState(Qt.PartiallyChecked if v is S.MIXED else (Qt.Checked if v else Qt.Unchecked))
                box.setEnabled(f.lightmask.enabled)
            self.lightmask_note.setText(f.lightmask.reason)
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
                notes.append("Some selected things are removed from the game; tick or untick to apply to all.")
            elif v is False:
                notes.append("Removed from the game: the build leaves it out. Tick 'In the game' (or Edit > Put back) to bring it back.")
        if f.nodraw.visible:
            v = f.nodraw.value
            self.draw_off.setTristate(v is S.MIXED)
            self.draw_off.setCheckState(Qt.PartiallyChecked if v is S.MIXED else (Qt.Checked if v else Qt.Unchecked))
            self.draw_off.setEnabled(f.nodraw.enabled)
            if v is S.MIXED:
                notes.append("Some selected things are not drawn; tick or untick to apply to all.")
            elif v is True:
                notes.append(f.nodraw.reason)
        if f.hidden.visible:
            v = f.hidden.value
            self.cine_hidden.setTristate(v is S.MIXED)
            self.cine_hidden.setCheckState(Qt.PartiallyChecked if v is S.MIXED else (Qt.Checked if v else Qt.Unchecked))
            self.cine_hidden.setEnabled(f.hidden.enabled)
            if v is S.MIXED:
                notes.append("Some selected things are hidden in cutscenes; tick or untick to apply to all.")
            elif v is True or not f.hidden.enabled:
                notes.append(f.hidden.reason)
        if f.cull.visible:
            v = f.cull.value
            mixed = v is S.MIXED
            on = v is not None and not mixed
            self.cull_override.setChecked(on)
            self.cull_override.setEnabled(f.cull.enabled)
            self.cull.setEnabled(on and f.cull.enabled)
            self.cull.setValue(S.wu_to_m(float(v) if on else S.DEFAULT_REACH_MODEL))
            if mixed:
                notes.append("The selected things have different distances; set one to apply it to all.")
            if f.cull.reason:
                notes.append(f.cull.reason)
        if f.offset.visible:
            axes = f.offset.value if isinstance(f.offset.value, list) else [0.0, 0.0, 0.0, 0]
            for spin, v in zip(self.offset_spins.values(), axes):
                spin.setEnabled(f.offset.enabled)
                spin.setValue(spin.minimum() if v is S.MIXED else float(v))
            self.offset_reset.setEnabled(f.offset.enabled)
            if f.offset.reason:
                notes.append(f.offset.reason)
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
            self.cards_lay.addWidget(row)
            rows_height += row.sizeHint().height() + self.cards_lay.spacing()
        if len(f.cards) > 40:
            self.cards_lay.addWidget(make_label(f"... and {len(f.cards) - 40} more models", "dim"))
            rows_height += 24
        self.cards_scroll.setFixedHeight(max(0, min(rows_height, self.CARDS_MAX_HEIGHT)))      # the card list scrolls inside the footer
        self.footer.setVisible(bool(f.cards))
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


class NumberItem(QTreeWidgetItem):
    """A tree row that sorts its columns by number (`numbers[column]`) where it has one, by text otherwise."""

    def __init__(self, cells):
        super().__init__(cells)
        self.numbers = {}
        self.arrive = 0.0

    def __lt__(self, other):
        column = self.treeWidget().sortColumn() if self.treeWidget() is not None else 0
        a, b = self.numbers.get(column), getattr(other, "numbers", {}).get(column)
        return a < b if a is not None and b is not None else self.text(column) < other.text(column)


class IssuesPanel(QTabWidget):
    """Bottom dock: validator issues (click selects the offenders), the per-scene/BSP card VRAM budget, and the per-keyframe view cost of a cutscene (Cameras, #319)."""
    keysActivated = Signal(list)
    cameraKeyActivated = Signal(float)    # the tick a camera keyframe arrives at: the window moves the timeline there and looks through the shot camera
    cameraAction = Signal(str, dict)      # apply | view | insert | delete | reset | reset_scene | lead: the Cameras form's buttons (the window does them through the state)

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
        cpage = QWidget()
        cl = QVBoxLayout(cpage)
        cl.setContentsMargins(8, 8, 8, 8)
        self.camera_note = make_label("Pick a cutscene to see what each camera keyframe costs.", "dim", wrap=True)
        cl.addWidget(self.camera_note)
        self.camera_tree = QTreeWidget()
        self.camera_tree.setHeaderLabels(["Tick", "BSP", "Move", "Tris", "World", "Models", "Verts", "Chunks", "Lights", "Low", "~ms", "Against 6,000 triangles", "Start tris / verts", "End tris / verts", "Change"])
        self.camera_tree.setRootIsDecorated(False)
        self.camera_tree.setAlternatingRowColors(True)
        self.camera_tree.setUniformRowHeights(True)
        self.camera_tree.setSortingEnabled(True)
        self.camera_tree.setItemDelegateForColumn(11, BarDelegate(self.camera_tree))
        self.camera_tree.header().setStretchLastSection(True)
        self.camera_tree.itemClicked.connect(self._camera_clicked)
        self.camera_tree.itemActivated.connect(self._camera_clicked)
        cl.addWidget(self.camera_tree, 3)
        # the editing form of the selected key (#319 B): numbers in wu, degrees and ticks, one Apply
        form = QWidget()
        fl = QtWidgets.QGridLayout(form)
        fl.setContentsMargins(0, 4, 0, 0)
        fl.setHorizontalSpacing(6)
        self.camera_fields = {}
        spec = (("x", "X wu", -100000.0, 100000.0, 2, 0.1), ("y", "Y wu", -100000.0, 100000.0, 2, 0.1), ("z", "Z wu", -100000.0, 100000.0, 2, 0.1),
                ("yaw", "Yaw", -720.0, 720.0, 2, 1.0), ("pitch", "Pitch", -720.0, 720.0, 2, 1.0), ("roll", "Roll", -720.0, 720.0, 2, 1.0),
                ("fov", "FOV", 11.5, 160.0, 1, 1.0), ("duration", "Move ticks", 0.0, 3600.0, 1, 5.0))
        for col, (name, title, lo, hi, digits, step) in enumerate(spec):
            fl.addWidget(make_label(title, "dim"), 0, col)
            box = ScrubDoubleSpinBox()
            box.setRange(lo, hi)
            box.setDecimals(digits)
            box.setSingleStep(step)
            box.setKeyboardTracking(False)
            box.setToolTip({"duration": "0 = a cut; more = the camera moves to this key over that many ticks (30 a second)", "fov": "The camera point's field of view in degrees (the game draws "
                            "2 atan(0.85 tan(fov / 2)) across the 4:3 picture)"}.get(name, "Degrees (OpenCE yaw / pitch / roll) or world units"))
            self.camera_fields[name] = box
            fl.addWidget(box, 1, col)
        fl.addWidget(make_label("Tick", "dim"), 0, len(spec))
        self.camera_tick = ScrubSpinBox()
        self.camera_tick.setRange(0, 65535)
        self.camera_tick.setKeyboardTracking(False)
        fl.addWidget(self.camera_tick, 1, len(spec))
        cl.addWidget(form)
        buttons = QHBoxLayout()
        self.camera_buttons = {}
        for name, text, tip in (("apply", "Apply values", "Change the selected key to the numbers above"),
                                ("view", "Set from this view", "Take the editor camera as this key's eye, angles and field of view (move the view first)"),
                                ("start", "Start frame", "Put the playhead on this key's first frame and look through the shot camera there (a move starts from the previous pose)"),
                                ("end", "End frame", "Put the playhead where this key arrives and look through the key itself"),
                                ("insert", "Insert here", "Add a new key at the timeline's tick from the editor camera (a new cut waits for Lead)"),
                                ("delete", "Delete", "Leave this key out of the game (press again to bring it back)"),
                                ("reset", "Reset", "Back to the original key"), ("reset_scene", "Reset scene", "Back to the original cameras of the whole cutscene")):
            b = QPushButton(text)
            b.setToolTip(tip)
            b.clicked.connect(lambda _=False, n=name: self.cameraAction.emit(n, {}))
            self.camera_buttons[name] = b
            buttons.addWidget(b)
        self.camera_lead = QCheckBox("Lead has approved this change")
        self.camera_lead.setToolTip("A change that moves the look point or the cut points, or is in a camera-critical scene, is NOT baked until Lead clears it")
        self.camera_lead.toggled.connect(lambda on: self.cameraAction.emit("lead", {"on": bool(on)}) if not self._camera_filling else None)
        buttons.addWidget(self.camera_lead)
        buttons.addStretch(1)
        cl.addLayout(buttons)
        self.camera_status = make_label("", "dim", wrap=True)
        cl.addWidget(self.camera_status)
        self._camera_filling = False
        self._camera_items = []
        self.addTab(cpage, "Cameras")

    # -- cameras
    def cameras_visible(self):
        return self.currentWidget() is self.camera_tree.parentWidget()

    def set_camera_keys(self, items, scene_name=None, originals_known=True, selected=None):
        """items: [{view: camera_edit.KeyView, stats: viewstats.ViewStats | None}] in tick order. One line per key at the pose the shot arrives at; numbers are counted from the data
        (ESTIMATE). `selected` = (index, row id) of the key to keep selected."""
        t = self.camera_tree
        t.setSortingEnabled(False)
        t.clear()
        self._camera_items = list(items)
        if not items:
            self.camera_note.setText("No camera keyframes here: pick a cutscene scene." if not scene_name else f"{scene_name}: no camera keyframes.")
            t.setSortingEnabled(True)
            self._camera_select(None)
            return
        live = [i for i in items if i["stats"] is not None]
        heaviest = max(live, key=lambda i: i["stats"].tris) if live else None
        waiting = sum(1 for i in items if i["view"].waiting)
        self.camera_note.setText(f"{scene_name}: {len(items)} camera keys. Numbers are the view at the pose each shot arrives at, counted from the data: an ESTIMATE (frustum only, so indoors it reads high). "
                                 + (f"The dearest is tick {heaviest['view'].tick} with {heaviest['stats'].tris:,} triangles. " if heaviest else "")
                                 + ("" if originals_known else "The originals are not known until the next bake: edits stack on the last build's cameras. ")
                                 + (f"{waiting} change(s) wait for Lead and are not baked. " if waiting else "") + "Click a key to look through it and edit it.")
        pick = None
        for it_ in items:
            v, s = it_["view"], it_["stats"]
            change = ("NEW" if v.new else "deleted" if v.deleted else ("changed: " + ", ".join(v.changed)) if v.changed else "relative (not editable)" if v.relative else "")
            if v.waiting:
                change += "  WAITING FOR LEAD"
            cells = [f"{v.tick}", f"{v.bsp}", "cut" if v.is_cut else f"{v.duration:.0f} t"] + (["-"] * 8 if s is None else
                     [f"{s.tris:,}", f"{s.world_tris:,}", f"{s.models + s.cards}", f"{s.verts:,}", f"{s.chunks}/{s.chunks_total}", "-" if s.lights is None else str(s.lights), f"{s.chars_low}/{s.chars}", f"{s.ms[1]:.0f}"]) + ["", VS.cell(it_.get("start")), VS.cell(s), change]
            row = NumberItem(cells)
            row.arrive = float(v.arrive)
            row.view = v
            for col, num in ((0, v.tick), (1, v.bsp)) + (() if s is None else ((3, s.tris), (4, s.world_tris), (5, s.models + s.cards), (6, s.verts), (7, s.chunks), (9, s.chars_low), (10, s.ms[1]), (11, s.tris))):
                row.numbers[col] = float(num)
            if s is not None:
                fraction = s.tris / float(VS.BUDGET_TRIS)
                row.setData(11, Qt.UserRole, (fraction, 1.0, "over" if fraction > 1.0 else "tight" if fraction > 0.75 else "ok"))
            color = QColor(150, 150, 150) if v.deleted else QColor(255, 140, 110) if (s is not None and s.heavy) else None
            if color is not None:
                for col in range(11):
                    row.setForeground(col, QBrush(color))
            if v.changed or v.new or v.deleted:
                font = row.font(14)
                font.setBold(True)
                row.setFont(14, font)
            t.addTopLevelItem(row)
            if selected is not None and (v.index, (v.row or {}).get("id")) == selected:
                pick = row
        t.setSortingEnabled(True)
        t.sortByColumn(3, Qt.DescendingOrder)
        if pick is not None:
            t.setCurrentItem(pick)
        self._camera_select(pick)

    def _camera_select(self, item):
        """Fill the form from the selected row (or disable it)."""
        view = getattr(item, "view", None)
        self._camera_filling = True
        editable = view is not None and not view.relative
        for name in ("apply", "view", "delete", "reset", "start", "end"):
            self.camera_buttons[name].setEnabled(editable)
        if view is None:
            self.camera_status.setText("")
            self.camera_lead.setChecked(False)
            self.camera_lead.setEnabled(False)
            self._camera_filling = False
            return
        for name, box in self.camera_fields.items():
            box.setValue(view.eye[("x", "y", "z").index(name)] if name in ("x", "y", "z") else getattr(view, name))
        self.camera_tick.setValue(int(view.tick))
        self.camera_buttons["delete"].setText("Restore" if view.deleted else "Delete")
        self.camera_buttons["reset"].setEnabled(bool(view.changed or view.deleted) and not view.new)
        self.camera_lead.setEnabled(bool(view.needs_lead))
        self.camera_lead.setChecked(bool(view.lead_ok))
        self.camera_status.setText(("Relative camera (it follows a focus object): not editable yet. " if view.relative else "")
                                   + ("Waiting for Lead: this change is not baked until Lead clears it. " if view.waiting else "")
                                   + ("Original: tick %d, eye (%.2f, %.2f, %.2f), yaw %.1f, pitch %.1f, fov %.1f." % (view.source["tick"], *view.source["eye"], view.source["yaw"], view.source["pitch"],
                                                                                                                      view.source["fov"]) if view.source else "A new key."))
        self._camera_filling = False

    def camera_form_fields(self):
        """The fields as typed: eye, yaw / pitch / roll, fov, duration, tick."""
        f = self.camera_fields
        return {"eye": [f["x"].value(), f["y"].value(), f["z"].value()], "yaw": f["yaw"].value(), "pitch": f["pitch"].value(), "roll": f["roll"].value(), "fov": f["fov"].value(),
                "duration": f["duration"].value(), "tick": self.camera_tick.value()}

    def selected_camera_view(self):
        item = self.camera_tree.currentItem()
        return getattr(item, "view", None)

    def set_camera_note(self, text):
        self.camera_status.setText(text)

    def _camera_clicked(self, item, _column=0):
        self.camera_tree.setCurrentItem(item)          # the window reads the key from the current item (selected_camera_view)
        self._camera_select(item)
        self.cameraKeyActivated.emit(float(getattr(item, "arrive", 0.0)))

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
        self.spin = ScrubSpinBox()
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
    ("Right click (no drag)", "Menu for the thing under the cursor: remove from game, put back, show as, detail..."),
    ("Delete", "Remove the selection from the game (Ctrl+Z or Edit > Put back brings it back)"),
    ("H", "Hide the selection in cutscenes, or show it again (it still exists; cutscene props are clickable for this)"),
    ("Ctrl + S", "Save (the next game build uses it)"),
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
    ("Ctrl+Z / Ctrl+Y", "Undo / redo any change (show as, detail, model, variant, distance, remove / put back, hide)"),
    ("Ctrl + Shift + D", "Show as: Automatic (forget the show-as choice)"),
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
    """'N models have no card': Keep as Model / Cancel."""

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
                                 "Keep these as Model and convert only the rest.", "dim", wrap=True))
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
        self.keep = QPushButton("Keep as Model")
        self.keep.setProperty("primary", True)
        cancel = QPushButton("Cancel")
        for b, c in ((self.keep, "keep"), (cancel, "cancel")):
            b.clicked.connect(lambda _=False, c=c: self._pick(c))
            row.addWidget(b)
        lay.addLayout(row)
        self.keep.setDefault(True)

    def _pick(self, choice):
        self.choice = choice
        self.accept()


class GettingStartedPanel(QFrame):
    """A dismissable strip above the viewport on the first run (and from Help > Getting started): the four steps."""
    dismissed = Signal()
    STEPS = ("Click a thing in the 3D view, or in the list on the right.",
             "Change it on the right: Show as, Detail, In the game. Hover any field for help.",
             "Press Delete to remove it from the game (Ctrl+Z brings it back). Right click opens a menu.",
             "Press Save (Ctrl+S): the next game build uses your changes.")

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("gettingStarted")
        self.setStyleSheet(f"QFrame#gettingStarted {{ background:{C['panel2']}; border-bottom:1px solid {C['border']}; }}")
        lay = QHBoxLayout(self)
        lay.setContentsMargins(14, 10, 14, 10)
        body = QVBoxLayout()
        title = make_label("Getting started", "title")
        body.addWidget(title)
        for i, text in enumerate(self.STEPS, 1):
            body.addWidget(make_label(f"{i}.  {text}", wrap=True))
        lay.addLayout(body, 1)
        self.close_button = QPushButton("Got it")
        self.close_button.setProperty("primary", True)
        self.close_button.setToolTip("Hide this. Help > Getting started shows it again.")
        self.close_button.clicked.connect(self.dismissed)
        lay.addWidget(self.close_button, 0, Qt.AlignTop)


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
        lay.addWidget(make_label("Saved versions never change. Load copies one into your work; 'Use for the game build' makes "
                                 "the next game build use it (Save does both for your current work).", "dim", wrap=True))
        self.list = QListWidget()
        self.list.itemDoubleClicked.connect(lambda _: self._emit_load())
        lay.addWidget(self.list, 1)
        self.detail = make_label("", "dim", wrap=True)
        lay.addWidget(self.detail)
        row = QHBoxLayout()
        self.b_load = QPushButton(icon("load"), " Load into working copy")
        self.b_pin = QPushButton(icon("pin", "#ffffff"), " Use for the game build")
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
            tags = [t for t, on in (("the game build uses it", v.pinned), ("your work", v.working), ("OUT OF DATE", v.stale)) if on]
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
        self.donor = NoWheelComboBox()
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


class CommandDialog(QDialog):
    """Runs one command (QProcess) with its output shown; stays open on failure so the output can be read."""

    def __init__(self, title, argv, cwd, parent=None):
        super().__init__(parent)
        self.result = (False, "Cancelled")
        self.setWindowTitle(title)
        self.resize(760, 420)
        lay = QVBoxLayout(self)
        self.step = make_label(title + "...", "dim")
        lay.addWidget(self.step)
        self.log = QPlainTextEdit()
        self.log.setProperty("role", "log")
        self.log.setReadOnly(True)
        lay.addWidget(self.log, 1)
        self.button = QPushButton("Cancel")
        self.button.clicked.connect(self._button)
        lay.addWidget(self.button)
        self._done = False
        self.proc = QtCore.QProcess(self)
        self.proc.setWorkingDirectory(str(cwd))
        self.proc.setProcessChannelMode(QtCore.QProcess.MergedChannels)
        self.proc.readyReadStandardOutput.connect(lambda: self.log.appendPlainText(
            bytes(self.proc.readAllStandardOutput()).decode("utf-8", "replace").rstrip()))
        self.proc.finished.connect(self._finished)
        self.proc.errorOccurred.connect(lambda e: self._finished(-1, None) if e == QtCore.QProcess.FailedToStart else None)
        QTimer.singleShot(0, lambda: self.proc.start(str(argv[0]), [str(a) for a in argv[1:]]))

    def _button(self):
        if self._done:
            self.accept()
        else:
            self.proc.kill()

    def _finished(self, code, _status):
        if self._done:
            return
        self._done = True
        text = self.log.toPlainText()
        ok = code == 0
        self.result = (ok, text if ok else (text or "The command could not start") + f"\n(exit code {code})")
        self.button.setText("Close")
        self.step.setText("Done" if ok else "Failed")
        if ok:
            QTimer.singleShot(400, self.accept)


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

    def popup(self, parent, menu, pos):
        """Show a context menu at a global position (blocks until it closes)."""
        if pos is not None:
            menu.exec(pos)

    def choose(self, parent, title, text, options) -> str:
        """A question with several buttons, options = ((key, label), ...); the key of the pressed one ('cancel' on Esc)."""
        box = QMessageBox(QMessageBox.Question, title, text, QMessageBox.NoButton, parent)
        buttons = {}
        for key, label in options:
            role = QMessageBox.RejectRole if key == "cancel" else QMessageBox.DestructiveRole if key == "discard" \
                else QMessageBox.AcceptRole
            buttons[box.addButton(label, role)] = key
        box.exec()
        return buttons.get(box.clickedButton(), "cancel")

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

    def run_command(self, parent, title, argv, cwd) -> tuple:
        """Run a converter command with a live log; (ok, output)."""
        dlg = CommandDialog(title, argv, cwd, parent)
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
                 force_fallback=False, workspace=None):
        super().__init__()
        self.setWindowTitle(APP_NAME)
        self.setMinimumSize(1100, 700)
        self.resize(1680, 980)
        self.ui = dialogs or DialogProvider()
        self.settings = settings or QSettings(SETTINGS_ORG, SETTINGS_APP)
        self.project_dir = project_dir
        self.workspace = workspace
        self._project_map = None         # the map project_dir belongs to; other maps use their own profile folder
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
        self._pilot_key = None            # (key index, insert row id, tick) of the Cameras-list key the Pilot camera looks through (#324)
        self._status_cache = ""
        self._wanted_map = None
        self._base_tips = {}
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
        self.getting_started = GettingStartedPanel()
        self.getting_started.setVisible(False)
        self.getting_started.dismissed.connect(self._dismiss_getting_started)
        v.addWidget(self.getting_started)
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
                          ("boxToolChanged", self._box_tool_changed), ("contextMenuRequested", self._viewport_menu), ("moveSkullRequested", self._move_skull_signal),
                          ("hoverChanged", self._viewport_hover)):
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
        d.enabledChanged.connect(self.slot_arg(self._enabled_chosen))
        d.offsetChanged.connect(self.slot_arg(lambda axis, v: self._report(self._set_offset(axis, v))))
        d.skullFieldChanged.connect(self.slot_arg(self.set_skull_field))
        d.mpStartFieldChanged.connect(self.slot_arg(self.set_mp_start_field))
        d.mpStartAction.connect(self.slot_arg(self.mp_start_action))
        d.haloChanged.connect(self.slot_arg(lambda field, v: self._report(self._set_halo(field, v))))
        d.haloCopyRequested.connect(self.slot_arg(lambda: self._copy_halo()))
        d.haloPasteRequested.connect(self.slot_arg(lambda: self._report(self.state.paste_halo(self.state.selection))))
        d.heroChanged.connect(self.slot_arg(lambda hero: self._report(self.state.set_hero(self.state.selection, hero))))
        d.lightsChanged.connect(self.slot_arg(lambda lights: self._report(self.state.set_dynamic_lights(self.state.selection, lights))))
        d.lightMaskChanged.connect(self.slot_arg(lambda ticked: self._report(self.state.set_light_mask(self.state.selection, ticked))))
        d.hiddenChanged.connect(self.slot_arg(lambda on: self._report(self.state.set_cutscene_hidden(self.state.selection, on))))
        d.drawOffChanged.connect(self.slot_arg(lambda on: self._report(self.state.set_draw_off(self.state.selection, on))))
        d.showAllModelsChanged.connect(self.slot_arg(self._set_show_all_models))
        d.reflectionToggled.connect(self.slot_arg(self._reflection_toggled))
        d.reflectionsChanged.connect(self.slot_arg(self._reflections_changed))
        d.bitmap_for = self._reflection_bitmap
        d.texture_for = lambda tag: self.catalog.texture(tag, source="pak")
        d.reflectionsBulk.connect(self.slot_arg(self._reflections_bulk))
        d.reflectionsApply.connect(self.slot_arg(lambda: self.apply_reflections()))
        d.reflectionAllMaps.connect(self.slot_arg(self._reflection_all_maps))
        d.reflectionRebuildAll.connect(self.slot_arg(self.rebuild_all_reflections))
        d.rebuild_all_ready = lambda name: bool(self._rebuild_all_plan(name)[0])
        self.issues.keysActivated.connect(self.slot_arg(self._select_keys_and_focus))
        self.issues.cameraKeyActivated.connect(self.slot_arg(self._look_at_camera_key))
        self.issues.currentChanged.connect(lambda _i: self._refresh_cameras())
        self.issues.cameraAction.connect(self.slot_arg(self._camera_action))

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
        self.a_save = A("Save", self.save, "Ctrl+S", "save",
                        "Save your changes and make them the ones the next game build uses (one click, no questions)")
        self.a_save_named = A("Save as named version...", self.save_version, None, "save",
                              "Save under a name you choose; the next game build uses it too")
        self.a_versions = A("Versions...", self.show_versions, "Ctrl+O", "load", "Load a saved version, or pick which one the game build uses")
        self.a_recommended = A("Recommended Settings", self.load_recommended, None, "load",
                               "Load the recommended settings for this map into the working copy (a named version in this list; Ctrl+Z goes back, the build pin stays)")
        self.a_recommended_new = A("New profiles start from Recommended Settings", self.set_recommended_new, None, None,
                                   "On: a map you open for the first time starts from the recommended settings. Off: it starts from the source defaults.",
                                   checkable=True, checked=self._recommended_new())
        self.a_defaults = A("Reset to source defaults...", self.reset_defaults, None, "reset",
                            "Forget every change and go back to the level as it comes (asks first; Ctrl+Z undoes it). Saved versions are untouched.")
        self.a_pin = A("Use this version for the game build", self.pin_working, None, "pin",
                       "Make the next game build use the version you work on (Save does this for you)")
        self.a_remove = A("Remove from game", self.remove_selection, "Delete", "x",
                          "Leave the selection out of the game (Delete). Ctrl+Z or Put back brings it back.", color=C["error"])
        self.a_restore = A("Put back", self.restore_selection, None, "reset", "Bring removed things back into the game")
        self.a_skull = A("Edit skull place...", self.edit_skull, None, "dot",
                         "Type the position and BSP of the selected skull place; the pickup moves in the game after the next build (skull_places.json and src/skull_places.h are rewritten)")
        self.a_hide = A("Hide in cutscene", self.toggle_hidden_selection, "H", "eye",
                        "Cutscenes do not draw the selection (H again shows it). It still exists; the game still draws level objects.")
        self.a_reload = A("Reload assets", self.reload_assets, "F5", "reset", "Re-read assets_build (after a rebuild or a bake)")
        self.a_export_actor = A("Export actor...", self.export_actor, None, None,
                                "Save the selected actor's model, textures and settings as a .dcactor package (edit it in Blender, import it back)")
        self.a_import_actor = A("Import actor...", self.import_actor, None, None,
                                "Add a .dcactor package to the project's library; every map, scene and saved version can use it")
        self.a_export_map = A("Export map as OBJ...", self.export_bsp_obj, None, None,
                              "Write the current level's BSP as an OBJ (export/3d/level/<name>/) to edit in Blender")
        self.a_export_textures = A("Export all textures...", self.export_all_textures, None, None,
                                   "Write every texture of this map as a PNG (export/3d/textures/) to edit and import back")
        self.a_quit = A("Quit", self.close, "Ctrl+Q")
        self.a_undo = A("Undo", self.undo, "Ctrl+Z", "undo")
        self.a_redo = A("Redo", self.redo, "Ctrl+Y", "redo")
        self.a_redo2 = A("Redo", self.redo, "Ctrl+Shift+Z")
        self.addAction(self.a_redo2)
        self.a_select_all = A("Select all", self.select_all, "Ctrl+A")
        self.a_select_none = A("Select none", self.select_none, "Ctrl+Shift+A")
        self.a_card = A("Show as flat picture (card)", self.convert_selection_to_card, "Ctrl+Shift+C", "card",
                        "Draw the selection as flat pictures (cards): cheap, flat up close", color=C["card"])
        self.a_model = A("Show as 3D model", self.convert_selection_to_model, "Ctrl+Shift+M", "model",
                         "Draw the selection as real 3D models", color=C["model"])
        self.a_default = A("Show as Automatic", self.convert_selection_to_default, "Ctrl+Shift+D", "default",
                           "Forget the show-as choice: the game decides (it draws the 3D model)")
        self.a_getting_started = A("Getting started", self.show_getting_started, None, "help", "The four steps of the editor")
        self.detail_group = QActionGroup(self)
        self.detail_actions = {}
        for mode, text in (("auto", "Automatic (the game's rules)"), ("chosen", "As chosen per thing"), ("high", "Always high"), ("low", "Always low")):
            a = QAction(text, self)
            a.setCheckable(True)
            a.setChecked(mode == "auto")
            a.setToolTip("Which detail level the 3D view draws: the game's own rule for characters (low past the Character LOD distance), what you chose per thing, "
                         "or every model at one level (only a preview: it changes nothing in the game)")
            a.triggered.connect(lambda _=False, m=mode: self._run(self._set_detail_preview, m))
            self.detail_group.addAction(a)
            self.detail_actions[mode] = a
        self.a_char_lod = A("Character LOD distance...", self.edit_character_lod, None, None,
                            "How far a character is from the camera before the game draws its low version. One number for the whole map (default 12 wu, about 37 m)")
        self.a_char_lod_reset = A("Reset character LOD distance", self.reset_character_lod, None, None, "Back to the game's 12 wu")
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
                  self.a_save, self.a_versions, self.a_pin, self.a_reload, self.a_card, self.a_model, self.a_default, self.a_controls,
                  self.a_remove):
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
        self.a_view_cost = A("View cost (triangles, vertices)", self._toggle_view_cost, None, None, checkable=True)
        self.a_view_cost.setToolTip("A small readout in the viewport corner: how many triangles and vertices the view puts on screen, world and models, and an estimate in ms. "
                                    "Counted from the data, not measured: it cannot mirror the game's portal culling, so indoors it is the upper side.")
        self.a_view_cost.blockSignals(True)
        self.a_view_cost.setChecked(True)
        self.a_view_cost.blockSignals(False)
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
        for a in (self.a_save, self.a_save_named, self.a_versions, self.a_recommended, self.a_recommended_new, None, self.a_pin, None, self.a_export_actor, self.a_import_actor,
                  None, self.a_export_map, self.a_export_textures, "map_import",
                  None, self.a_reload, None, self.a_defaults, None, self.a_quit):
            if a == "map_import":
                self.menu_map_import = f.addMenu("Import map mesh override")
                self.menu_map_import.aboutToShow.connect(self.slot(self._fill_map_import_menu))
            else:
                f.addSeparator() if a is None else f.addAction(a)
        e = mb.addMenu("&Edit")
        for a in (self.a_undo, self.a_redo, None, self.a_remove, self.a_restore, self.a_hide, self.a_skull, None, self.a_select_all, self.a_select_none, None,
                  self.a_model, self.a_card, self.a_default):
            e.addSeparator() if a is None else e.addAction(a)
        self.menu_edit = e
        v = mb.addMenu("&View")
        for a in (self.a_focus, self.a_frame_all, None):
            v.addSeparator() if a is None else v.addAction(a)
        vm = v.addMenu("View mode")
        for a in self.view_mode_actions.values():
            vm.addAction(a)
        dm = v.addMenu("Detail preview")
        for a in self.detail_actions.values():
            dm.addAction(a)
        dm.addSeparator()
        dm.addAction(self.a_char_lod)
        dm.addAction(self.a_char_lod_reset)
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
        v.addAction(self.a_view_cost)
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
        h.addAction(self.a_getting_started)
        h.addAction(self.a_controls)

    def _build_toolbars(self):
        tb = QToolBar("Version", self)
        tb.setObjectName("tb_version")
        tb.setMovable(False)
        tb.setIconSize(QSize(18, 18))
        tb.setToolButtonStyle(Qt.ToolButtonTextBesideIcon)
        tb.addAction(self.a_save)
        self.pin_chip = Chip("", C["dim"], big=True)
        self.pin_chip.setObjectName("saveChip")
        tb.addWidget(self.pin_chip)
        tb.addSeparator()
        tb.addAction(self.a_undo)
        tb.addAction(self.a_redo)
        tb.addSeparator()
        tb.addAction(self.a_remove)
        tb.addAction(self.a_restore)
        self.addToolBar(Qt.TopToolBarArea, tb)
        self.addToolBarBreak(Qt.TopToolBarArea)
        vb = QToolBar("View", self)
        vb.setObjectName("tb_view")
        vb.setMovable(False)
        vb.setIconSize(QSize(18, 18))
        self._map_ids = []
        self.group_combo = NoWheelComboBox()
        self.group_combo.setMinimumWidth(90)
        self.group_combo.setToolTip("Which group of maps the list shows: Halo CE, Halo CE MP, Halo 2 MP or Halo 2 MP+ (the downloadable Halo 2 maps)")
        self.group_combo.activated.connect(self.slot_arg(lambda i: self._choose_group(self.group_combo.itemData(i))))
        vb.addWidget(make_label("  Group "))
        vb.addWidget(self.group_combo)
        self.map_combo = NoWheelComboBox()
        self.map_combo.setMinimumWidth(70)
        self.map_combo.setToolTip("Which map the editor shows; each map has its own scenes and saved versions. Halo 2 maps are listed as h2/<name>")
        self.map_combo.activated.connect(self.slot_arg(lambda i: self._switch_map(self.map_combo.itemData(i))))
        vb.addWidget(make_label("  Map "))
        vb.addWidget(self.map_combo)
        self.scene_combo = NoWheelComboBox()
        self.scene_combo.setMinimumWidth(220)
        self.scene_combo.setToolTip("Level placements (per BSP) or a cutscene timeline")
        self.scene_combo.activated.connect(self.slot_arg(lambda i: self._switch_scene(self.scene_combo.itemData(i))))
        vb.addWidget(make_label("  Scene "))
        vb.addWidget(self.scene_combo)
        vb.addSeparator()
        self.mode_combo = NoWheelComboBox()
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
        self.speed_level = ScrubSpinBox()
        self.speed_level.setRange(1, 8)
        self.speed_level.setValue(4)
        self.speed_level.setToolTip("Camera speed level 1..8 (also the mouse wheel while flying)")
        self.speed_scalar = ScrubDoubleSpinBox()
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
                self._remember_scene()
            for key, a in self.show_actions.items():
                s.setValue(f"show/{key}", a.isChecked())
            s.setValue("view_mode", next((m for m, a in self.view_mode_actions.items() if a.isChecked()), "lit"))
            s.setValue("light_mode", self._light_mode())
            s.setValue("full_textures", self.a_full_textures.isChecked())
            s.sync()
        except Exception as error:   # noqa: BLE001
            self.log(f"settings save failed: {error}")

    def _map_id(self):
        return getattr(self.catalog, "map_id", DEFAULT_MAP) if self.catalog is not None else DEFAULT_MAP

    def _is_a10(self):
        return getattr(getattr(self.catalog, "paths", None), "is_a10", self._map_id() == DEFAULT_MAP)

    def _remember_scene(self):
        """last_map, last_scene/<map> (a10 also keeps the older plain last_scene key) and the scene's camera."""
        s, m = self.settings, self._map_id()
        s.setValue("last_map", m)
        s.setValue(f"last_scene/{m}", self.state.scene.id)
        if m == DEFAULT_MAP:
            s.setValue("last_scene", self.state.scene.id)
        self._save_scene_camera()

    def _camera_key(self):
        m, sid = self._map_id(), self.state.scene.id
        return f"camera/{sid}" if m == DEFAULT_MAP else f"camera/{m}/{sid}"

    def _save_scene_camera(self):
        cam = self._vp("camera_state")
        if cam is None or self.state is None or self.state.scene is None:
            return
        try:
            text = json.dumps(cam, default=lambda o: o.tolist() if hasattr(o, "tolist") else list(o))
            self.settings.setValue(self._camera_key(), text)
        except (TypeError, ValueError):
            pass

    def _restore_scene_camera(self) -> bool:
        text = self.settings.value(self._camera_key())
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
        if self._run(self._confirm_close) is False:     # None (the question itself failed) still closes
            event.ignore()
            return
        self._stop_play()
        self._save_settings()
        super().closeEvent(event)

    def _confirm_close(self) -> bool:
        """Ask before closing with changes the next game build would not use. (A game build is the launcher's own window and process: closing the editor does not touch it.)"""
        return self._confirm_discard()

    def _confirm_discard(self, leave="Close without saving") -> bool:
        """Ask before leaving the working copy (close, switch map) when the next game build would not use its changes."""
        s = self.state
        if s is None or s.saved_for_build:
            return True
        choice = self.ui.choose(self, "Unsaved changes",
                                "You have changes that are not saved, so the next game build will not use them.\n\nSave them now?",
                                (("save", "Save"), ("discard", leave), ("cancel", "Cancel")))
        if choice == "cancel":
            return False
        if choice == "save":
            return self.save() is not None
        return True

    # ----------------------------------------------------------------------------------------------- open / empty
    def show_empty(self, error):
        self.empty.show_error(error or RuntimeError("No assets found."))
        self.stack.setCurrentWidget(self.empty)
        for d in (self.dock_outliner, self.dock_details, self.dock_issues):
            d.setVisible(False)
        for a in self._state_actions():
            a.setEnabled(False)
        self.scene_combo.setEnabled(False)
        self.map_combo.setEnabled(False)
        self.group_combo.setEnabled(False)

    def _state_actions(self):
        """Every action that dereferences the editor state: disabled (with its shortcut) while no assets are open."""
        return (self.a_save, self.a_save_named, self.a_versions, self.a_recommended, self.a_defaults, self.a_pin, self.a_reload, self.a_card,
                self.a_model, self.a_default, self.a_undo, self.a_redo, self.a_focus, self.a_frame_all,
                self.a_select_all, self.a_select_none, self.a_step_back, self.a_step_fwd,
                self.a_remove, self.a_restore, self.a_hide, self.a_export_map, self.a_export_textures)

    def retry_open(self):
        from .catalog import Catalog
        try:
            catalog = Catalog.open(self.workspace, map_id=self._wanted_map or DEFAULT_MAP)
        except AssetsMissing as error:
            self.empty.show_error(error)
            self.say("Still missing: run the commands shown, then check again.")
            return
        self.attach(catalog)

    def attach(self, catalog, scene=None):
        self.catalog = catalog
        map_id = self._map_id()
        if self._project_map is None:
            self._project_map = map_id
        self._shown_bsp = "unset"
        self.state = S.EditorState(catalog, project_dir=self.project_dir if map_id == self._project_map else None, recommended=self._recommended_new())
        self.state.subscribe(self._on_event)
        self._vp("set_catalog", catalog)
        self.stack.setCurrentWidget(self.editor_page)
        for d in (self.dock_outliner, self.dock_details, self.dock_issues):
            d.setVisible(True)
        self.a_recommended.setEnabled(self.state.has_recommended)
        for a in (self.a_save, self.a_save_named, self.a_versions, self.a_defaults, self.a_pin, self.a_reload, self.a_frame_all,
                  self.a_select_all, self.a_select_none, self.a_step_back, self.a_step_fwd,
                  self.a_export_map, self.a_export_textures):
            a.setEnabled(True)
        self._fill_map_combo()
        self._apply_map_limits()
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
        saved = (self.settings.value(f"last_scene/{map_id}"),) + ((self.settings.value("last_scene"),) if map_id == DEFAULT_MAP else ())
        wanted = wanted or next((v for v in saved if v in ids), None)
        wanted = wanted or (levels[0].id if levels else self.state.scenes[0].id)
        if wanted != self.state.scene.id:
            self.state.set_scene(wanted)
        else:
            self._on_scene()
        self._update_version_ui()
        self._update_actions()
        if str(self.settings.value("help/getting_started_seen", False)).lower() not in ("1", "true"):
            self.getting_started.setVisible(True)        # first run: the five steps above the viewport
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

    # -- map picker
    def _available_maps(self):
        maps = []
        try:
            from . import paths as P
            maps = list(P.available_maps(P.workspace_root(self.workspace)))
        except Exception as error:   # noqa: BLE001 - the picker then shows only the open map
            self.log(f"map list failed: {error}")
        cur = self._map_id()
        if cur not in maps:
            maps.insert(0, cur)
        return maps

    def _fill_map_combo(self):
        self._map_ids = self._available_maps()
        self.group_combo.blockSignals(True)
        self.group_combo.clear()
        for group in MG.GROUPS:
            self.group_combo.addItem(group, group)
        self.group_combo.blockSignals(False)
        self.group_combo.setEnabled(True)
        self._show_map_in_combos(self._map_id())
        self.map_combo.setEnabled(True)

    def _show_map_in_combos(self, map_id):
        """Select the group of `map_id` and list that group's maps with `map_id` chosen."""
        self._fill_group_maps(MG.group_of(map_id), map_id)

    def _choose_group(self, group):
        """Group list picked: list that group's maps and open the first one (Scene and View follow)."""
        maps = MG.maps_by_group(self._map_ids).get(group, [])
        if not maps:
            self.say(f"No maps in {group}.")
            self._show_map_in_combos(self._map_id())
            return False
        self._fill_group_maps(group, maps[0])
        return self._switch_map(maps[0])

    def _fill_group_maps(self, group, selected=None):
        """List the maps of `group` in the map combo; `selected` is chosen when it is in the group."""
        maps = MG.maps_by_group(self._map_ids)[group]
        self.group_combo.blockSignals(True)
        self.group_combo.setCurrentIndex(max(0, self.group_combo.findData(group)))
        self.group_combo.blockSignals(False)
        self.map_combo.blockSignals(True)
        self.map_combo.clear()
        for m in maps:
            self.map_combo.addItem(m, m)
        self.map_combo.setCurrentIndex(self.map_combo.findData(selected) if selected in maps else -1)
        self.map_combo.blockSignals(False)

    MAP_LIMIT_TIP = "Only the a10 map can do this (it needs the a10 build, the a10 campaign package or the a10 cutscenes)."

    def _apply_map_limits(self):
        """Actor import and export work on the a10 pipeline only: off (with the reason) for other maps."""
        a10 = self._is_a10()
        for a in (self.a_export_actor, self.a_import_actor):
            tip = self._base_tips.setdefault(a, a.toolTip())
            a.setToolTip(tip if a10 else f"{tip}\n\n{self.MAP_LIMIT_TIP}".strip())
            a.setEnabled(a10)
        self._update_actions()

    def _switch_map(self, map_id):
        cur = self._map_id()
        if self.state is None:
            return False
        if not map_id or map_id == cur:
            self._show_map_in_combos(cur)
            return False
        if B.build_lock_holder():
            self.ui.warn(self, "Busy", "A game build is running. Wait for it to finish before switching map.")
            self._show_map_in_combos(cur)
            return False
        if self._confirm_discard("Switch without saving") is not True:
            self._show_map_in_combos(cur)
            return False
        from .catalog import Catalog
        new = self._run(lambda: Catalog.open(self.workspace, map_id=map_id))
        if new is None:
            self._show_map_in_combos(cur)
            return False
        self._stop_play()
        old = self.catalog
        self._remember_scene()
        self.attach(new)
        self.settings.setValue("last_map", map_id)
        try:
            old.close()
        except Exception as error:   # noqa: BLE001
            self.log(f"closing {cur} failed: {error}")
        self.say(f"Map {map_id} opened")
        return True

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

    def _toggle_view_cost(self, on):
        self._vp("set_show_options", cost=bool(on))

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

    def _viewport_menu(self, pos, key):
        self._run(self._open_menu, pos, list(self.state.selection) if self.state is not None else [])

    def _viewport_hover(self, key):
        """Hovering a thing: its plain one-line description in the status bar and as the viewport's tooltip."""
        if self.state is None:
            return
        text = self.state.describe(key) if key else ""
        self.viewport.setToolTip(text)
        if text:
            self.statusBar().showMessage(text, 6000)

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
        self._refresh_skull_box()
        self._refresh_mp_start_box()
        self._refresh_reflections()

    # -- multiplayer starts
    def _selected_mp_start(self):
        """The mpstarts.StartView of the one selected multiplayer start, else None."""
        keys = list(self.state.selection)
        if len(keys) != 1 or MS_KEYS.parse_key(keys[0]) is None:
            return None
        return self.state.mp_start(keys[0])

    def _refresh_mp_start_box(self):
        view = self._selected_mp_start()
        views = self.state.mp_views()
        kept = MS_KEYS.count_kept(views)
        note = f"{kept} starts in the game." + (f" A match keeps the first {MS_KEYS.MAX_STARTS} of its game type." if kept > MS_KEYS.MAX_STARTS else "")
        self.details.show_mp_start(view, note)

    def set_mp_start_field(self, name, value):
        """Details > MULTIPLAYER START: one field of the selected start, as one undo step."""
        view = self._selected_mp_start()
        if view is None:
            return False
        key = view.key
        if name in ("x", "y", "z"):
            pos = list(view.pos)
            pos["xyz".index(name)] = float(value)
            fields = {"pos": pos}
        elif name == "facing":
            fields = {"facing": math.radians(value)}
        else:
            fields = {name: int(value)}
        changed = self.state.set_mp_start(key, **fields)
        if changed:
            self.say("Multiplayer start changed (Ctrl+Z undoes it). Save to keep it for the game build.", 8000)
        return changed

    def mp_start_action(self, action):
        """Details > MULTIPLAYER START buttons: Remove start, Put back / Reset."""
        view = self._selected_mp_start()
        if view is None:
            return False
        done = self.state.remove_mp_start(view.key) if action == "remove" else self.state.reset_mp_start(view.key)
        self._refresh_details()
        return done

    def _remove_mp_starts(self, keys, others):
        """Delete on multiplayer starts: a source start is taken out of the game, an added one is deleted."""
        removed = sum(1 for k in keys if self.state.remove_mp_start(k))
        self.say(f"Removed {removed} multiplayer start{'s' if removed != 1 else ''} (Ctrl+Z or Edit > Put back brings back a start of the map).")
        return self.remove_selection(others) if others else None

    def _mp_floor_spot(self, ray, bsp_name):
        """The collision floor point under a world ray in a BSP, or None (and why in the status bar)."""
        path = self.catalog.paths.bsp / f"{bsp_name}.dcc"
        if not path.is_file():
            self.say(f"No collision for {bsp_name} ({path.name} is not built).")
            return None
        import arena_bake
        spot = MS_KEYS.spot_from_ray(arena_bake.Coll(path), ray[0], ray[1])
        if spot is None:
            self.say(f"No floor under that point in {bsp_name}.")
        return spot

    def move_mp_start_here(self, ray):
        """K over the floor, or right click > Move start here: the selected start goes to the floor under the cursor."""
        view = self._selected_mp_start()
        if view is None:
            self.say("Select one multiplayer start first, then K over the floor.")
            return None
        if ray is None:
            self.say("Put the cursor over the floor, then press K.")
            return None
        names = list(self.catalog.bsp_names)
        bsp_name = names[view.bsp] if 0 <= view.bsp < len(names) else names[0]
        spot = self._mp_floor_spot(ray, bsp_name)
        if spot is not None and self.state.set_mp_start(view.key, pos=spot):
            self.say(f"Start moved to {spot[0]:g} {spot[1]:g} {spot[2]:g} (Ctrl+Z undoes it).")
        return spot

    def add_mp_start_here(self, ray):
        """Right click the floor > Add multiplayer start here."""
        sc = self.state.scene
        names = list(self.catalog.bsp_names)
        if sc is None or sc.kind != "level" or ray is None or not names:
            self.say("Right click the floor of a level to add a multiplayer start.")
            return None
        bsp = sc.bsp if sc.bsp is not None else 0
        spot = self._mp_floor_spot(ray, names[bsp])
        if spot is None:
            return None
        key = self.state.add_mp_start(spot, bsp=bsp)
        if key:
            self.state.set_selection([key])
            self.say(f"Multiplayer start added at {spot[0]:g} {spot[1]:g} {spot[2]:g} (Ctrl+Z removes it).")
        return key

    def _selected_skull(self):
        """(Entity, skull_places.json row) of the one selected skull place, else (None, None)."""
        from . import skulls as SK
        keys = list(self.state.selection)
        if len(keys) != 1 or not keys[0].startswith("gp:skull:"):
            return None, None
        _skulls, places = SK.load()
        skull = keys[0][len("gp:skull:"):]
        place = next((p for p in places if p["skull"] == skull and p["map"] == self._map_id()), None)
        return (self.state.lookup(keys[0]), place) if place else (None, None)

    def _refresh_skull_box(self):
        e, place = self._selected_skull()
        reach = ""
        if e is not None and e.marker is not None:
            rows = dict(e.marker.details)
            reach = f"Floor under it: {rows.get('Floor under it', 'unknown')}.  Pickup reach: {rows.get('Pickup reach', 'unknown')}."
        self.details.show_skull(place, reach)

    def set_skull_field(self, field_name, value):
        """Details > SKULL PLACE: one of x, y, z, bsp of the selected skull place; validated and saved through tools/mapeditor/skulls.py
        (skull_places.json, then the generated src/skull_places.h)."""
        from . import skulls as SK
        e, place = self._selected_skull()
        if place is None:
            return None
        skulls, places = SK.load()
        place = next(p for p in places if p["skull"] == place["skull"] and p["map"] == place["map"])
        try:
            row = SK.with_field(place, field_name, value)
            if row == place:
                return row
            SK.save(skulls, [row if p is place else p for p in places])
        except SK.SkullError as error:
            self.ui.error(self, "Skull place not saved", str(error))
            self._refresh_skull_box()
            return None
        self.state.refresh_gameplay()
        self._refresh_details()
        self.say(f"{e.label} saved at {row['x']:g} {row['y']:g} {row['z']:g}, BSP {row['bsp']}; skull_places.json and src/skull_places.h rewritten")
        return row

    # -- per-material reflections (build-time opt-out; Catalog.reflective_materials / set_reflection)
    def _reflection_rows(self, scope, key):
        fn = getattr(self.catalog, "reflective_materials", None)
        if fn is None or key is None:
            return []
        try:
            return list(fn(scope, key))
        except Exception as error:   # noqa: BLE001
            self.log(f"reflective_materials {scope} {key}: {error}")
            return []

    def _reflection_target(self):
        """(scope, key, title): the one selected model, else the current BSP when nothing is selected."""
        s = self.state
        if s is None:
            return None
        sel = list(s.selection)
        tags = {s.lookup(k).model_tag for k in sel if s.lookup(k)}
        if len(sel) >= 1 and len(tags) == 1 and None not in tags:
            tag = next(iter(tags))
            info = self._export_info(tag)
            return "model", tag, info[1] if info else f"model {tag}"
        if not sel:
            short = self._current_bsp_name()
            if short is not None:
                return "bsp", short, f"map {short}"
        return None

    def _refresh_reflections(self):
        target = self._reflection_target()
        rows = self._reflection_rows(target[0], target[1]) if target else []
        self.details.show_reflections(target[2] if target else "", rows,
                                      hasattr(self.catalog, "reflection_apply_command"),
                                      target[:2] if target else None)

    def _reflection_bitmap(self, row_key):
        target = self._reflection_target()
        fn = getattr(self.catalog, "reflective_material_bitmap", None)
        return fn(target[0], target[1], row_key) if target and fn else None

    def _write_reflections(self, scope, key, changes):
        """One save for many choices: Catalog.set_reflections when it exists, else one set_reflection each."""
        batch = getattr(self.catalog, "set_reflections", None)
        if batch is not None:
            batch(scope, key, changes)
        else:
            for k, v in changes:
                self.catalog.set_reflection(scope, key, k, v)

    def set_reflection(self, scope, key, shader_key, value):
        self.catalog.set_reflection(scope, key, shader_key, value)
        self._refresh_reflections()
        self.say("Reflection choice saved. Press Apply now to rebuild the game files.", 8000)

    def _reflections_bulk(self, mode):
        target = self._reflection_target()
        if target is None:
            return
        value = {"on": True, "off": False, "reset": None}[mode]
        self._write_reflections(target[0], target[1], [(k, value) for k in self.details.reflection_keys_shown()])
        self._refresh_reflections()
        self.say("Reflection choices saved. Press Apply now to rebuild the game files.", 8000)

    def _reflections_changed(self, changes):
        target = self._reflection_target()
        if target is not None and changes:
            self._write_reflections(target[0], target[1], [(k, bool(v)) for k, v in changes])
            self._refresh_reflections()
            self.say("Reflection choices saved. Press Apply now to rebuild the game files.", 8000)

    def _reflection_toggled(self, shader_key, on):
        target = self._reflection_target()
        if target is not None and not self.details._updating:
            self.set_reflection(target[0], target[1], shader_key, bool(on))

    def _reflection_all_maps(self, name, value):
        """Save the shared rule for a material name; the panel updates in place (same rows, no rebuild of the list)."""
        fn = getattr(self.catalog, "set_all_maps", None)
        if fn is None:
            self.say("Rules for all maps are not available here.")
            return
        fn(name, value)
        self._refresh_reflections()
        what = "cleared" if value is None else "saved"
        self.say(f"Rule for all maps {what} for {name}: it applies to every map; rebuild each map to use it "
                 "(Rebuild all maps that use this).", 10000)

    def _rebuild_all_plan(self, name):
        """(argv list, notes) from Catalog.reflection_rebuild_all_commands; empty when the catalog cannot say."""
        fn = getattr(self.catalog, "reflection_rebuild_all_commands", None)
        if fn is None:
            return [], []
        try:
            cmds, notes = fn(name)
        except Exception as error:   # noqa: BLE001
            self.log(f"reflection_rebuild_all_commands {name}: {error}")
            return [], [f"could not list the maps: {error}"]
        return list(cmds), list(notes)

    def rebuild_all_reflections(self, name):
        cmds, notes = self._rebuild_all_plan(name)
        if not cmds:
            self.say(f"No map has a reflecting material called {name} to rebuild." + (" " + notes[0] if notes else ""), 10000)
            return False
        maps = {argv[argv.index("--map") + 1] for argv in cmds if "--map" in argv}
        body = (f"This rebuilds {len(cmds)} item{'s' if len(cmds) != 1 else ''} on {len(maps)} map{'s' if len(maps) != 1 else ''} "
                f"that use a material called {name}, with the current reflection choices. It needs the retail game files "
                "(HALO_XISO in config/config.local). The original game files stay unchanged; clear the rule and rebuild "
                "again (or Reset to default) restores them.")
        if notes:
            body += "\n\n" + "\n".join(notes)
        return self._run_commands(f"all maps using {name}", cmds, body=body)

    def apply_reflections(self, scope=None, key=None, title=None):
        if scope is None:
            target = self._reflection_target()
            if target is None:
                return False
            scope, key, title = target
        fn = getattr(self.catalog, "reflection_apply_command", None)
        if fn is None:
            self.say("Rebuild is not available here.")
            return False
        return self._run_commands(title or str(key), [fn(scope, key)],
                                  body=f"This rebuilds {title or key} in assets_build with your reflection choices. "
                                       "The original game files stay unchanged; Reset to default and Apply now restores them.")

    def _refresh_panels(self):
        if self.state is None:
            return
        self.issues.set_issues(self.state.issues())
        self.issues.set_budget(self.state.budget(), self.state.scene.name if self.state.scene else None)
        self._push_character_lod()
        self._refresh_cameras()

    def _refresh_cameras(self, force=False, selected=None):
        """The Cameras tab: every camera key of the cutscene with its edit and the view cost at the pose it arrives at (viewstats). Computed when the tab is on screen (about a millisecond a key)."""
        s = self.state
        if s is None or not (force or self.issues.cameras_visible()):
            return
        if not s.is_cutscene or s.timeline is None or self.catalog is None:
            self.issues.set_camera_keys([], None)
            return
        from .camera import EditorCamera
        from .timeline import CameraState

        def model_of(e, lod):
            try:
                return self.catalog.model(int(e.model_tag), int(e.variant or 0), lod, e.source == "cutscene")
            except (KeyError, ValueError):
                return None

        items = []
        for v in s.camera_views():
            stats = None
            if not v.deleted:
                cam = EditorCamera(aspect=4.0 / 3.0)
                cam.apply_camera_state(CameraState(tuple(v.eye), math.radians(v.yaw), math.radians(v.pitch), math.radians(v.roll), math.radians(v.fov), v.bsp, float(v.tick)), "port")
                try:
                    stats = VS.stats_at(s.timeline, self.catalog, cam, v.bsp, v.arrive, model_of, lambda e: int(getattr(e, "draw_lod", 0) or 0))
                except (IndexError, KeyError, ValueError):
                    stats = None
            start = None
            if not v.deleted and not v.relative:
                frames = s.camera_key_frames(v.index) if v.index is not None else None
                if frames is not None and frames.start is not None:
                    cam0 = EditorCamera(aspect=4.0 / 3.0)
                    cam0.apply_camera_state(frames.start, "port")
                    try:
                        start = VS.stats_at(s.timeline, self.catalog, cam0, frames.start.bsp, frames.start_tick, model_of, lambda e: int(getattr(e, "draw_lod", 0) or 0))
                    except (IndexError, KeyError, ValueError):
                        start = None
            items.append({"view": v, "stats": stats, "start": start})
        if selected is None:
            current = self.issues.selected_camera_view()
            selected = (current.index, (current.row or {}).get("id")) if current is not None else None
        self.issues.set_camera_keys(items, s.scene.name if s.scene else None, s.camera_originals_known, selected)

    def _camera_from_view(self):
        """The editor camera (free view) as camera key fields: OpenCE yaw / pitch / roll in degrees, the camera point's fov for the port's 4:3 picture."""
        import numpy as np
        from . import formats as F
        cam = self.viewport.camera
        f, u = cam.forward_up()
        left = np.cross(u, f)
        yaw, pitch, roll = F.rotation_to_angles(np.column_stack([f, left, u]))
        fov = 2.0 * math.atan(math.tan(cam.fov * 0.5) / 0.85)
        return {"eye": [float(x) for x in cam.position], "yaw": math.degrees(yaw), "pitch": math.degrees(pitch), "roll": math.degrees(roll),
                "fov": max(cp.CAMERA_FOV_RANGE[0], min(cp.CAMERA_FOV_RANGE[1], math.degrees(fov)))}

    def _camera_action(self, name, payload):
        """The Cameras form: every edit goes through the state (profile rows, one undo step each); the result of Scholar's 'not the same shot' check is told in plain words."""
        s = self.state
        if s is None or not s.is_cutscene:
            return
        view = self.issues.selected_camera_view()
        selected = None
        if name in ("start", "end"):
            self._look_at_camera_frame(name)
            return
        try:
            if name == "reset_scene":
                if self.ui.choose(self, "Reset the cameras", "Put every camera key of this cutscene back to the original?", (("yes", "Reset the scene"), ("cancel", "Keep"))) == "yes":
                    s.reset_scene_cameras()
            elif name == "insert":
                fields = {**self._camera_from_view(), "duration": 0.0 if view is None else view.duration}
                check = s.insert_camera_key(s.tick, s.bsp_at_tick() if hasattr(s, "bsp_at_tick") else (view.bsp if view else 0), fields)
                self._say_camera_check(check, "New camera key")
            elif view is None:
                self.say("Pick a camera key first.")
                return
            elif name == "apply" or name == "view":
                fields = self.issues.camera_form_fields() if name == "apply" else {**self._camera_from_view(), "duration": view.duration, "tick": view.tick}
                check = s.edit_camera_key(view.index, fields) if not view.new else s.edit_inserted_camera((view.row or {}).get("id"), fields)
                self._say_camera_check(check, "Camera key")
            elif name == "delete":
                if view.new:
                    s.remove_inserted_camera((view.row or {}).get("id"))
                else:
                    check = s.edit_camera_key(view.index, None, deleted=not view.deleted, label="Delete camera key" if not view.deleted else "Restore camera key")
                    self._say_camera_check(check, "Camera key")
            elif name == "reset":
                s.reset_camera_key(view.index)
            elif name == "lead":
                s.approve_camera_key(view.index, (view.row or {}).get("id"), bool(payload.get("on")))
            selected = (view.index, (view.row or {}).get("id")) if view is not None and name not in ("delete", "reset_scene") else None
        except ValueError as error:
            self.ui.warn(self, "Cannot set that camera", str(error))
        self._refresh_cameras(True, selected)
        self._push_environment()
        self._on_tick()

    def _say_camera_check(self, check, what):
        if check is None:
            self.say("No change.")
        elif check.same_shot:
            self.say(f"{what} changed. It is the same shot (the subject stays framed, the look point and the cuts stay).", 8000)
        else:
            self.say(f"{what} changed, but it is NOT the same shot: " + "; ".join(check.reasons) + ". It waits for Lead and is not baked until Lead clears it.", 20000)

    def _look_at_camera_frame(self, which):
        """#325 Start frame / End frame of the selected camera key: the playhead and the Pilot camera go to the shot's first frame (the shot camera at the key's tick) or last frame (the key's
        own pose where it arrives). Says when the next key cuts the move short, so its end is never reached in the game."""
        s = self.state
        view = self.issues.selected_camera_view()
        frames = None if view is None or view.index is None else s.camera_key_frames(view.index)
        if frames is None:
            self.say("Pick a camera key you can look through (not a deleted or relative one) first.")
            return
        if which == "end":
            self._look_at_camera_key(frames.end_tick)
            note = f" The key at tick {frames.cut_short_by} cuts this move short: the game never reaches this pose." if frames.cut_short_by is not None else ""
            self.say(f"End frame: tick {frames.end_tick}, the key's own pose.{note}", 12000)
        else:
            s.set_tick(frames.start_tick)
            self._pilot_key = None
            self.set_pilot(True)
            self.say(f"Start frame: tick {frames.start_tick}, the shot camera as the move begins.", 8000)

    def _look_at_camera_key(self, tick):
        """Click a key in the Cameras list: the timeline goes to where it arrives and the Pilot camera looks through THE KEY (its own numbers, edits included), not through the timeline
        sampled there (#324: a sweep the next key cuts short never reaches its own pose, so the sample was the old view)."""
        s = self.state
        if s is None or not s.is_cutscene:
            return
        view = self.issues.selected_camera_view()
        s.set_tick(int(min(float(tick), float(s.ticks))))
        self._pilot_key = None if view is None else (view.index, (view.row or {}).get("id"), int(s.tick))
        self.set_pilot(True)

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
        for a in (self.a_card, self.a_model, self.a_default, self.a_focus, self.a_remove):
            a.setEnabled(has)
        self.a_restore.setEnabled(any((e := s.lookup(k)) is not None and e.disabled for k in s.selection))
        hidden = s.shared_fields(s.selection).hidden if has else None
        self.a_hide.setEnabled(bool(hidden and hidden.visible and hidden.enabled))
        self.a_hide.setText("Show in cutscene" if hidden is not None and hidden.value is True else "Hide in cutscene")
        self.a_undo.setEnabled(s.can_undo)
        self.a_redo.setEnabled(s.can_redo)
        self.a_undo.setText(f"Undo {s.undo_label}" if s.can_undo else "Undo")
        self.a_redo.setText(f"Redo {s.redo_label}" if s.can_redo else "Redo")

    def _update_status(self):
        s = self.state
        self.sb_scene.setText(s.scene.title if s.scene else "")
        n = len(s.selection)
        if n == 1:
            text = s.describe(s.selection[0])
            self.sb_sel.setText(text if len(text) <= 110 else text[:107] + "...")
            self.sb_sel.setToolTip(text)
        else:
            self.sb_sel.setText(f"{n} things selected" if n else "nothing selected")
            self.sb_sel.setToolTip("")
        self.sb_tick.setText(f"tick {s.tick} / {s.ticks}  ({fmt_time(s.tick)})" if s.is_cutscene else "")
        if not self.sb_view.text():
            self.sb_view.setText(getattr(self.viewport, "renderer_string", "") or getattr(getattr(self.viewport, "renderer", None), "gl_info", "") or "")

    def _title(self):
        s = self.state
        mark = "*" if s.modified_since_saved or s.dirty_vs_pinned else ""
        return f"{s.working_name()}{mark} - {s.scene.title} - {APP_NAME}"

    SAVED_TEXT = "Saved - next game build uses it"
    UNSAVED_TEXT = "Unsaved changes - not in the game yet"

    def _update_version_ui(self):
        s = self.state
        if s is None:
            return
        pinned = next((v for v in s.versions() if v.pinned), None)
        name = pinned.name if pinned else "none"
        if s.pinned_problem:
            self.pin_chip.set("Saved version is out of date - press Save", C["error"])
            self.pin_chip.setToolTip(f"The version the game build uses ({name}) no longer matches the level data:\n"
                                     f"{s.pinned_problem}\nPress Save (Ctrl+S) to save your current work for the build.")
        elif s.dirty_vs_pinned:
            self.pin_chip.set(self.UNSAVED_TEXT, C["warn"])
            self.pin_chip.setToolTip(f"The next game build uses '{name}', not your latest changes.\n"
                                     "Press Save (Ctrl+S) so the game gets them.")
        else:
            self.pin_chip.set(self.SAVED_TEXT, C["ok"])
            self.pin_chip.setToolTip(f"Saved as '{name}'. The next game build uses it.")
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

    def _enabled_chosen(self, on):
        """The 'In the game' box: ticked puts the selection back, unticked removes it (same questions as Delete)."""
        if on:
            self.restore_selection()
        elif self.remove_selection() is None:
            self._refresh_details()          # nothing was removed: the box goes back to what is true

    def convert_selection_to_card(self):
        self.convert_to_card(list(self.state.selection))

    def convert_selection_to_model(self):
        self._report(self.state.convert_to_model(list(self.state.selection)))

    def convert_selection_to_default(self):
        self._report(self.state.convert_to_default(list(self.state.selection)))

    def convert_to_card(self, keys):
        """Convert to Card; models without a card get the 'Keep as Model / Cancel' choice first."""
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
        skip = {r.model_tag for r in unresolved}
        return self._report(s.convert_to_card(keys, skip_models=skip))

    def _move_skull_signal(self, ray):
        if self._selected_mp_start() is not None:
            self._run(self.move_mp_start_here, ray)
        else:
            self._run(self.move_skull_here, ray)

    def move_skull_here(self, ray):
        """Move the selected skull place to the collision floor under a world ray (right click > Move skull here, or K over the view): the floor point the ray hits
        in the skull's own BSP, resting 0.4 wu above it; skull_places.json and src/skull_places.h are rewritten (tools/mapeditor/skulls.py)."""
        from . import skulls as SK
        keys = [k for k in self.state.selection if k.startswith("gp:skull:")]
        if len(keys) != 1:
            self.say("Select one skull place first, then K over the floor (or right click the floor).")
            return None
        if ray is None:
            self.say("Put the cursor over the floor, then press K.")
            return None
        e = self.state.lookup(keys[0])
        skulls, places = SK.load()
        place = next((p for p in places if p["skull"] == keys[0][len("gp:skull:"):] and p["map"] == self._map_id()), None)
        if e is None or place is None or not e.bsp_name:
            self.say("That skull place has no BSP to pick the floor in.")
            return None
        path = self.catalog.paths.file(f"bsp/{e.bsp_name}.dcc")
        if not path.is_file():
            self.say(f"No collision for {e.bsp_name} (bsp/{e.bsp_name}.dcc is not built).")
            return None
        import arena_bake
        spot = SK.place_from_ray(arena_bake.Coll(path), ray[0], ray[1])
        if spot is None:
            self.say("No floor under that point in " + e.bsp_name + " (the skull stays).")
            return None
        was = (place["x"], place["y"], place["z"])
        row = dict(place, x=spot[0], y=spot[1], z=spot[2])
        SK.save(skulls, [row if p is place else p for p in places])
        self.state.refresh_gameplay()
        self.say(f"{e.label} moved to {spot[0]:g} {spot[1]:g} {spot[2]:g} (was {was[0]:g} {was[1]:g} {was[2]:g}; Edit > Edit skull place types it back)")
        return spot

    def _bsp_name_of(self, e):
        """The BSP an entity stands in: its own, or the cutscene scene's."""
        if getattr(e, "bsp_name", None):
            return e.bsp_name
        sc = self.state.scene
        names = self.catalog.bsp_names if self.catalog is not None else []
        return names[sc.bsp] if sc is not None and sc.bsp is not None and 0 <= sc.bsp < len(names) else None

    def _view_tris(self):
        """Triangles the 3D view shows now (viewstats ESTIMATE, the overlay's number) or None when there is no view yet."""
        try:
            self._vp("set_entities", self.state.entities())
            return int(self.viewport.renderer.view_cost(self.viewport.camera).tris)
        except Exception:   # noqa: BLE001 - a readout, never a reason to fail a move
            return None

    def move_actor_here(self, ray):
        """Right click the level > Move actor here (#320): the selected actor goes to the collision surface under the cursor, keeping its height above the floor and its facing.
        Stored as the profile offset (tools/mapeditor/movehere.py says how); Details > MOVE shows it, Reset puts it back. Problems at the spot go to Budget & Issues as warnings."""
        from . import movehere as MH
        s = self.state
        if ray is None or len(s.selection) != 1:
            self.say("Select one actor, then right click the level where it should stand.")
            return None
        key = s.selection[0]
        e = s.lookup(key)
        why = s._offset_skip(e) if e is not None else "unknown item"
        if why:
            self.say(why)
            return None
        name = self._bsp_name_of(e)
        path = self.catalog.paths.file(f"bsp/{name}.dcc") if name else None
        if path is None or not path.is_file():
            self.say(f"No collision for {name or 'this scene'} (bsp/{name}.dcc is not built): Move actor here needs it.")
            return None
        import arena_bake
        spot = MH.spot_from_ray(arena_bake.Coll(path), ray[0], ray[1], e.position)
        if spot is None:
            self.say("The cursor is not over the level surface (the actor stays).")
            return None
        before = self._view_tris()
        old = tuple(e.position)
        spot.checks = spot.checks + MH.data_checks(s.entities(), e, spot.point)     # AI spawns: player starts and trigger volumes from the scenario data
        if e.source == "gameplay":
            coll = arena_bake.Coll(path)
            spot.checks = spot.checks + MH.nav_check(coll, MH.leaf_clusters(self.catalog.paths.file(f"bsp/{name}.dcv")), spot.point)
        r = s.move_actor_to(key, spot.point, spot.checks)
        if not r.changed:
            self.say(r.skipped[0][1] if r.skipped else "Nothing moved.")
            return None
        after = self._view_tris()
        moved = math.dist(old, spot.point)
        tris = "" if before is None or after is None else f" View {before:,} -> {after:,} triangles (estimate)."
        warn = f" {len(spot.checks)} warning(s) in Budget & Issues." if spot.checks else ""
        if e.source == "gameplay":
            warn += " Rebake the map: the game starts it there only after a rebake."
        self.say(f"{e.label} moved {moved:.1f} wu.{tris}{warn} Details > MOVE > Reset puts it back.", 15000)
        self._refresh_panels()
        return spot

    def edit_skull(self):
        """Edit > Edit skull place: 'x y z [bsp]' of the selected skull place, validated and saved through tools/mapeditor/skulls.py
        (skull_places.json, then the generated src/skull_places.h); the other gameplay markers stay read-only."""
        from . import skulls as SK
        keys = [k for k in self.state.selection if k.startswith("gp:skull:")]
        if len(keys) != 1:
            self.say("Select one skull place first (Outliner: Skull places).")
            return None
        e = self.state.lookup(keys[0])
        skull = keys[0][len("gp:skull:"):]
        skulls, places = SK.load()
        place = next((p for p in places if p["skull"] == skull and p["map"] == self._map_id()), None)
        if e is None or place is None:
            self.say("That skull place is not in skull_places.json.")
            return None
        default = f"{place['x']:g} {place['y']:g} {place['z']:g} {place['bsp']}"
        text = self.ui.get_text(self, "Edit skull place", f"{e.label}: x y z bsp (the skull rests about 0.4 wu above the floor)", default)
        if text is None:
            return None
        try:
            parts = text.replace(",", " ").split()
            if len(parts) not in (3, 4):
                raise SK.SkullError("type three numbers x y z, and optionally the BSP index")
            row = dict(place, x=float(parts[0]), y=float(parts[1]), z=float(parts[2]), bsp=int(parts[3]) if len(parts) == 4 else place["bsp"])
            rows = [row if p is place else p for p in places]
            SK.save(skulls, rows)
        except (ValueError, SK.SkullError) as error:
            self.ui.error(self, "Skull place not saved", str(error))
            return None
        self.state.refresh_gameplay()
        self.say(f"{e.label} saved at {row['x']:g} {row['y']:g} {row['z']:g}; skull_places.json and src/skull_places.h rewritten")
        return row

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
        return datetime.now().strftime("Saved %Y-%m-%d %H:%M")

    def save(self):
        """Save (Ctrl+S): a new version with an automatic name that the next game build uses. No questions."""
        s = self.state
        if s.saved_for_build:
            self.say("Already saved: the next game build uses it.")
            return s.versions_by_id().get(s.pinned_id)
        try:
            info = s.quick_save(self.suggest_version_name())
        except ValueError as error:
            self.ui.warn(self, "Cannot save", str(error))
            return None
        self.say(f"Saved as '{info.name}': the next game build uses it.", 12000)
        return info

    def save_version(self):
        """Save as named version...: like Save, with a name you pick."""
        name = self.ui.get_text(self, "Save as named version", "Name for this version:", self.suggest_version_name())
        if name is None:
            return None
        status, reasons = self.state.profile_status()
        if status == "stale":
            self.ui.warn(self, "Cannot save", "Some changes no longer match the level data:\n" + "\n".join(reasons[:6]))
            return None
        try:
            info = self.state.save_and_pin(name)
        except ValueError as error:
            self.ui.warn(self, "Cannot save version", str(error))
            return None
        self.say(f"Saved as '{info.name}': the next game build uses it.")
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

    RECOMMENDED_KEY = "recommended/new_profiles"

    def _recommended_new(self):
        """The 'New profiles start from Recommended Settings' option: on unless the user turned it off."""
        try:
            return str(self.settings.value(self.RECOMMENDED_KEY, True)).lower() not in ("0", "false")
        except Exception:   # noqa: BLE001 - a broken settings store must not stop the editor
            return True

    def set_recommended_new(self, on):
        self.settings.setValue(self.RECOMMENDED_KEY, bool(on))
        self.say("A map you open for the first time starts from the recommended settings." if on
                 else "A map you open for the first time starts from the source defaults.")

    def load_recommended(self):
        try:
            self.state.load_recommended()
        except ValueError as error:
            self.say(str(error))
            return
        self.say("Loaded the recommended settings into the working copy (Ctrl+Z to go back). The build still uses the version it used.")

    def reset_defaults(self):
        if not self.ui.confirm(self, "Reset to source defaults",
                               "Forget every change you made and go back to the level as it comes?\n\n"
                               "Ctrl+Z undoes this. Saved versions are not touched.", "Reset everything", "Cancel"):
            self.say("Nothing was reset.")
            return
        self.state.reset_defaults()
        self.say("Back to the source defaults (Ctrl+Z to undo). Saved versions are unchanged.")

    # -- remove from game / put back
    def remove_selection(self, keys=None):
        """Delete / Remove from game: plain refusals for what the mission needs, a question for what a script uses."""
        s = self.state
        keys = list(s.selection if keys is None else keys)
        if not keys:
            self.say("Nothing selected: click a thing first, then press Delete.")
            return None
        mp_keys = [k for k in keys if MS_KEYS.parse_key(k) is not None]
        if mp_keys:
            return self._remove_mp_starts(mp_keys, [k for k in keys if k not in mp_keys])
        plan = s.can_delete(keys)
        if not plan.removable:
            if plan.refused:
                text = plan.refusal_text
                self.ui.info(self, "Can't remove", text)
            else:
                text = "Already removed from the game. Edit > Put back brings it back."
            self.say(text, 10000)
            return None
        include = True
        if plan.ask:
            names = "\n".join(f"  - {S.plain_name(s.lookup(k))}: {why}" for k, why in plan.ask[:8])
            more = f"\n  ... and {len(plan.ask) - 8} more" if len(plan.ask) > 8 else ""
            include = self.ui.confirm(self, "Remove from game", "A mission script uses this - remove anyway?\n\n"
                                      f"{names}{more}\n\nThe mission may not work without it. Ctrl+Z brings it back.",
                                      "Remove anyway", "Keep it")
            if not include and not plan.keys:
                self.say("Kept: a mission script uses it.")
                return None
        result = s.delete(keys, include_asked=include)
        n = len(result.changed)
        msg = f"Removed {n} thing{'s' if n != 1 else ''} from the game (Ctrl+Z or Edit > Put back brings {'them' if n != 1 else 'it'} back)."
        if plan.refused:
            msg += " Not removed: " + plan.refusal_text
        if plan.notes:
            msg += " Note: " + "; ".join(dict.fromkeys(t for _, t in plan.notes)) + "."
        self.say(msg, 12000)
        return result

    def _set_offset(self, axis, value):
        """Details > MOVE: one axis of the selection's offset (or all four back to 0 for 'reset')."""
        s = self.state
        if axis == "reset":
            return s.set_offset(s.selection, 0, 0, 0, 0)
        return s.set_offset(s.selection, **{{"x": "dx", "y": "dy", "z": "dz", "yaw": "yaw"}[axis]: value})

    def _set_halo(self, field_name, value):
        """Details > FX > Glow: one field of the selection's glow (brightness 0 clears it)."""
        s = self.state
        return s.set_halo(s.selection, **{field_name: value})

    def _copy_halo(self):
        """Details > FX > Glow > Copy glow: remember the (single) selection's glow for Paste glow."""
        s = self.state
        if len(s.selection) == 1:
            s.copy_halo(s.selection[0])

    def toggle_hidden_selection(self):
        """H / Edit > Hide in cutscene: hide the selection in cutscenes, or show it when all of it is hidden already."""
        s = self.state
        f = s.shared_fields(s.selection) if s.selection else None
        if f is None or not (f.hidden.visible and f.hidden.enabled):
            self.say(f.hidden.reason if f is not None and f.hidden.reason else "Select cutscene people or level objects to hide.")
            return None
        return self._report(s.set_cutscene_hidden(s.selection, f.hidden.value is not True))

    def restore_selection(self):
        for key in [k for k in self.state.selection if MS_KEYS.parse_key(k) is not None]:
            self.state.reset_mp_start(key)
        result = self.state.restore(self.state.selection)
        n = len(result.changed)
        self.say(f"Put back {n} thing{'s' if n != 1 else ''} into the game." if n else "Nothing selected was removed.")
        return result

    # -- getting started, detail preview
    def show_getting_started(self):
        self.getting_started.setVisible(True)

    def _dismiss_getting_started(self):
        self.getting_started.setVisible(False)
        self.settings.setValue("help/getting_started_seen", True)
        self.settings.sync()

    def _set_detail_preview(self, mode):
        self.detail_actions[mode].setChecked(True)
        self._vp("set_show_options", detail=mode)
        self.say({"auto": "Detail preview: Automatic, the game's character rule (the triangle-line part is an estimate)",
                  "chosen": "Detail preview: as chosen per thing", "high": "Detail preview: every model in high detail",
                  "low": "Detail preview: every model in low detail (heroes stay high, as in the game)"}[mode])

    def _push_character_lod(self):
        if self.state is not None:
            self._vp("set_show_options", char_lod=self.state.character_lod_distance())

    def edit_character_lod(self):
        """View > Detail preview > Character LOD distance...: the ONE distance (wu, shown with metres) past which the game draws a character's low version."""
        s = self.state
        if s is None:
            return
        now = s.character_lod_distance()
        text = self.ui.get_text(self, "Character LOD distance", f"World units (4 .. 255; now {now:g} wu = {now * charlod.WU_METERS:.0f} m; default {charlod.DEFAULT_DISTANCE:g} wu = "
                                f"{charlod.DEFAULT_DISTANCE * charlod.WU_METERS:.0f} m):", f"{now:g}")
        if text is None:
            return
        try:
            value = float(text.strip().replace(",", "."))
        except ValueError:
            self.ui.warn(self, "Character LOD distance", f"'{text}' is not a number. Type world units, for example 12.")
            return
        try:
            changed = s.set_character_lod_distance(value)
        except ValueError as error:
            self.ui.warn(self, "Character LOD distance", str(error))
            return
        self._push_character_lod()
        self._refresh_panels()
        v = s.character_lod_distance()
        self.say(f"Character LOD distance {v:g} wu ({v * charlod.WU_METERS:.0f} m)" + ("" if changed else " (unchanged)"))

    def reset_character_lod(self):
        s = self.state
        if s is None:
            return
        changed = s.set_character_lod_distance(None)
        self._push_character_lod()
        self._refresh_panels()
        self.say(f"Character LOD distance back to {charlod.DEFAULT_DISTANCE:g} wu" + ("" if changed else " (it already was)"))

    # -- right-click menu (viewport and outliner)
    def _outliner_menu(self, pos, keys):
        if hasattr(self.viewport, "last_context_ray"):
            self.viewport.last_context_ray = None
        self._open_menu(pos, keys)

    def _open_menu(self, pos, keys):
        s = self.state
        ray = getattr(self.viewport, "last_context_ray", None)
        if not keys:
            return self._open_add_start_menu(pos, ray)
        m = QMenu(self)
        title = s.describe(keys[0]) if len(keys) == 1 else f"{len(keys)} things selected"
        head = m.addAction(title if len(title) <= 90 else title[:87] + "...")
        head.setEnabled(False)
        m.addSeparator()
        m.addAction(self.a_remove)
        if any((e := s.lookup(k)) is not None and e.disabled for k in keys):
            m.addAction(self.a_restore)
        m.addAction(self.a_hide)
        if len(keys) == 1 and MS_KEYS.parse_key(keys[0]) is not None:
            if ray is not None:
                m.addAction("Move start here (to the floor under the cursor)", self.slot(self.move_mp_start_here, ray))
        elif len(keys) == 1 and keys[0].startswith("gp:skull:"):
            if ray is not None:   # only a right click in the view has a point on the floor
                m.addAction("Move skull here (to the floor under the cursor)", self.slot(self.move_skull_here, ray))
            m.addAction(self.a_skull)
        elif len(keys) == 1 and getattr(self.viewport, "last_context_ray", None) is not None and (e0 := s.lookup(keys[0])) is not None and s._offset_skip(e0) is None:
            m.addAction("Move actor here (to the surface under the cursor)", self.slot(self.move_actor_here, self.viewport.last_context_ray))
        m.addSeparator()
        show = m.addMenu("Show as")
        for a in (self.a_model, self.a_card, self.a_default):
            show.addAction(a)
        detail = m.addMenu("Detail")
        f = s.shared_fields(keys)
        detail.setEnabled(f.lod.visible and f.lod.enabled)
        if f.lod.reason and not f.lod.enabled:
            detail.setToolTip(f.lod.reason)
        for oid, text in (("auto", "Automatic"), ("high", "Always high"), ("low", "Always low")):
            a = detail.addAction(text)
            a.setCheckable(True)
            a.setChecked(f.lod.value is not S.MIXED and {None: "auto", "high": "high", "low": "low"}.get(f.lod.value) == oid)
            a.triggered.connect(self.slot(lambda o=oid: self._report(s.set_lod(s.selection, S.LOD_IDS[o]))))
        m.addSeparator()
        tags = {s.lookup(k).model_tag for k in keys if s.lookup(k)}
        sel_model = m.addAction(icon("box"), "Select all of this model")
        sel_model.setEnabled(len(tags) == 1 and None not in tags)
        sel_model.triggered.connect(self.slot(lambda: s.select_model(next(iter(tags)))))
        m.addAction(self.a_focus)
        if len(tags) == 1 and None not in tags:
            self._add_reflection_menu(m, next(iter(tags)))
            self._add_3d_menus(m, next(iter(tags)))
        if ray is not None and self._can_add_start():
            m.addSeparator()
            m.addAction("Add multiplayer start here", self.slot(self.add_mp_start_here, ray))
        self.last_menu = m
        self.ui.popup(self, m, pos)
        return m

    def _can_add_start(self):
        sc = self.state.scene
        return sc is not None and sc.kind == "level"

    def _open_add_start_menu(self, pos, ray):
        """Right click the floor with nothing selected: the one thing to do there is add a start."""
        if ray is None or not self._can_add_start():
            return None
        m = QMenu(self)
        m.addAction("Add multiplayer start here", self.slot(self.add_mp_start_here, ray))
        self.last_menu = m
        self.ui.popup(self, m, pos)
        return m

    def _add_reflection_menu(self, m, tag):
        rows = self._reflection_rows("model", tag)
        if not rows:
            return
        m.addSeparator()
        sub = m.addMenu("Reflections")
        sub.setToolTipsVisible(True)
        sub.setToolTip(self.details.REFLECTION_NOTE)
        for r in rows:
            text = f"{r['label']} ({r['kind']})"
            if bool(r.get("built")) != bool(r["effective"]):
                text += " (rebuild needed)"
            a = sub.addAction(text)
            a.setCheckable(True)
            a.setChecked(bool(r["effective"]))
            a.triggered.connect(self.slot(self.set_reflection, "model", tag, r["key"], not r["effective"]))
        sub.addSeparator()
        info = self._export_info(tag)
        title = info[1] if info else f"model {tag}"
        a = sub.addAction("Apply now (rebuild this item)")
        a.setEnabled(hasattr(self.catalog, "reflection_apply_command"))
        a.triggered.connect(self.slot(self.apply_reflections, "model", tag, title))

    # -- 3D export / import override (tools/assets/export_3d.py, import_3d.py)
    IMPORT_NOTE = ("The original game files stay untouched until you press Apply now. To go back, use Revert to original and "
                   "then Apply now: that rebuilds the item from the original data.")

    def _export_info(self, tag):
        fn = getattr(self.catalog, "model_export_info", None)
        info = fn(tag) if fn else None
        return tuple(info) if info else None

    def _model_textures(self, tag):
        """Base bitmap tags of the model's materials (what export_textures writes for it)."""
        data = self.catalog.model(tag)
        return sorted({int(m.bitmap) for m in data.materials if m.bitmap is not None})

    def _override_file(self, kind, key):
        I3 = _import_3d()
        root = I3.import_root(self._map_id())
        if kind == "model":
            return root / key / f"{key.split('/')[-1]}.obj"
        if kind == "bsp":
            return root / "level" / key / f"{key}.obj"
        return root / "textures" / f"{key}.png"

    def _override_state(self, kind, key):
        """(imported file exists, enabled) of one override item."""
        if not self._override_file(kind, key).exists():
            return False, False
        return True, bool(_import_3d().override_enabled(self._map_id(), kind, key, True))

    def _texture_overrides(self, tag):
        """Stems of the imported PNGs that belong to this model's textures, e.g. 'rifle_body_1234'."""
        root = _import_3d().import_root(self._map_id()) / "textures"
        idx = {str(i) for i in self._model_textures(tag)}
        return sorted(f.stem for f in root.glob("*.png") if f.stem.rsplit("_", 1)[-1] in idx) if root.is_dir() else []

    def _current_bsp_name(self):
        s = self.state
        if s is None:
            return None
        if s.scene is not None and s.scene.kind == "level":
            return s.scene.name
        i = s.bsp_at_tick()
        names = self.catalog.bsp_names
        return names[i] if i is not None and 0 <= i < len(names) else None

    def _add_3d_menus(self, m, tag):
        info = self._export_info(tag)
        if info is None:
            return
        cat, name = info
        key = f"{cat}/{name}"
        m.addSeparator()
        ex = m.addMenu("Export 3D")
        ex.setToolTip("Write files to edit in Blender. Exporting never changes the game or the editor's data.")
        ex.addAction("Model as OBJ").triggered.connect(self.slot(self.export_model_obj, tag))
        ex.addAction("Textures (PNG) for this model").triggered.connect(self.slot(self.export_model_textures, tag))
        a = ex.addAction("Map (BSP) as OBJ")
        a.setEnabled(self._current_bsp_name() is not None)
        a.triggered.connect(self.slot(self.export_bsp_obj))
        im = m.addMenu("Import 3D override")
        im.setToolTip(self.IMPORT_NOTE)
        im.setToolTipsVisible(True)
        im.addAction("Import edited mesh (OBJ)...").triggered.connect(self.slot(self.import_model_mesh, tag))
        im.addAction("Import edited texture (PNG)...").triggered.connect(self.slot(self.import_model_texture, tag))
        have, on = self._override_state("model", key)
        stems = self._texture_overrides(tag)
        if have or stems:
            im.addSeparator()
        if have:
            a = im.addAction("Use imported mesh")
            a.setCheckable(True)
            a.setChecked(on)
            a.triggered.connect(self.slot(self.set_override, "model", key, not on))
        for stem in stems:
            h, t_on = self._override_state("texture", stem)
            a = im.addAction("Use imported texture" if len(stems) == 1 else f"Use imported texture: {stem}")
            a.setCheckable(True)
            a.setChecked(t_on)
            a.triggered.connect(self.slot(self.set_override, "texture", stem, not t_on))
        im.addSeparator()
        a = im.addAction("Revert to original")
        a.setToolTip("Stop using the imported mesh and textures of this model (the files stay in import/3d). "
                     "Press Apply now afterwards to restore the game files.")
        a.setEnabled(have or bool(stems))
        a.triggered.connect(self.slot(self.revert_model, tag))
        a = im.addAction("Apply now (rebuild this item)")
        a.setToolTip(self.IMPORT_NOTE)
        a.setEnabled(have or bool(stems))
        a.triggered.connect(self.slot(self.apply_model, tag))

    def _busy_cursor(self):
        class _Cursor:
            def __enter__(_):
                QApplication.setOverrideCursor(Qt.WaitCursor)

            def __exit__(_, *exc):
                QApplication.restoreOverrideCursor()
        return _Cursor()

    def _open_folder(self, folder):
        QtGui.QDesktopServices.openUrl(QtCore.QUrl.fromLocalFile(str(folder)))

    def _exported(self, what, paths):
        """Tell the user where the files went; the folder can be opened from the question."""
        paths = [Path(p) for p in paths]
        folder = paths[0].parent if len(paths) == 1 else Path(os.path.commonpath([str(p.parent) for p in paths]))
        self.log(f"exported {what}: {folder}")
        self.say(f"Exported {what} to {folder}", 20000)
        choice = self.ui.choose(self, "Exported", f"Exported {what}.\n\nFiles are in:\n{folder}\n\nNothing in the game or the editor "
                                f"changed. Edit the files, then use Import 3D override to bring them back.",
                                (("open", "Open folder"), ("close", "OK")))
        if choice == "open":
            self._open_folder(folder)
        return folder

    def export_model_obj(self, tag):
        info = self._export_info(tag)
        if info is None:
            self.say("This model has no export name.")
            return None
        with self._busy_cursor():
            path = _export_3d().export_one_model(self._map_id(), int(tag))
        self._exported(f"{info[0]}/{info[1]} as OBJ", [path])
        return path

    def export_model_textures(self, tag):
        tags = self._model_textures(tag)
        if not tags:
            self.say("This model has no textures to export.")
            return []
        with self._busy_cursor():
            paths = _export_3d().export_textures(self._map_id(), tags)
        if not paths:
            self.say("No texture could be decoded.")
            return []
        self._exported(f"{len(paths)} texture(s) as PNG", paths)
        return paths

    def export_bsp_obj(self):
        short = self._current_bsp_name()
        if short is None:
            self.say("Open a level scene to export its map.")
            return None
        with self._busy_cursor():
            path = _export_3d().export_one_bsp(self._map_id(), short)
        self._exported(f"map {short} as OBJ", [path])
        return path

    def export_all_textures(self):
        with self._busy_cursor():
            paths = _export_3d().export_textures(self._map_id(), None)
        if not paths:
            self.say("No textures were exported.")
            return []
        self._exported(f"all {len(paths)} textures as PNG", paths)
        return paths

    def _after_override_change(self, texture=False):
        fn = getattr(self.catalog, "refresh_overrides", None)
        if fn:
            fn()
        if texture:
            self.state.reload()

    def _import(self, kind, key, title, filt, start):
        src = self.ui.pick_open(self, title, str(start), filt)
        if not src:
            return None
        try:
            dest = _import_3d().import_files(self._map_id(), kind, key, Path(src), enable=True)
        except ValueError as error:
            self.ui.error(self, "Import failed", str(error))
            return None
        self._after_override_change(texture=kind == "texture")
        self.say(f"Imported {Path(src).name}. The game still uses the original until you press Apply now.", 15000)
        self.log(f"import {kind} {key}: {dest}")
        return dest

    def import_model_mesh(self, tag):
        info = self._export_info(tag)
        if info is None:
            return None
        key = f"{info[0]}/{info[1]}"
        start = _import_3d().export_root(self._map_id()) / key
        return self._import("model", key, "Import edited mesh", "Wavefront OBJ (*.obj)", start)

    def import_model_texture(self, tag):
        idx = self._model_textures(tag)
        src = self.ui.pick_open(self, "Import edited texture", str(_import_3d().export_root(self._map_id()) / "textures"),
                                "PNG image (*.png)")
        if not src:
            return None
        stem = Path(src).stem
        if stem.rsplit("_", 1)[-1] not in {str(i) for i in idx}:
            self.ui.error(self, "Import failed", f"'{Path(src).name}' is not one of this model's textures.\n\nKeep the exported file "
                          f"name (<name>_<number>.png); this model uses numbers: {', '.join(map(str, idx)) or 'none'}.")
            return None
        try:
            dest = _import_3d().import_files(self._map_id(), "texture", stem, Path(src), enable=True)
        except ValueError as error:
            self.ui.error(self, "Import failed", str(error))
            return None
        self._after_override_change(texture=True)
        self.say(f"Imported {Path(src).name}. The game still uses the original until you press Apply now.", 15000)
        return dest

    def set_override(self, kind, key, on):
        _import_3d().set_override(self._map_id(), kind, key, bool(on))
        self._after_override_change(texture=kind == "texture")
        self.say(f"{'Using' if on else 'Not using'} the imported {kind if kind != 'bsp' else 'map mesh'} {key}. "
                 "Press Apply now to rebuild the game files.", 12000)

    def revert_model(self, tag):
        info = self._export_info(tag)
        I3 = _import_3d()
        if info is not None and self._override_state("model", f"{info[0]}/{info[1]}")[0]:
            I3.clear_override(self._map_id(), "model", f"{info[0]}/{info[1]}")
        for stem in self._texture_overrides(tag):
            I3.clear_override(self._map_id(), "texture", stem)
        self._after_override_change(texture=True)
        self.say("Reverted to the original. Press Apply now to restore the game files.", 12000)

    def _run_commands(self, title, commands, body=None):
        """Rebuild through the converters with the editor's files released; the editor re-reads assets afterwards."""
        body = body or (f"This rebuilds {title} in assets_build from your imported files "
                        f"(or from the original data when you reverted).\n\n{self.IMPORT_NOTE}")
        if not self.ui.confirm(self, "Apply now", body, "Apply", "Cancel"):
            return False
        root = self.catalog.paths.root
        release = getattr(self.catalog, "release_files", None)
        if release:
            release()
        ok, output = True, ""
        for argv in commands:
            ok, output = self.ui.run_command(self, "Applying " + title, argv, root)
            self.log(" ".join(map(str, argv)) + "\n" + output)
            if not ok:
                break
        self.state.reload()
        if ok:
            self.say(f"Applied: {title}", 15000)
        else:
            self.ui.error(self, "Apply failed", f"The rebuild of {title} failed.", output)
        return ok

    def apply_model(self, tag):
        info = self._export_info(tag)
        I3, map_id = _import_3d(), self._map_id()
        cmds = []
        if info is not None and self._override_state("model", f"{info[0]}/{info[1]}")[0]:
            cmds.append(I3.apply_command(map_id, "model", f"{info[0]}/{info[1]}", tag_index=int(tag)))
        for stem in self._texture_overrides(tag):
            cmds.append(I3.apply_command(map_id, "texture", stem, tag_index=int(stem.rsplit("_", 1)[-1])))
        if not cmds:
            self.say("Nothing imported for this model.")
            return False
        return self._run_commands(f"{info[1] if info else tag}", cmds)

    def _fill_map_import_menu(self):
        m = self.menu_map_import
        m.clear()
        m.setToolTipsVisible(True)
        short = self._current_bsp_name() if self.state is not None else None
        m.setToolTip(self.IMPORT_NOTE)
        a = m.addAction("Import edited map mesh (OBJ)...")
        a.setEnabled(short is not None)
        if short is None:
            return
        a.triggered.connect(self.slot(lambda: self._import("bsp", short, "Import edited map mesh", "Wavefront OBJ (*.obj)",
                                                           _import_3d().export_root(self._map_id()) / "level" / short)))
        have, on = self._override_state("bsp", short)
        if have:
            u = m.addAction("Use imported map mesh")
            u.setCheckable(True)
            u.setChecked(on)
            u.triggered.connect(self.slot(self.set_override, "bsp", short, not on))
            r = m.addAction("Revert to original")
            r.triggered.connect(self.slot(lambda: (_import_3d().clear_override(self._map_id(), "bsp", short),
                                                   self.say("Reverted. Press Apply now to restore the game files."))))
            ap = m.addAction("Apply now (rebuild this map)")
            ap.setToolTip(self.IMPORT_NOTE)
            ap.triggered.connect(self.slot(lambda: self._run_commands(
                f"map {short}", [_import_3d().apply_command(self._map_id(), "bsp", short)])))

    OUTLINER_DIGITS = tuple(getattr(Qt, f"Key_{i}") for i in range(1, 10))

    def eventFilter(self, obj, event):
        if obj is self.outliner.tree and event.type() == QEvent.KeyPress:
            key, mods = event.key(), event.modifiers()
            if key == Qt.Key_Delete and not mods & ~Qt.KeypadModifier:
                self.remove_selection()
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

    def _pilot_key_state(self):
        """The CameraState of the key the user clicked, while the playhead is still where that click put it (any other tick looks through the timeline again)."""
        key = getattr(self, "_pilot_key", None)
        s = self.state
        if key is None or s is None or int(s.tick) != key[2]:
            self._pilot_key = None
            return None
        return s.camera_key_state(key[0], key[1])

    def _look_through(self):
        cam = self._pilot_key_state() or self.state.camera_at_tick()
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
    p.add_argument("--map", help="start on this map (an assets_build/<id> folder; default: the last one used, else a10)")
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


def check_install(workspace=None, map_id=None) -> int:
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
    maps = [map_id] if map_id else None
    if maps is None:
        try:
            from . import paths as P
            maps = P.available_maps(P.workspace_root(workspace)) or [DEFAULT_MAP]
        except Exception:   # noqa: BLE001
            maps = [DEFAULT_MAP]
        if DEFAULT_MAP not in maps:
            maps = [DEFAULT_MAP] + list(maps)    # a10 missing is still reported, with its build commands
    code = 0
    for m in maps:
        try:
            cat = Catalog.open(workspace, map_id=m)
        except AssetsMissing as error:
            print(f"[{m}] " + str(error))
            code = 2 if m == DEFAULT_MAP or map_id else code
            continue
        print(f"[{m}] assets ok: {len(cat.models)} models, {len(cat.bsp_names)} BSPs, scenes {', '.join(cat.scenes) or 'none'}")
        for w in cat.warnings:
            print("note: " + w)
    return code


def install_quiet_children() -> bool:
    """#322: the editor runs under pythonw (no console), so every console program a Bake card starts (python bake workers, git, the launcher's helpers) would flash a terminal
    window and take the focus. tools/quiet_proc.py install() makes every child start with CREATE_NO_WINDOW (nothing when a console exists, e.g. a terminal run). Loaded by path
    like the launcher does. True when it patched Popen now."""
    import importlib.util
    path = ROOT / "tools" / "quiet_proc.py"
    if not path.is_file():
        return False
    spec = importlib.util.spec_from_file_location("dce_quiet_proc", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return bool(module.install())


def main(argv=None) -> int:
    args = parse_args(sys.argv[1:] if argv is None else argv)
    if args.check:
        return check_install(args.workspace, args.map)
    install_quiet_children()   # before any helper child exists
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
    map_id = args.map or str(settings.value("last_map") or DEFAULT_MAP)
    for attempt in ([map_id] if map_id == DEFAULT_MAP or args.map else [map_id, DEFAULT_MAP]):   # a vanished last map falls back to a10
        try:
            catalog, error = Catalog.open(args.workspace, map_id=attempt), None
            break
        except AssetsMissing as e:
            error = e
        except Exception as e:   # noqa: BLE001 - damaged asset file: show it in the window, not as a traceback
            error = e
    win = MainWindow(catalog, error=error, project_dir=args.project_dir, settings=settings, scene=args.scene,
                     force_fallback=args.fallback_viewport, workspace=args.workspace)
    win._wanted_map = map_id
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
