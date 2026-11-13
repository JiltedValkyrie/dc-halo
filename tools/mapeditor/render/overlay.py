"""2D overlay drawn with QPainter over the GL image: labels, selection bounds ticks, marquee, letterbox frame, speed chip.

Used by the live viewport (painter on the widget, logical pixels) and by the snapshot tool (painter on a QImage). No GL bitmap
fonts: all text is QPainter text. `scale` converts the renderer's device pixels to the painter's coordinates (1 / devicePixelRatio).
"""
import numpy as np

from .geometry import BOX_EDGES

SELECT = (255, 140, 13)
HOVER = (255, 235, 140)
NO_CARD = (255, 120, 108)
MAX_LABELS = 120


def _qt():
    from PySide6.QtCore import QPointF, QRectF, Qt
    from PySide6.QtGui import QBrush, QColor, QFont, QFontMetricsF, QPainter, QPen, QPolygonF
    return QPointF, QRectF, Qt, QBrush, QColor, QFont, QFontMetricsF, QPainter, QPen, QPolygonF


def badge(entity):
    return "CARD" if entity.shown_as == "card" else "MODEL"


def _fallback(rec):
    """A Card request the game cannot meet and answers with the model (see Renderer._card_verdict)."""
    return rec.note.startswith("falls back")


def _alert(rec):
    return rec.kind == "nocard" or _fallback(rec)


def _gameplay(rec):
    return rec.entity.source == "gameplay" and getattr(rec.entity, "marker", None) is not None


def _label_text(rec):
    e = rec.entity
    if _gameplay(rec):
        return f"{e.label}  [{e.marker.text}{', REMOVED' if e.disabled else ''}]"
    if getattr(rec, "ghost", False) or e.disabled:
        return f"{e.label}  [REMOVED]"      # removed from the game: drawn as a ghost so it can be found and put back
    if _fallback(rec):
        return f"{e.label}  [CARD -> MODEL]"
    if rec.kind == "card" and rec.note:
        return f"{e.label}  [CARD, static idle view]"
    low = isinstance(rec.gkey, tuple) and len(rec.gkey) == 4 and rec.gkey[3] == 1
    return f"{e.label}  [{badge(e)}{', LOW DETAIL' if low else ''}{', NOT AUTOMATIC' if e.script_created else ''}{', NOT DRAWN' if getattr(e, 'draw_off', False) else ''}]"   # #121: OpenCE skips it at load


def _draw_label(p, anchor, text, color, dim=False):
    QPointF, QRectF, Qt, QBrush, QColor, QFont, QFontMetricsF, QPainter, QPen, QPolygonF = _qt()
    fm = QFontMetricsF(p.font())
    w = fm.horizontalAdvance(text) + 12
    h = fm.height() + 6
    x, y = anchor
    rect = QRectF(x - w / 2, y - h - 10, w, h)
    p.setPen(Qt.NoPen)
    p.setBrush(QBrush(QColor(12, 14, 18, 150 if dim else 215)))
    p.drawRoundedRect(rect, 4, 4)
    p.setPen(QPen(QColor(*color, 200 if dim else 255)))
    p.drawText(rect, Qt.AlignCenter, text)


def _draw_readout(painter, lines, left, bottom, QFont, QFontMetricsF, QRectF, QBrush, QColor, Qt):
    """Camera / object / surface world positions (readout.py), small and quiet at the bottom left; monospace so the numbers line up."""
    font = QFont("Consolas")
    font.setStyleHint(QFont.Monospace)
    font.setPointSizeF(8.5)
    painter.setFont(font)
    fm = QFontMetricsF(font)
    w = max(fm.horizontalAdvance(t) for t in lines) + 16
    h = fm.height() * len(lines) + 10
    rect = QRectF(left, bottom - h, w, h)
    painter.setPen(Qt.NoPen)
    painter.setBrush(QBrush(QColor(12, 14, 18, 150)))
    painter.drawRoundedRect(rect, 4, 4)
    painter.setPen(QColor(205, 210, 220, 230))
    for i, t in enumerate(lines):
        painter.drawText(rect.left() + 8, rect.top() + 5 + fm.ascent() + i * fm.height(), t)


