"""ViewportWidget: the map editor's 3D view (QOpenGLWidget, OpenGL 3.3 core) with Unreal Engine 5 navigation.

Navigation (camera maths lives in camera.py; this file only turns Qt events into calls, see docs/DCE_MAP_EDITOR.md):
  RMB held   fly: cursor hidden and wrapped, mouse looks, W/S/A/D move, E/Space up, Q/C down, Shift x4, wheel = speed 1..8, Esc cancels
  RMB click  (pressed and released without moving the mouse, a key or the wheel, as UE5): the camera goes back to where it was,
             the thing under the cursor is selected (unless it already is) and contextMenuRequested asks the window for a menu
  no RMB     wheel dolly, MMB pan, LMB drag = yaw + forward/back, Alt+LMB orbit, Alt+RMB dolly, Alt+MMB pan
  selection  click, Ctrl+click toggles, Shift+click adds, click empty clears, Ctrl+A all, Ctrl+Alt+LMB drag (or B tool + LMB drag) marquee
  keys       F focus selection, Home frame all, Ctrl+1..9 store bookmark, 1..9 jump, B box tool, G game view, L cycles labels
             (off / selected+hovered / all); Ctrl+C copies the position readout; double click focuses
Hotkeys fire while the viewport has keyboard focus (it takes it on every mouse press); the window forwards the same keys from the
outliner through hotkey(), so 'pick a row, press F' works. G, L and B report through gameViewChanged / labelsModeChanged /
boxToolChanged so the menu and toolbar mirror them; F with nothing drawn to frame emits frameFailed.
"""
import math
import time

import numpy as np
from PySide6.QtCore import QPoint, QPointF, Qt, QTimer, Signal
from PySide6.QtGui import QCursor, QGuiApplication, QPainter
from PySide6.QtOpenGLWidgets import QOpenGLWidget

from . import readout
from .camera import EditorCamera
from .render import make_surface_format
from .render.geometry import letterbox_rect
from .render.overlay import draw_overlay

DRAG_THRESHOLD = 4          # logical pixels before a LMB press becomes a camera drag or a marquee instead of a click
HOVER_DELAY_MS = 28
ANIM_SECONDS = 0.28
DIGIT_KEYS = {getattr(Qt, f"Key_{i}"): i for i in range(1, 10)}
FLY_KEYS = {Qt.Key_W: "w", Qt.Key_A: "a", Qt.Key_S: "s", Qt.Key_D: "d", Qt.Key_Q: "q", Qt.Key_E: "e", Qt.Key_C: "c",
            Qt.Key_Space: "space", Qt.Key_Shift: "shift"}


def _lerp_angle(a, b, t):
    d = (b - a + math.pi) % (2 * math.pi) - math.pi
    return a + d * t