def _draw_cost(painter, lines, right, top, QFont, QFontMetricsF, QRectF, QBrush, QColor, Qt, heavy):
    """The view-cost readout (viewstats.py), top right of the picture: small, monospace, red heading when the view is over the 6,000-triangle budget."""
    font = QFont("Consolas")
    font.setStyleHint(QFont.Monospace)
    font.setPointSizeF(8.5)
    painter.setFont(font)
    fm = QFontMetricsF(font)
    w = max(fm.horizontalAdvance(t) for t in lines) + 16
    h = fm.height() * len(lines) + 10
    rect = QRectF(right - w, top, w, h)
    painter.setPen(Qt.NoPen)
    painter.setBrush(QBrush(QColor(12, 14, 18, 150)))
    painter.drawRoundedRect(rect, 4, 4)
    for i, t in enumerate(lines):
        painter.setPen(QColor(255, 140, 110, 240) if heavy and i in (1, 4) else QColor(205, 210, 220, 230) if i else QColor(150, 200, 255, 235))
        painter.drawText(rect.left() + 8, rect.top() + 5 + fm.ascent() + i * fm.height(), t)


def draw_overlay(painter, renderer, camera, width, height, viewport=None, scale=1.0, hover_key=None, marquee=None,
                 letterbox=False, speed_text=None, game_view=False, pilot_text=None, readout_lines=None):
    """Paint the overlay. width/height are the renderer's device pixels; `marquee` is (x0, y0, x1, y1) in painter coordinates."""
    QPointF, QRectF, Qt, QBrush, QColor, QFont, QFontMetricsF, QPainter, QPen, QPolygonF = _qt()
    painter.save()
    painter.setRenderHint(QPainter.Antialiasing, True)
    painter.setRenderHint(QPainter.TextAntialiasing, True)
    font = QFont(painter.font())
    font.setPointSizeF(max(8.0, font.pointSizeF() if font.pointSizeF() > 0 else 9.0))
    painter.setFont(font)
    vx, vy, vw, vh = viewport if viewport else (0, 0, width, height)
    if letterbox:
        top = (height - vy - vh) * scale
        r = QRectF(vx * scale, top, vw * scale, vh * scale)
        painter.setPen(QPen(QColor(255, 255, 255, 70), 1))
        painter.setBrush(Qt.NoBrush)
        painter.drawRect(r)
        painter.setPen(QColor(230, 230, 235, 200))
        painter.drawText(QPointF(r.left() + 10, r.top() + 20), pilot_text or "CINEMATIC CAMERA  4:3  640x480")
    if readout_lines:
        _draw_readout(painter, readout_lines, vx * scale + 12, (height - vy) * scale - 12, QFont, QFontMetricsF, QRectF, QBrush, QColor, Qt)
    if renderer.show.get("cost") and not game_view and (letterbox or renderer.bsp is not None or renderer.entities):
        stats = renderer.view_cost(camera)
        _draw_cost(painter, stats.lines(), (vx + vw) * scale - 12, (height - vy - vh) * scale + (30 if letterbox else 12), QFont, QFontMetricsF, QRectF, QBrush, QColor, Qt, stats.heavy)
    if game_view:
        painter.restore()
        return
    show = renderer.show
    selection = set(renderer.selection)
    labels = show.get("labels", "selected")
    boxes_keys = set(selection)
    if hover_key:
        boxes_keys.add(hover_key)
    want = None
    gameplay_recs = [r for r in renderer.recs if _gameplay(r)]
    if labels == "all" or show.get("bounds"):
        want = None            # all entities
    else:
        want = set(boxes_keys) | {r.entity.key for r in renderer.recs if _alert(r) and not r.entity.context}
        want |= {r.entity.key for r in gameplay_recs if r.kind == "volume" or r.entity.marker.points}
    info = renderer.screen_boxes(camera, width, height, viewport, keys=want)
    # gameplay layers: trigger volumes as wireframe boxes, spawn waypoints as polylines (always, these have no GL mesh)
    for r in gameplay_recs:
        key = r.entity.key
        mk = r.entity.marker
        is_sel, is_hover = key in selection, key == hover_key
        color = SELECT if is_sel else HOVER if is_hover else mk.color
        if r.kind == "volume" and key in info and info[key]["ok"].all():
            c = info[key]["corners"] * scale
            painter.setPen(QPen(QColor(*color, 235 if is_sel or is_hover else 120), 2.0 if is_sel else 1.0))
            for a, b in BOX_EDGES:
                painter.drawLine(QPointF(*c[a]), QPointF(*c[b]))
            if is_sel:
                painter.setBrush(QBrush(QColor(*color, 28)))
                painter.setPen(Qt.NoPen)
                painter.drawPolygon(QPolygonF([QPointF(*c[i]) for i in (0, 1, 3, 2)]))
                painter.setBrush(Qt.NoBrush)
        if mk.points:
            pts = renderer.project(camera, [r.entity.position, *mk.points], width, height, viewport)
            if (pts[:, 2] > 1e-4).all():
                painter.setPen(QPen(QColor(*color, 220 if is_sel or is_hover else 140), 2.0 if is_sel else 1.2, Qt.DashLine))
                for i in range(len(pts) - 1):
                    painter.drawLine(QPointF(pts[i, 0] * scale, pts[i, 1] * scale), QPointF(pts[i + 1, 0] * scale, pts[i + 1, 1] * scale))
                painter.setPen(Qt.NoPen)
                painter.setBrush(QBrush(QColor(*color, 200)))
                for i in range(1, len(pts)):
                    painter.drawEllipse(QPointF(pts[i, 0] * scale, pts[i, 1] * scale), 3.0, 3.0)
                painter.setBrush(Qt.NoBrush)
    # bounds boxes of everything (dim) when asked
    if show.get("bounds"):
        pen = QPen(QColor(150, 190, 255, 70), 1)
        painter.setPen(pen)
        for key, d in list(info.items())[:400]:
            if key in selection or not d["ok"].all():
                continue
            c = d["corners"] * scale
            for a, b in BOX_EDGES:
                painter.drawLine(QPointF(*c[a]), QPointF(*c[b]))
    # selection ticks (UE style corner brackets) in orange; hover in pale yellow
    for key, d in info.items():
        is_sel = key in selection
        if not (is_sel or key == hover_key) or not d["ok"].all():
            continue
        color = SELECT if is_sel else HOVER
        painter.setPen(QPen(QColor(*color, 235), 2.0, Qt.SolidLine, Qt.RoundCap))
        c = d["corners"] * scale
        for a, b in BOX_EDGES:
            seg = c[b] - c[a]
            length = float(np.hypot(*seg))
            if length < 1.0:
                continue
            tick = min(max(length * 0.22, 5.0), 26.0)
            u = seg / length
            painter.drawLine(QPointF(*c[a]), QPointF(*(c[a] + u * tick)))
            painter.drawLine(QPointF(*c[b]), QPointF(*(c[b] - u * tick)))
    # labels
    visible = [(key, d) for key, d in info.items() if d["front"]]
    cam_pos = np.asarray(camera.position, np.float64)
    if labels == "all":
        visible.sort(key=lambda kd: float(np.linalg.norm(kd[1]["rec"].centre - cam_pos)))
        shown = visible[:MAX_LABELS]
    elif labels == "off":
        shown = [(k, d) for k, d in visible if _alert(d["rec"])]
    else:
        shown = [(k, d) for k, d in visible if k in boxes_keys or _alert(d["rec"])]
        # a trigger volume is just a wireframe: name it by default (markers and spawns get labels on hover / selection / L)
        shown += [(k, d) for k, d in visible if k not in boxes_keys and _gameplay(d["rec"]) and d["rec"].kind == "volume"][:MAX_LABELS]
    placed = []
    for key, d in shown:
        rec = d["rec"]
        ax, ay = d["anchor"][0] * scale, d["top"][1] * scale
        if rec.kind == "nocard":
            text = f"NO CARD  {rec.entity.label}"
            color = NO_CARD
        elif _fallback(rec):
            text = _label_text(rec)
            color = NO_CARD
        else:
            text = _label_text(rec)
            color = SELECT if key in selection else HOVER if key == hover_key else \
                (rec.entity.marker.color if _gameplay(rec) else (225, 230, 240))
        # skip a label that would sit on one already placed (all-labels mode)
        if labels == "all" and key not in boxes_keys and any(abs(ax - px) < 60 and abs(ay - py) < 16 for px, py in placed):
            continue
        placed.append((ax, ay))
        _draw_label(painter, (ax, ay), text, color, dim=(labels == "all" and key not in boxes_keys))
    # marquee
    if marquee is not None:
        x0, y0, x1, y1 = marquee
        r = QRectF(QPointF(min(x0, x1), min(y0, y1)), QPointF(max(x0, x1), max(y0, y1)))
        painter.setPen(QPen(QColor(255, 170, 60, 230), 1, Qt.DashLine))
        painter.setBrush(QBrush(QColor(255, 150, 40, 36)))
        painter.drawRect(r)
    # count of the selection
    if len(selection) > 1:
        painter.setPen(QColor(255, 190, 110))
        painter.drawText(QPointF(12, 22 + (20 if letterbox else 0)), f"{len(selection)} selected")
    if speed_text:
        fm = QFontMetricsF(painter.font())
        w = fm.horizontalAdvance(speed_text) + 16
        r = QRectF(vx * scale + vw * scale - w - 12, (height - vy) * scale - 34, w, 24)
        painter.setPen(Qt.NoPen)
        painter.setBrush(QBrush(QColor(12, 14, 18, 190)))
        painter.drawRoundedRect(r, 5, 5)
        painter.setPen(QColor(235, 238, 245))
        painter.drawText(r, Qt.AlignCenter, speed_text)
    painter.restore()