class ViewportWidget(QOpenGLWidget):
    selectionChanged = Signal(object)        # set[str] of entity keys, emitted ONLY by user interaction
    entityDoubleClicked = Signal(str)
    statusMessage = Signal(str)              # hover info / fps / camera speed
    frameFailed = Signal()                   # F / frame_selection had nothing visible to frame (the window explains why)
    gameViewChanged = Signal(bool)           # G or set_game_view: the window mirrors it in the View menu
    labelsModeChanged = Signal(str)          # L: 'off' | 'selected' | 'all'
    boxToolChanged = Signal(bool)            # B
    contextMenuRequested = Signal(object, object)   # (global QPoint, key under the cursor or None): a right click without a drag
    hoverChanged = Signal(object)            # key under the cursor or None
    moveSkullRequested = Signal(object)      # K over the view: the (origin, direction) world ray under the cursor

    last_context_ray = None                  # the world ray of the last right click (see _context_click)

    def __init__(self, parent=None, catalog=None):
        super().__init__(parent)
        from .render.renderer import Renderer
        self.setFormat(make_surface_format())
        self.setFocusPolicy(Qt.ClickFocus)
        self.setMouseTracking(True)
        self.setMinimumSize(320, 200)
        self.renderer = Renderer()
        self.camera = EditorCamera(position=(-8.0, -6.0, 4.0), yaw=math.radians(35.0), pitch=math.radians(-18.0))
        self.camera.look_at((0.0, 0.0, 1.0))
        self.catalog = None
        self._entities = []
        self._keys = set()                   # held fly keys (lowercase names)
        self._flying = False
        self._fly_center = QPoint()
        self._fly_anchor = QPoint()
        self._fly_press = QPointF()
        self._fly_moved = 0.0                # mouse travel while the right button is held (logical pixels)
        self._fly_used = False               # the right button flew (moved, a fly key, the wheel): no context menu on release
        self._wheel_accum = 0.0
        self._drag = None                    # None | 'click' | 'nav' | 'orbit' | 'dolly' | 'pan' | 'marquee'
        self._press = QPointF()
        self._last = QPointF()
        self._press_mods = Qt.NoModifier
        self._press_button = Qt.NoButton
        self._marquee = None
        self._box_tool = False
        self._game_view = False
        self._hover = None
        self._click_hit = None                # (entity key or None, world point or None) of the last left click: the readout's surface line
        self._mouse_pos = None
        self._skip_release_click = False
        self._touched = False                # the user (or a caller) positioned the camera: no auto framing any more
        self._pilot_state = None
        self._pilot_cam = EditorCamera(aspect=4.0 / 3.0)
        self._anim = None
        self._speed_until = 0.0
        self._last_status = 0.0
        self._frames = 0
        self._fps_time = time.perf_counter()
        self._last_tick = time.perf_counter()
        self._timer = QTimer(self)
        self._timer.setInterval(16)
        self._timer.setTimerType(Qt.PreciseTimer)
        self._timer.timeout.connect(self._on_timer)
        self._hover_timer = QTimer(self)
        self._hover_timer.setSingleShot(True)
        self._hover_timer.setInterval(HOVER_DELAY_MS)
        self._hover_timer.timeout.connect(self._do_hover)
        if catalog is not None:
            self.set_catalog(catalog)

    # ------------------------------------------------------------------------------------------------ content API
    def set_catalog(self, catalog):
        self.catalog = catalog
        self.renderer.set_catalog(catalog)
        self.update()

    def set_environment(self, bsp_data_or_None):
        self.renderer.set_environment(bsp_data_or_None)
        self._auto_frame()
        self.update()

    def set_entities(self, entities):
        self._entities = list(entities)
        self.renderer.set_entities(self._entities)
        keys = {e.key for e in self._entities}
        if self._hover not in keys:
            self._hover = None
            self.renderer.set_hover(None)
        self._auto_frame()
        self.update()

    def set_selection(self, keys):
        """Replace the selection (no signal: the caller owns it)."""
        self.renderer.set_selection(set(keys))
        self.update()

    def selection(self):
        return set(self.renderer.selection)

    def set_view_mode(self, mode):
        self.renderer.set_view_mode(mode)
        self.update()

    def set_show(self, *, grid=True, bsp=True, labels=True, bounds=False, cards_as_cards=True, **extra):
        self.renderer.set_show(grid=grid, bsp=bsp, labels=labels, bounds=bounds, cards_as_cards=cards_as_cards, **extra)
        self.update()

    def set_show_options(self, **kw):
        """Change only the named show options (set_show resets the unnamed ones to their defaults)."""
        self.renderer.set_show(**kw)
        self.update()

    def invalidate_assets(self):
        """Re-upload everything the catalog provides (call after Catalog.reload(), e.g. when a card finished baking)."""
        if self.renderer.ready and self.isValid():
            self.makeCurrent()
            try:
                self.renderer.invalidate()
            finally:
                self.doneCurrent()
        self.update()

    def frame_selection(self):
        """Frame the selection (F). -> False when nothing selected is drawn right now (frameFailed tells the window)."""
        b = self.renderer.entity_bounds(self.renderer.selection) if self.renderer.selection else None
        if b is None:
            self.frameFailed.emit()
            return False
        self._frame(b)
        return True

    def set_game_view(self, on):
        """Game view (G): the renderer hides the grid, labels and overlays itself (render/renderer.py, render/overlay.py)."""
        on = bool(on)
        if on != self._game_view:
            self._game_view = on
            self.gameViewChanged.emit(on)
        self.update()

    def set_box_tool(self, on):
        on = bool(on)
        if on != self._box_tool:
            self._box_tool = on
            self.setCursor(Qt.CrossCursor if on else Qt.ArrowCursor)
            self.boxToolChanged.emit(on)
        self.statusMessage.emit("Box select tool " + ("on: drag with the left button to select a region" if on else "off"))

    def set_texture_source(self, source):
        """'pak' (the Dreamcast's own textures, the default) or 'auto' (the full-resolution exports where there are any)."""
        self.renderer.set_show(texture_source=source)
        self.update()

    def set_labels_mode(self, mode):
        self.renderer.set_show(labels=mode)
        self.labelsModeChanged.emit(self.renderer.show["labels"])
        self.update()

    def frame_all(self):
        b = self.renderer.scene_bounds()
        if b is not None:
            self._frame(b)

    def look_through(self, camera_state_or_None):
        """Pilot the cinematic camera (read-only, 4:3 letterbox like the Dreamcast's 640x480); None returns to the editor camera."""
        self._pilot_state = camera_state_or_None
        if camera_state_or_None is not None:
            if self._flying:
                self._end_fly(cancel=False)
            self._pilot_cam.aspect = 4.0 / 3.0
            self._pilot_cam.apply_camera_state(camera_state_or_None, "port")
        self.update()

    def camera_state(self):
        return self.camera.state()

    def set_camera_state(self, s):
        self.camera.set_state(s)
        self._touched = True
        self.update()

    def grab_png(self, path):
        """Save what the view shows to a PNG (works for a widget that has never been shown: falls back to an offscreen render)."""
        image = None
        try:
            if self.isValid():
                image = self.grabFramebuffer()
        except Exception:  # noqa: BLE001
            image = None
        if image is None or image.isNull():
            image = self._grab_offscreen()
        return image.save(str(path))

    def _grab_offscreen(self):
        from .snapshot import OffscreenGL, render_image
        from .render.renderer import Renderer
        w = max(int(self.width() * self.devicePixelRatioF()), 64)
        h = max(int(self.height() * self.devicePixelRatioF()), 64)
        with OffscreenGL():
            r = Renderer()
            r.initialize()
            r.set_catalog(self.catalog)
            r.set_environment(self.renderer.bsp)
            r.set_entities(self._entities)
            r.set_selection(self.renderer.selection)
            r.set_view_mode(self.renderer.mode)
            r.show.update(self.renderer.show)
            r.exposure, r.bsp_floor = self.renderer.exposure, self.renderer.bsp_floor
            r.set_show(texture_source=self.renderer.texture_source)
            cam = self._active_camera()
            cam.aspect = w / h
            viewport = letterbox_rect(w, h) if self._pilot_state is not None else None
            image = render_image(r, cam, (w, h), viewport, True, self._hover, self._pilot_state is not None,
                                  readout_lines=self.readout_lines())
            r.dispose()
        return image

    # ------------------------------------------------------------------------------------------------ picking API
    def _device(self, x, y):
        d = self.devicePixelRatioF()
        return x * d, y * d

    def _size_px(self):
        d = self.devicePixelRatioF()
        return max(int(round(self.width() * d)), 1), max(int(round(self.height() * d)), 1)

    def _viewport_rect(self):
        w, h = self._size_px()
        return letterbox_rect(w, h) if self._pilot_state is not None else None

    def _active_camera(self):
        return self._pilot_cam if self._pilot_state is not None else self.camera

    def pick_key_at(self, x, y):
        """Entity key under the logical widget pixel (x, y) (y down), exact through occlusion, or None."""
        if not self.renderer.ready or not self.isValid():
            return None
        self.makeCurrent()
        try:
            px, py = self._device(x, y)
            w, h = self._size_px()
            key = self.renderer.pick(self._active_camera(), px, py, w, h, self._viewport_rect())
            if key is None:    # trigger volumes are wireframes outside the id buffer
                key = self.renderer.pick_volume(self._active_camera(), px, py, w, h, self._viewport_rect())
            return key
        finally:
            self.doneCurrent()

    def point_at(self, x, y):
        """World point on whatever is drawn under the logical widget pixel (x, y) (the BSP or an entity, from the id pass depth), or None for sky."""
        if not self.renderer.ready or not self.isValid():
            return None
        self.makeCurrent()
        try:
            px, py = self._device(x, y)
            w, h = self._size_px()
            p = self.renderer.depth_point(self._active_camera(), px, py, w, h, self._viewport_rect())
            return None if p is None else tuple(float(v) for v in p)
        finally:
            self.doneCurrent()

    def readout_lines(self):
        """The camera / selected object / clicked surface lines (readout.py): game world units, always shown."""
        sel = [r.entity for r in (self.renderer.rec_by_key.get(k) for k in self.renderer.selection) if r is not None]
        return readout.lines(self._active_camera(), sel[0] if len(sel) == 1 else None, self._click_hit)

    def readout_text(self):
        return "\n".join(self.readout_lines())

    def ray_at(self, x, y):
        """(origin, unit direction) in world space of the logical widget pixel (x, y), or None."""
        try:
            px, py = self._device(x, y)
            w, h = self._size_px()
            return self._active_camera().screen_ray(px, py, w, h)
        except Exception:   # noqa: BLE001
            return None

    def keys_in_rect(self, x0, y0, x1, y1):
        """Keys of entities visible inside a logical-pixel rectangle (the marquee)."""
        if not self.renderer.ready or not self.isValid():
            return set()
        self.makeCurrent()
        try:
            a = self._device(x0, y0)
            b = self._device(x1, y1)
            w, h = self._size_px()
            return self.renderer.pick_rect(self._active_camera(), a[0], a[1], b[0], b[1], w, h, self._viewport_rect())
        finally:
            self.doneCurrent()

    # ------------------------------------------------------------------------------------------------ GL
    def initializeGL(self):
        self.renderer.initialize()
        self.context().aboutToBeDestroyed.connect(self._cleanup_gl)
        self.statusMessage.emit(self.renderer.gl_info)

    def _cleanup_gl(self):
        self.makeCurrent()
        try:
            self.renderer.dispose()
        finally:
            self.doneCurrent()

    def resizeGL(self, w, h):
        d = self.devicePixelRatioF()
        self.camera.set_viewport(w * d, h * d)

    def paintGL(self):
        w, h = self._size_px()
        cam = self._active_camera()
        pilot = self._pilot_state is not None
        viewport = letterbox_rect(w, h) if pilot else None
        if not pilot:
            cam.set_viewport(w, h)
        self.renderer.set_show(game_view=self._game_view)
        self.renderer.pilot = pilot
        self.renderer.render(cam, self.defaultFramebufferObject(), w, h, viewport)
        painter = QPainter(self)
        speed = None
        if time.perf_counter() < self._speed_until and not pilot:
            speed = f"Camera speed {self.camera.speed_level}  (x{self.camera.speed_scalar:.2f})  {self.camera.speed:.1f} wu/s"
        draw_overlay(painter, self.renderer, cam, w, h, viewport, 1.0 / self.devicePixelRatioF(), self._hover,
                     self._marquee_in_painter_coords(), pilot, speed, self._game_view,
                     readout_lines=self.readout_lines())
        painter.end()
        self._frames += 1
        now = time.perf_counter()
        if now - self._fps_time > 1.0 and self._flying:
            self.statusMessage.emit(f"{self._frames / (now - self._fps_time):.0f} fps  {self.renderer.stats.get('ms', 0):.1f} ms  "
                                    f"speed {self.camera.speed_level} ({self.camera.speed:.1f} wu/s)")
        if now - self._fps_time > 1.0:
            self._frames, self._fps_time = 0, now
        if self.renderer.needs_redraw:
            QTimer.singleShot(0, self.update)

    def _marquee_in_painter_coords(self):
        return self._marquee

    # ------------------------------------------------------------------------------------------------ camera helpers
    def _auto_frame(self):
        if not self._touched:
            b = self.renderer.focus_bounds()
            if b is not None:
                c, r = b
                self.camera.frame_bounds(c, r, 1.15)

    def _frame(self, bounds, animate=True):
        centre, radius = bounds
        self._touched = True
        if self._pilot_state is not None:
            return
        target = EditorCamera(position=self.camera.position, yaw=self.camera.yaw, pitch=self.camera.pitch, fov=self.camera.fov,
                              aspect=self.camera.aspect)
        target.frame_bounds(centre, radius)
        self._animate_to(target.position, centre, animate)

    def _reseed_pivot(self):
        """Pivot = what the screen centre looks at (depth of the id pass), else straight ahead at the old distance clamped to the
        scene size. Wheel dolly no longer needs it; pan, Alt+LMB orbit and Alt+RMB do."""
        cam = self.camera
        bounds = self.renderer.scene_bounds()
        if bounds is not None:
            cam.pivot_limit = max(bounds[1], 1.0)
        point = None
        if self.renderer.ready and self.isValid() and self._pilot_state is None:
            self.makeCurrent()
            try:
                w, h = self._size_px()
                point = self.renderer.depth_point(cam, w / 2.0, h / 2.0, w, h)
            except Exception:  # noqa: BLE001 - a failed depth read only costs the nicer pivot
                point = None
            finally:
                self.doneCurrent()
        if point is not None and float(np.dot(point - cam.position, cam.forward())) > cam.min_pivot_distance:
            cam.set_pivot(point)
        else:
            cam.reseed_pivot()

    def _animate_to(self, position, pivot, animate=True):
        if not animate:
            self.camera.position = np.array(position, np.float64)
            self.camera.set_pivot(pivot)
            self.update()
            return
        self._anim = [0.0, np.array(self.camera.position), np.array(position, np.float64), np.array(pivot)]
        self._ensure_timer()

    def _ensure_timer(self):
        if not self._timer.isActive():
            self._last_tick = time.perf_counter()
            self._timer.start()

    def advance(self, dt):
        """Advance the fly and any camera animation by dt seconds (the 60 Hz timer calls this; tests call it directly)."""
        moved = False
        if self._flying:
            moved |= self.camera.update(dt, self._keys)
        if self._anim is not None:
            self._anim[0] += dt
            elapsed, p0, p1, pivot = self._anim
            t = min(elapsed / ANIM_SECONDS, 1.0)
            e = 1.0 - (1.0 - t) ** 3
            self.camera.position = p0 + (p1 - p0) * e
            self.camera.set_pivot(pivot)
            moved = True
            if t >= 1.0:
                self._anim = None
        if moved:
            self._touched = True
            self.update()
        if not self._flying and self._anim is None:
            self._timer.stop()
        return moved

    def _on_timer(self):
        now = time.perf_counter()
        dt = now - self._last_tick
        self._last_tick = now
        self.advance(dt)

    # ------------------------------------------------------------------------------------------------ fly
    def _warp_cursor(self, global_point):
        QCursor.setPos(global_point)

    def _begin_fly(self, event):
        self.camera.begin_fly()
        self._flying = True
        self._touched = True
        self._anim = None
        self._set_shift(event.modifiers())
        self._fly_anchor = event.globalPosition().toPoint()
        self._fly_press = QPointF(event.position())
        self._fly_moved = 0.0
        self._fly_used = False
        self._fly_center = self.mapToGlobal(self.rect().center())
        self.setCursor(Qt.BlankCursor)
        self._warp_cursor(self._fly_center)
        self._ensure_timer()
        self._speed_until = time.perf_counter() + 1.2

    def _set_shift(self, modifiers):
        (self._keys.add if modifiers & Qt.ShiftModifier else self._keys.discard)("shift")

    def _end_fly(self, cancel=False):
        if not self._flying:
            return
        if cancel:
            self.camera.cancel_fly()
        else:
            self.camera.end_fly()
            self._reseed_pivot()                 # the old pivot is wherever the camera used to be
        self._flying = False
        self._keys.clear()
        self.unsetCursor()
        self._warp_cursor(self._fly_anchor)
        self.update()

    # ------------------------------------------------------------------------------------------------ mouse
    def mousePressEvent(self, event):
        self.setFocus(Qt.MouseFocusReason)
        if self._flying and event.button() != Qt.RightButton:
            event.accept()                      # while flying only the right button matters
            return
        mods = event.modifiers()
        button = event.button()
        pos = event.position()
        self._press, self._last = QPointF(pos), QPointF(pos)
        self._press_mods, self._press_button = mods, button
        self._skip_release_click = False
        alt = bool(mods & Qt.AltModifier)
        ctrl = bool(mods & Qt.ControlModifier)
        pilot = self._pilot_state is not None
        if button == Qt.RightButton:
            if pilot:
                return
            if alt:
                self._drag = "dolly"
                self._touched = True
                if not self.camera.pivot_valid():
                    self._reseed_pivot()
            else:
                self._begin_fly(event)
                self._drag = None
        elif button == Qt.MiddleButton:
            if not pilot:
                self._drag = "pan"
                self._touched = True
                if not self.camera.pivot_valid():
                    self._reseed_pivot()
        elif button == Qt.LeftButton:
            if alt and ctrl:
                self._drag = "marquee"
                self._marquee = (pos.x(), pos.y(), pos.x(), pos.y())
            elif alt:
                if not pilot:
                    self._drag = "orbit"
                    self._touched = True
                    b = self.renderer.entity_bounds(self.renderer.selection) if self.renderer.selection else None
                    if b is not None:
                        self.camera.set_pivot(b[0])
                    elif not self.camera.pivot_valid():
                        self._reseed_pivot()
            elif self._box_tool:
                self._drag = "marquee"
                self._marquee = (pos.x(), pos.y(), pos.x(), pos.y())
            else:
                self._drag = "click"
        event.accept()

    def mouseMoveEvent(self, event):
        pos = event.position()
        self._mouse_pos = QPointF(pos)
        if self._flying:
            self._set_shift(event.modifiers())
            g = event.globalPosition().toPoint()
            dx, dy = g.x() - self._fly_center.x(), g.y() - self._fly_center.y()
            if dx == 0 and dy == 0:
                return                      # the move our own cursor wrap produced
            self._fly_moved += abs(dx) + abs(dy)
            if self._fly_moved > DRAG_THRESHOLD:
                self._fly_used = True
            self.camera.look(dx, dy)
            self._warp_cursor(self._fly_center)
            self.update()
            return
        dx, dy = pos.x() - self._last.x(), pos.y() - self._last.y()
        drag = self._drag
        if drag == "click":
            if math.hypot(pos.x() - self._press.x(), pos.y() - self._press.y()) > DRAG_THRESHOLD and self._pilot_state is None:
                self._drag = drag = "nav"
                self._touched = True
                dx, dy = pos.x() - self._press.x(), pos.y() - self._press.y()
        if drag == "nav":
            self.camera.lmb_drag(dx, dy)
            self.update()
        elif drag == "orbit":
            self.camera.orbit(dx, dy)
            self.update()
        elif drag == "dolly":
            self.camera.alt_dolly(dy)
            self.update()
        elif drag == "pan":
            self.camera.pan(dx, dy, self.height())
            self.update()
        elif drag == "marquee" and self._marquee is not None:
            self._marquee = (self._press.x(), self._press.y(), pos.x(), pos.y())
            self.update()
        elif drag is None and not (event.buttons() & (Qt.LeftButton | Qt.RightButton | Qt.MiddleButton)):
            self._hover_timer.start()
        self._last = QPointF(pos)
        event.accept()

    def mouseReleaseEvent(self, event):
        button = event.button()
        pos = event.position()
        if button == Qt.RightButton and self._flying:
            if self._fly_used:
                self._end_fly(cancel=False)
                self._drag = None
            else:                           # a right click: no flight happened, so a context menu (UE5)
                self._end_fly(cancel=True)
                self._drag = None
                self._context_click(self._fly_press, self._fly_anchor)
        elif button == self._press_button:
            drag, self._drag = self._drag, None
            if drag == "click" and not self._skip_release_click:
                self._click(pos, event.modifiers())
            elif drag == "marquee":
                self._finish_marquee(pos, event.modifiers())
        if not (event.buttons() & (Qt.LeftButton | Qt.RightButton | Qt.MiddleButton)):
            self._drag = None
        event.accept()

    def mouseDoubleClickEvent(self, event):
        if event.button() != Qt.LeftButton:
            return
        self._skip_release_click = True
        self._drag = None
        key = self.pick_key_at(event.position().x(), event.position().y())
        if key is not None:
            b = self.renderer.entity_bounds([key])
            if b is not None:
                self._frame(b)
            self.entityDoubleClicked.emit(key)
        event.accept()

    def leaveEvent(self, event):
        if self._hover is not None and not self._flying:
            self._hover = None
            self.renderer.set_hover(None)
            self.update()
        super().leaveEvent(event)

    def _click(self, pos, mods):
        key = self.pick_key_at(pos.x(), pos.y())
        self._click_hit = (key, self.point_at(pos.x(), pos.y()))
        selection = set(self.renderer.selection)
        if mods & Qt.ControlModifier:
            if key is not None:
                selection ^= {key}
        elif mods & Qt.ShiftModifier:
            if key is not None:
                selection.add(key)
        else:
            selection = {key} if key is not None else set()
        if key is not None:
            rec = self.renderer.rec_by_key.get(key)
            if rec is not None:
                self.camera.set_pivot(rec.centre)
        self._user_selection(selection)

    def _context_click(self, pos, global_pos):
        """Right click without a drag: select what is under the cursor (unless it is already selected) and ask for a menu."""
        key = self.pick_key_at(pos.x(), pos.y())
        self.last_context_ray = self.ray_at(pos.x(), pos.y())   # "Move skull here" (the window's menu) uses the point that was clicked
        if key is not None and key not in self.renderer.selection:
            self._user_selection({key})
        self.contextMenuRequested.emit(global_pos, key)

    def _finish_marquee(self, pos, mods):
        x0, y0 = self._press.x(), self._press.y()
        self._marquee = None
        if math.hypot(pos.x() - x0, pos.y() - y0) <= DRAG_THRESHOLD:
            self._click(pos, mods)
            return
        keys = self.keys_in_rect(x0, y0, pos.x(), pos.y())
        selection = set(self.renderer.selection)
        if mods & Qt.ShiftModifier:
            selection |= keys
        elif mods & Qt.ControlModifier and not (mods & Qt.AltModifier):
            selection ^= keys
        else:
            selection = keys
        self._user_selection(selection)

    def _user_selection(self, keys):
        keys = set(keys)
        changed = keys != self.renderer.selection
        self.renderer.set_selection(keys)
        self.update()
        if changed:
            self.selectionChanged.emit(set(keys))

    def select_all(self):
        self._user_selection({e.key for e in self._entities if not getattr(e, "context", False)})

    def _do_hover(self):
        if self._flying or self._drag is not None or self._mouse_pos is None or not self.isValid():
            return
        key = self.pick_key_at(self._mouse_pos.x(), self._mouse_pos.y())
        if key != self._hover:
            self._hover = key
            self.renderer.set_hover(key)
            rec = self.renderer.rec_by_key.get(key) if key else None
            if rec is None:
                self.statusMessage.emit("")
            else:
                e = rec.entity
                self.statusMessage.emit(f"{e.label}  |  {e.model_name or 'no model'}  |  shown as {e.shown_as}"
                                        f"{'  (NO CARD baked)' if rec.kind == 'nocard' else ''}  |  {e.key}"
                                        f"{'  |  ' + rec.note if rec.note else ''}")
            self.hoverChanged.emit(key)      # after the technical line: the window shows its plain description instead
            self.update()

    # ------------------------------------------------------------------------------------------------ wheel
    def wheelEvent(self, event):
        delta = event.angleDelta().y() / 120.0
        if delta == 0.0:
            event.ignore()
            return
        if self._pilot_state is not None:
            event.accept()
            return
        self._touched = True
        if self._flying:
            self._fly_used = True
            self._wheel_accum += delta
            steps = int(self._wheel_accum)
            if steps:
                self._wheel_accum -= steps
                level = self.camera.wheel(steps, flying=True)
                self._speed_until = time.perf_counter() + 1.5
                self.statusMessage.emit(f"Camera speed {level} ({self.camera.speed:.1f} wu/s)")
        else:
            self.camera.wheel(delta, flying=False)
        self.update()
        event.accept()

    # ------------------------------------------------------------------------------------------------ keys
    def hotkey(self, key, mods=Qt.NoModifier):
        """The viewport's single-key commands (F, Home, G, L, B, Ctrl+A, 1..9, Ctrl+1..9). The window also calls it for keys
        pressed in the outliner, where the same keys must mean the same thing. -> True if the key was one of them."""
        plain = not mods & ~Qt.KeypadModifier
        if key == Qt.Key_F and plain:
            self.frame_selection()
        elif key == Qt.Key_Home:
            self.frame_all()
        elif key == Qt.Key_G and plain:
            self.set_game_view(not self._game_view)
        elif key == Qt.Key_L and plain:
            cycle = {"off": "selected", "selected": "all", "all": "off"}
            self.set_labels_mode(cycle[self.renderer.show["labels"]])
            self.statusMessage.emit(f"Labels: {self.renderer.show['labels']}")
        elif key == Qt.Key_B and plain:
            self.set_box_tool(not self._box_tool)
        elif key == Qt.Key_K and plain:
            at = self.mapFromGlobal(QCursor.pos())
            ray = self.ray_at(at.x(), at.y()) if self.rect().contains(at) else None
            self.moveSkullRequested.emit(ray)
        elif key == Qt.Key_A and mods & Qt.ControlModifier:
            self.select_all()
        elif key == Qt.Key_C and mods & Qt.ControlModifier and not mods & Qt.AltModifier:
            QGuiApplication.clipboard().setText(self.readout_text())   # the camera / object / surface lines, to paste into a report
            self.statusMessage.emit("Copied the camera and clicked positions")
        elif key in DIGIT_KEYS:
            slot = DIGIT_KEYS[key]
            if mods & Qt.ControlModifier:
                self.camera.store_bookmark(slot)
                self.statusMessage.emit(f"Camera bookmark {slot} stored")
            elif self.camera.jump_bookmark(slot):
                self._touched = True
                self.statusMessage.emit(f"Camera bookmark {slot}")
                self.update()
        else:
            return False
        return True

    def keyPressEvent(self, event):
        key = event.key()
        mods = event.modifiers()
        if key in FLY_KEYS and self._flying:
            self._keys.add(FLY_KEYS[key])
            if key != Qt.Key_Shift:
                self._fly_used = True
            event.accept()
            return
        if event.isAutoRepeat():
            event.accept()
            return
        if key == Qt.Key_Escape and self._flying:
            self._end_fly(cancel=True)
            event.accept()
        elif self.hotkey(key, mods):
            event.accept()
        else:
            event.ignore()

    def keyReleaseEvent(self, event):
        key = event.key()
        if key in FLY_KEYS and not event.isAutoRepeat():
            self._keys.discard(FLY_KEYS[key])
            event.accept()
        else:
            event.ignore()

    def focusOutEvent(self, event):
        self._keys.clear()
        if self._flying:
            self._end_fly(cancel=False)
        self._drag = None
        super().focusOutEvent(event)

    @property
    def box_tool(self):
        return self._box_tool

    @property
    def game_view(self):
        return self._game_view
