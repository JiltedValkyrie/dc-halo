"""Windows WGL viewport for the cutscene editor.

Geometry is compiled once into OpenGL display lists. Frames submit cached
geometry and texture handles to the Windows OpenGL driver instead of creating
one Tk/Pillow image for every triangle.
"""
from __future__ import annotations

import ctypes as C
from ctypes import wintypes as W
import math
from pathlib import Path
import sys
import tkinter as tk
import time

try:
    import numpy as np
    from PIL import Image
except ImportError:
    np = None
    Image = None


GL_COLOR_BUFFER_BIT = 0x00004000
GL_DEPTH_BUFFER_BIT = 0x00000100
GL_DEPTH_TEST = 0x0B71
GL_LEQUAL = 0x0203
GL_TEXTURE_2D = 0x0DE1
GL_TRIANGLES = 0x0004
GL_LINES = 0x0001
GL_POINTS = 0x0000
GL_QUADS = 0x0007
GL_PROJECTION = 0x1701
GL_MODELVIEW = 0x1700
GL_COMPILE = 0x1300
GL_RGBA = 0x1908
GL_UNSIGNED_BYTE = 0x1401
GL_TEXTURE_MIN_FILTER = 0x2801
GL_TEXTURE_MAG_FILTER = 0x2800
GL_TEXTURE_WRAP_S = 0x2802
GL_TEXTURE_WRAP_T = 0x2803
GL_LINEAR = 0x2601
GL_REPEAT = 0x2901
GL_CLAMP = 0x2900
GL_UNPACK_ALIGNMENT = 0x0CF5
GL_BLEND = 0x0BE2
GL_SRC_ALPHA = 0x0302
GL_ONE_MINUS_SRC_ALPHA = 0x0303
GL_ALPHA_TEST = 0x0BC0
GL_GREATER = 0x0204
GL_RENDERER = 0x1F01

PFD_DRAW_TO_WINDOW = 0x00000004
PFD_SUPPORT_OPENGL = 0x00000020
PFD_DOUBLEBUFFER = 0x00000001
PFD_TYPE_RGBA = 0
PFD_MAIN_PLANE = 0


class PIXELFORMATDESCRIPTOR(C.Structure):
    _fields_ = [
        ("nSize", W.WORD), ("nVersion", W.WORD), ("dwFlags", W.DWORD),
        ("iPixelType", C.c_ubyte), ("cColorBits", C.c_ubyte),
        ("cRedBits", C.c_ubyte), ("cRedShift", C.c_ubyte),
        ("cGreenBits", C.c_ubyte), ("cGreenShift", C.c_ubyte),
        ("cBlueBits", C.c_ubyte), ("cBlueShift", C.c_ubyte),
        ("cAlphaBits", C.c_ubyte), ("cAlphaShift", C.c_ubyte),
        ("cAccumBits", C.c_ubyte), ("cAccumRedBits", C.c_ubyte),
        ("cAccumGreenBits", C.c_ubyte), ("cAccumBlueBits", C.c_ubyte),
        ("cAccumAlphaBits", C.c_ubyte), ("cDepthBits", C.c_ubyte),
        ("cStencilBits", C.c_ubyte), ("cAuxBuffers", C.c_ubyte),
        ("iLayerType", C.c_ubyte), ("bReserved", C.c_ubyte),
        ("dwLayerMask", W.DWORD), ("dwVisibleMask", W.DWORD),
        ("dwDamageMask", W.DWORD),
    ]


class GpuViewport(tk.Frame):
    """UE-style orbit/pan/zoom viewport backed by a WGL OpenGL context."""

    def __init__(self, master, app, **kwargs):
        super().__init__(master, background="#15191f", borderwidth=0,
                         highlightthickness=0, takefocus=1, **kwargs)
        self.app = app
        self.yaw = -0.7
        self.pitch = 0.28
        self.distance = 16.0
        self.target = np.zeros(3, dtype=np.float32)
        self.drag = None
        self._drawing = False
        self._redraw_pending = False
        self._fly_active = False
        self._fly_keys = set()
        self._fly_after = None
        self._fly_last_time = 0.0
        self.last_hit_boxes = []
        self._hdc = None
        self._hwnd = None
        self._hglrc = None
        self._gdi = None
        self._gl = None
        self._font_base = 0
        self._geometry_cache = {}
        self._textures = {}
        self._card_images = {}
        self._closed = False
        self.bind("<Map>", self._on_map, add="+")
        self.bind("<Expose>", lambda _e: self.draw(), add="+")
        self.bind("<Configure>", self._on_configure, add="+")
        self.bind("<Destroy>", self._on_destroy, add="+")
        self.bind("<ButtonPress-1>", self._left_down)
        self.bind("<ButtonRelease-1>", self._left_up)
        self.bind("<B1-Motion>", self._left_drag)
        self.bind("<ButtonPress-2>", self._pan_down)
        self.bind("<ButtonPress-3>", self._fly_begin)
        self.bind("<ButtonRelease-3>", self._fly_end)
        self.bind("<B2-Motion>", self._pan_drag)
        self.bind("<B3-Motion>", self._look_drag)
        self.bind("<KeyPress>", self._key_down)
        self.bind("<KeyRelease>", self._key_up)
        self.bind("<FocusOut>", self._focus_lost)
        self.bind("<MouseWheel>", self._wheel)
        self.bind("<Button-4>", lambda _e: self._zoom(0.85))
        self.bind("<Button-5>", lambda _e: self._zoom(1.18))

    @staticmethod
    def _set_signature(library, name, arguments, result=None):
        fn = getattr(library, name)
        fn.argtypes = arguments
        fn.restype = result
        return fn

    def _initialize_gl(self):
        if self._hglrc or self._closed:
            return
        if sys.platform != "win32":
            raise RuntimeError("GPU viewport needs Windows WGL")
        self._gdi = C.WinDLL("gdi32", use_last_error=True)
        user32 = C.WinDLL("user32", use_last_error=True)
        self._gl = C.WinDLL("opengl32", use_last_error=True)
        hwnd = C.c_void_p(int(self.winfo_id()))
        self._hwnd = hwnd
        get_dc = self._set_signature(user32, "GetDC", [C.c_void_p], C.c_void_p)
        self._hdc = get_dc(hwnd)
        if not self._hdc:
            raise OSError(C.get_last_error(), "GetDC failed for viewport")

        pfd = PIXELFORMATDESCRIPTOR()
        pfd.nSize = C.sizeof(PIXELFORMATDESCRIPTOR)
        pfd.nVersion = 1
        pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER
        pfd.iPixelType = PFD_TYPE_RGBA
        pfd.cColorBits = 32
        pfd.cDepthBits = 24
        pfd.iLayerType = PFD_MAIN_PLANE
        choose = self._set_signature(self._gdi, "ChoosePixelFormat", [C.c_void_p, C.POINTER(PIXELFORMATDESCRIPTOR)], C.c_int)
        set_pixel = self._set_signature(self._gdi, "SetPixelFormat", [C.c_void_p, C.c_int, C.POINTER(PIXELFORMATDESCRIPTOR)], W.BOOL)
        pixel_format = choose(self._hdc, C.byref(pfd))
        if not pixel_format or not set_pixel(self._hdc, pixel_format, C.byref(pfd)):
            raise OSError(C.get_last_error(), "OpenGL pixel format setup failed")

        create_context = self._set_signature(self._gl, "wglCreateContext", [C.c_void_p], C.c_void_p)
        self._hglrc = create_context(self._hdc)
        if not self._hglrc:
            raise OSError(C.get_last_error(), "wglCreateContext failed")
        make_current = self._set_signature(self._gl, "wglMakeCurrent", [C.c_void_p, C.c_void_p], W.BOOL)
        if not make_current(self._hdc, self._hglrc):
            raise OSError(C.get_last_error(), "wglMakeCurrent failed")
        self._declare_gl_functions()
        self._gl.glEnable(GL_DEPTH_TEST)
        self._gl.glDepthFunc(GL_LEQUAL)
        self._gl.glEnable(GL_ALPHA_TEST)
        self._gl.glAlphaFunc(GL_GREATER, 0.04)
        self._gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 1)
        self._initialize_font()
        renderer = self._gl.glGetString(GL_RENDERER)
        if renderer:
            self.app.status_var.set(
                "GPU: " + renderer.decode("ascii", "replace") +
                "  |  RMB + WASD fly  Q/E lift  Shift fast  MMB pan  wheel zoom  F focus"
            )

    def _declare_gl_functions(self):
        gl = self._gl
        u, i, f, d, p = C.c_uint, C.c_int, C.c_float, C.c_double, C.c_void_p
        signatures = {
            "glViewport": ([i, i, i, i], None),
            "glClearColor": ([f, f, f, f], None), "glClear": ([u], None),
            "glEnable": ([u], None), "glDisable": ([u], None),
            "glDepthFunc": ([u], None), "glAlphaFunc": ([u, f], None),
            "glBlendFunc": ([u, u], None), "glDepthMask": ([C.c_ubyte], None),
            "glMatrixMode": ([u], None), "glLoadIdentity": ([], None),
            "glLoadMatrixf": ([C.POINTER(f)], None), "glFrustum": ([d, d, d, d, d, d], None),
            "glOrtho": ([d, d, d, d, d, d], None),
            "glTranslatef": ([f, f, f], None), "glRotatef": ([f, f, f, f], None),
            "glScalef": ([f, f, f], None), "glPushMatrix": ([], None), "glPopMatrix": ([], None),
            "glColor3f": ([f, f, f], None), "glBegin": ([u], None), "glEnd": ([], None),
            "glVertex3f": ([f, f, f], None), "glTexCoord2f": ([f, f], None),
            "glPointSize": ([f], None), "glLineWidth": ([f], None),
            "glRasterPos2f": ([f, f], None), "glListBase": ([u], None),
            "glCallLists": ([i, u, p], None),
            "glGenLists": ([i], u), "glNewList": ([u, u], None), "glEndList": ([], None),
            "glCallList": ([u], None), "glDeleteLists": ([u, i], None),
            "glGenTextures": ([i, C.POINTER(u)], None), "glDeleteTextures": ([i, C.POINTER(u)], None),
            "glBindTexture": ([u, u], None), "glTexParameteri": ([u, u, i], None),
            "glTexImage2D": ([u, i, i, i, i, i, u, u, p], None),
            "glPixelStorei": ([u, i], None),
            "glGetString": ([u], C.c_char_p),
        }
        for name, (args, result) in signatures.items():
            self._set_signature(gl, name, args, result)
        for name in ("wglMakeCurrent", "wglDeleteContext"):
            args = [p, p] if name == "wglMakeCurrent" else [p]
            self._set_signature(gl, name, args, W.BOOL)
        self._set_signature(gl, "wglUseFontBitmapsW", [p, W.DWORD, W.DWORD, W.DWORD], W.BOOL)
        self._swap_buffers = self._set_signature(self._gdi, "SwapBuffers", [p], W.BOOL)

    def _initialize_font(self):
        get_stock = self._set_signature(self._gdi, "GetStockObject", [C.c_int], C.c_void_p)
        select = self._set_signature(self._gdi, "SelectObject", [C.c_void_p, C.c_void_p], C.c_void_p)
        font = get_stock(17)  # DEFAULT_GUI_FONT
        if font:
            select(self._hdc, font)
        self._font_base = int(self._gl.glGenLists(256))
        if self._font_base:
            self._gl.wglUseFontBitmapsW(self._hdc, 0, 256, self._font_base)

    def _on_map(self, _event=None):
        try:
            self._initialize_gl()
            self.after_idle(self.draw)
        except Exception as exc:
            self.app.status_var.set(f"GPU viewport unavailable: {exc}")

    def _on_configure(self, _event=None):
        self.draw()

    def _on_destroy(self, event):
        if event.widget is self:
            if self._fly_after is not None:
                try:
                    self.after_cancel(self._fly_after)
                except tk.TclError:
                    pass
                self._fly_after = None
            self._release_gl()

    def _release_gl(self):
        if self._closed:
            return
        self._closed = True
        if self._hglrc:
            try:
                self._gl.wglMakeCurrent(self._hdc, self._hglrc)
                for entries in self._geometry_cache.values():
                    for entry in entries:
                        self._gl.glDeleteLists(entry["list"], 1)
                for _image, texture in self._textures.values():
                    texture_id = C.c_uint(texture)
                    self._gl.glDeleteTextures(1, C.byref(texture_id))
                if self._font_base:
                    self._gl.glDeleteLists(self._font_base, 256)
                self._gl.wglMakeCurrent(None, None)
                self._gl.wglDeleteContext(self._hglrc)
            except Exception:
                pass
        if self._hdc:
            user32 = C.WinDLL("user32", use_last_error=True)
            release_dc = self._set_signature(user32, "ReleaseDC", [C.c_void_p, C.c_void_p], C.c_int)
            try:
                release_dc(self._hwnd, self._hdc)
            except Exception:
                pass

    def _make_current(self):
        if not self._hglrc:
            self._initialize_gl()
        if not self._gl.wglMakeCurrent(self._hdc, self._hglrc):
            raise OSError(C.get_last_error(), "wglMakeCurrent failed")

    def _texture(self, image, repeat=True):
        key = id(image)
        cached = self._textures.get(key)
        if cached and cached[0] is image:
            return cached[1]
        rgba = image.convert("RGBA")
        data = C.create_string_buffer(rgba.tobytes())
        texture = C.c_uint()
        self._gl.glGenTextures(1, C.byref(texture))
        self._gl.glBindTexture(GL_TEXTURE_2D, texture.value)
        self._gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR)
        self._gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR)
        wrap = GL_REPEAT if repeat else GL_CLAMP
        self._gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap)
        self._gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap)
        self._gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, rgba.width, rgba.height, 0,
                              GL_RGBA, GL_UNSIGNED_BYTE, C.cast(data, C.c_void_p))
        self._textures[key] = (image, texture.value)
        return texture.value

    def _geometry(self, key, geometry):
        cached = self._geometry_cache.get(key)
        if cached is not None:
            return cached
        grouped = {}
        for triangle, uv_indices, material in geometry["faces"]:
            grouped.setdefault(material, []).append((triangle, uv_indices))
        centre = np.asarray(geometry.get("centre", (0, 0, 0)), dtype=np.float32)
        vertices = np.asarray(geometry["vertices"], dtype=np.float32)
        uvs = np.asarray(geometry.get("uvs", []), dtype=np.float32)
        result = []
        for material, faces in grouped.items():
            material_data = geometry["materials"].get(material, ((145, 157, 171), None))
            colour, image = material_data
            texture_id = self._texture(image) if image is not None else 0
            display_list = int(self._gl.glGenLists(1))
            if not display_list:
                raise RuntimeError("OpenGL could not allocate model display list")
            self._gl.glNewList(display_list, GL_COMPILE)
            self._gl.glBegin(GL_TRIANGLES)
            for triangle, uv_indices in faces:
                for vertex_index, uv_index in zip(triangle, uv_indices):
                    if texture_id and 0 <= uv_index < len(uvs):
                        self._gl.glTexCoord2f(float(uvs[uv_index, 0]), float(1.0 - uvs[uv_index, 1]))
                    self._gl.glVertex3f(*(float(v) for v in (vertices[vertex_index] - centre)))
            self._gl.glEnd()
            self._gl.glEndList()
            result.append({"list": display_list, "texture": texture_id, "colour": colour})
        self._geometry_cache[key] = result
        return result

    def _draw_geometry(self, key, geometry, shade=1.0):
        if not geometry:
            return
        for material in self._geometry(key, geometry):
            colour = material["colour"]
            if material["texture"]:
                self._gl.glEnable(GL_TEXTURE_2D)
                self._gl.glBindTexture(GL_TEXTURE_2D, material["texture"])
                self._gl.glColor3f(shade, shade, shade)
            else:
                self._gl.glDisable(GL_TEXTURE_2D)
                self._gl.glColor3f(*(max(0.0, min(1.0, c / 255.0 * shade)) for c in colour))
            self._gl.glCallList(material["list"])
        self._gl.glDisable(GL_TEXTURE_2D)

    def _card_texture(self, tag):
        path = self.app.catalog.card_paths.get(int(tag))
        if not path or not Path(path).is_file():
            return 0
        cached = self._card_images.get(int(tag))
        if cached and cached[0] == path:
            return cached[1]
        image = Image.open(path).convert("RGBA")
        texture = self._texture(image, repeat=False)
        self._card_images[int(tag)] = (path, texture)
        return texture

    def _camera_basis(self):
        cp, sp = math.cos(self.pitch), math.sin(self.pitch)
        direction = np.asarray((cp * math.cos(self.yaw), cp * math.sin(self.yaw), sp), dtype=np.float32)
        eye = self.target + direction * self.distance
        forward = self.target - eye
        forward /= max(float(np.linalg.norm(forward)), 1e-5)
        right = np.cross(forward, np.asarray((0.0, 0.0, 1.0), dtype=np.float32))
        right /= max(float(np.linalg.norm(right)), 1e-5)
        up = np.cross(right, forward)
        up /= max(float(np.linalg.norm(up)), 1e-5)
        return eye, right, up, forward

    def _project(self, points, basis, width, height):
        eye, right, up, forward = basis
        relative = points - eye
        x, y, depth = relative @ right, relative @ up, relative @ forward
        focal = max(width, height) * 0.92
        safe = np.maximum(depth, 0.1)
        sx = width * 0.5 + x * focal / safe
        sy = height * 0.5 - y * focal / safe
        return np.column_stack((sx, sy, depth))

    def _load_camera(self, width, height, basis):
        eye, right, up, forward = basis
        view = np.eye(4, dtype=np.float32)
        view[0, :3] = right
        view[0, 3] = -float(np.dot(right, eye))
        view[1, :3] = up
        view[1, 3] = -float(np.dot(up, eye))
        view[2, :3] = -forward
        view[2, 3] = float(np.dot(forward, eye))
        view_data = np.ascontiguousarray(view.T)
        self._gl.glMatrixMode(GL_PROJECTION)
        self._gl.glLoadIdentity()
        near, far = 0.1, 10000.0
        focal = max(width, height) * 0.92
        half_w, half_h = width * 0.5 * near / focal, height * 0.5 * near / focal
        self._gl.glFrustum(-half_w, half_w, -half_h, half_h, near, far)
        self._gl.glMatrixMode(GL_MODELVIEW)
        self._gl.glLoadMatrixf(view_data.ctypes.data_as(C.POINTER(C.c_float)))

    def _draw_grid(self, centre, radius):
        gl = self._gl
        gl.glDisable(GL_TEXTURE_2D)
        gl.glColor3f(0.12, 0.15, 0.18)
        gl.glBegin(GL_LINES)
        for i in range(-radius, radius + 1):
            gl.glVertex3f(float(centre[0] + i), float(centre[1] - radius), float(centre[2]))
            gl.glVertex3f(float(centre[0] + i), float(centre[1] + radius), float(centre[2]))
            gl.glVertex3f(float(centre[0] - radius), float(centre[1] + i), float(centre[2]))
            gl.glVertex3f(float(centre[0] + radius), float(centre[1] + i), float(centre[2]))
        gl.glEnd()

    def _draw_card(self, actor, texture, basis):
        gl = self._gl
        _eye, right, up, _forward = basis
        centre = np.asarray(actor["position"], dtype=np.float32)
        radius = max(0.25, float(actor.get("scale", 1.0)))
        model = self.app.catalog.model(actor["model_tag"])
        if model:
            radius *= model["radius"]
        half_w, half_h = radius * 0.48, radius
        corners = (centre - right * half_w - up * half_h,
                   centre + right * half_w - up * half_h,
                   centre + right * half_w + up * half_h,
                   centre - right * half_w + up * half_h)
        if texture:
            gl.glEnable(GL_TEXTURE_2D)
            gl.glBindTexture(GL_TEXTURE_2D, texture)
            gl.glColor3f(1.0, 1.0, 1.0)
        else:
            gl.glDisable(GL_TEXTURE_2D)
            gl.glColor3f(0.32, 0.39, 0.47)
        gl.glEnable(GL_BLEND)
        gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)
        gl.glDepthMask(0)
        gl.glBegin(GL_QUADS)
        for uv, point in zip(((0, 1), (1, 1), (1, 0), (0, 0)), corners):
            if texture:
                gl.glTexCoord2f(*uv)
            gl.glVertex3f(*(float(v) for v in point))
        gl.glEnd()
        gl.glDepthMask(1)
        gl.glDisable(GL_BLEND)
        gl.glDisable(GL_TEXTURE_2D)

    def _draw_text(self, x, y, text):
        if not self._font_base or not text:
            return
        data = text.encode("cp1252", "replace")
        self._gl.glRasterPos2f(float(x), float(y))
        self._gl.glListBase(self._font_base)
        self._gl.glCallLists(len(data), GL_UNSIGNED_BYTE, C.cast(C.c_char_p(data), C.c_void_p))

    def _draw_overlay(self, width, height, labels):
        gl = self._gl
        gl.glDisable(GL_DEPTH_TEST)
        gl.glDisable(GL_TEXTURE_2D)
        gl.glDisable(GL_BLEND)
        gl.glMatrixMode(GL_PROJECTION)
        gl.glLoadIdentity()
        gl.glOrtho(0, width, height, 0, -1, 1)
        gl.glMatrixMode(GL_MODELVIEW)
        gl.glLoadIdentity()
        gl.glColor3f(0.63, 0.69, 0.75)
        self._draw_text(14, 22, "PILLAR OF AUTUMN / SCENE VIEW")
        self._draw_text(14, height - 14, "RMB + WASD fly  |  Q/E lift  |  Shift fast  |  MMB pan  |  wheel zoom  |  F focus")
        for x, y, name, selected in labels:
            gl.glColor3f(*( (0.34, 0.76, 1.0) if selected else (0.70, 0.75, 0.80) ))
            self._draw_text(x, y, name)
        gl.glEnable(GL_DEPTH_TEST)

    def draw(self):
        if self._closed or not self.winfo_exists() or not self.winfo_ismapped():
            return
        if self._drawing:
            self._redraw_pending = True
            return
        self._drawing = True
        try:
            self._draw_frame()
        finally:
            self._drawing = False
            if self._redraw_pending and not self._closed:
                self._redraw_pending = False
                self.after_idle(self.draw)

    def _draw_frame(self):
        if self._closed or not self.winfo_exists() or not self.winfo_ismapped():
            return
        try:
            self._make_current()
            gl = self._gl
            width, height = max(self.winfo_width(), 1), max(self.winfo_height(), 1)
            gl.glViewport(0, 0, width, height)
            gl.glClearColor(0.082, 0.098, 0.12, 1.0)
            gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT)
            actors = self.app.visible_actors()
            environment = self.app.catalog.environment(self.app.current_bsp) if self.app.show_bsp_var.get() else None
            if not actors and not environment:
                self.last_hit_boxes = []
                self._load_camera(width, height, self._camera_basis())
                gl.glDisable(GL_DEPTH_TEST)
                self._draw_overlay(width, height, [])
                self._swap()
                return
            basis = self._camera_basis()
            self._load_camera(width, height, basis)
            centre = (np.asarray([actor["position"] for actor in actors.values()], dtype=np.float32).mean(axis=0)
                      if actors else np.asarray(environment["centre"], dtype=np.float32))
            self._draw_grid(centre, max(2, min(24, int(self.distance / 3))))
            if environment:
                gl.glPushMatrix()
                gl.glTranslatef(*(float(v) for v in environment["centre"]))
                self._draw_geometry(("bsp", self.app.current_bsp), environment, 0.82)
                gl.glPopMatrix()

            hit_boxes, labels, cards = [], [], []
            gl.glEnable(GL_DEPTH_TEST)
            for object_index, actor in actors.items():
                origin = np.asarray(actor["position"], dtype=np.float32)
                projected = self._project(origin.reshape(1, 3), basis, width, height)[0]
                model = self.app.catalog.model(actor["model_tag"])
                radius = model["radius"] * max(float(actor["scale"]), 0.1) if model else 0.7
                pixel_radius = max(9.0, min(120.0, radius * max(width, height) / max(projected[2], 0.5) * 0.55))
                hit_boxes.append((object_index, projected[0], projected[1], pixel_radius))
                selected = object_index == self.app.selected_id
                if -100 <= projected[0] <= width + 100 and -100 <= projected[1] <= height + 100:
                    labels.append((projected[0], max(38, projected[1] - pixel_radius - 8),
                                   self.app.actor_name(object_index), selected))
                if actor["representation"] == "card":
                    cards.append((actor, self._card_texture(actor["model_tag"])))
                    continue
                if model:
                    gl.glPushMatrix()
                    gl.glTranslatef(*(float(v) for v in origin))
                    gl.glRotatef(math.degrees(float(actor["yaw"])), 0, 0, 1)
                    gl.glRotatef(math.degrees(float(actor["pitch"])), 0, 1, 0)
                    gl.glRotatef(math.degrees(float(actor["roll"])), 1, 0, 0)
                    scale = float(actor["scale"])
                    gl.glScalef(scale, scale, scale)
                    gl.glTranslatef(*(-float(v) for v in model["centre"]))
                    self._draw_geometry(("model", int(actor["model_tag"])), model)
                    gl.glPopMatrix()

            for actor, texture in cards:
                self._draw_card(actor, texture, basis)
            gl.glDisable(GL_TEXTURE_2D)
            gl.glDisable(GL_DEPTH_TEST)
            gl.glPointSize(8.0)
            gl.glBegin(GL_POINTS)
            for object_index, x, y, _radius in hit_boxes:
                actor = actors[object_index]
                gl.glColor3f(*( (0.34, 0.76, 1.0) if object_index == self.app.selected_id else (0.91, 0.94, 0.97) ))
                gl.glVertex3f(*(float(v) for v in actor["position"]))
            gl.glEnd()
            self._draw_overlay(width, height, labels)
            self.last_hit_boxes = hit_boxes
            self._swap()
        except Exception as exc:
            self.app.status_var.set(f"GPU viewport error: {exc}")

    def _swap(self):
        if not self._swap_buffers(self._hdc):
            raise OSError(C.get_last_error(), "SwapBuffers failed")

    def _pick(self, x, y):
        candidates = []
        for object_index, sx, sy, radius in self.last_hit_boxes:
            distance = math.hypot(sx - x, sy - y)
            if distance <= max(radius, 12):
                candidates.append((distance / max(radius, 12), object_index))
        if candidates:
            self.app.select_actor(min(candidates)[1])

    def _left_down(self, event):
        self.drag = (event.x, event.y, "left")

    def _left_up(self, event):
        if self.drag and self.drag[2] == "left" and abs(event.x - self.drag[0]) + abs(event.y - self.drag[1]) < 5:
            self._pick(event.x, event.y)
        self.drag = None

    def _left_drag(self, event):
        if self.drag and self.drag[2] == "left":
            self._pick(event.x, event.y)

    def _fly_begin(self, event):
        self._fly_active = True
        self._fly_keys.clear()
        self._fly_last_time = time.perf_counter()
        self.drag = (event.x, event.y, "fly")
        self.focus_set()
        self.configure(cursor="fleur")

    def _fly_end(self, _event=None):
        self._fly_active = False
        self._fly_keys.clear()
        self.drag = None
        self.configure(cursor="")
        if self._fly_after is not None:
            try:
                self.after_cancel(self._fly_after)
            except tk.TclError:
                pass
            self._fly_after = None

    def _pan_down(self, event):
        self.drag = (event.x, event.y, "pan")
        self.configure(cursor="fleur")

    def _look_drag(self, event):
        if not self._fly_active or not self.drag or self.drag[2] != "fly":
            return
        self.yaw += (event.x - self.drag[0]) * 0.008
        self.pitch = max(-1.48, min(1.48, self.pitch + (event.y - self.drag[1]) * 0.008))
        self.drag = (event.x, event.y, "fly")
        self.draw()

    def _key_down(self, event):
        if not self._fly_active:
            return
        key = event.keysym.lower()
        if key == "escape":
            self._fly_end()
            return
        if key in ("w", "a", "s", "d", "q", "e", "shift_l", "shift_r"):
            self._fly_keys.add(key)
            self._schedule_fly()

    def _key_up(self, event):
        self._fly_keys.discard(event.keysym.lower())
        if not self._movement_keys_down() and self._fly_after is not None:
            try:
                self.after_cancel(self._fly_after)
            except tk.TclError:
                pass
            self._fly_after = None

    def _focus_lost(self, _event=None):
        self._fly_keys.clear()
        self._fly_active = False
        self.drag = None
        if self._fly_after is not None:
            try:
                self.after_cancel(self._fly_after)
            except tk.TclError:
                pass
            self._fly_after = None
        try:
            self.configure(cursor="")
        except tk.TclError:
            pass

    def _movement_keys_down(self):
        return bool(self._fly_keys.intersection(("w", "a", "s", "d", "q", "e")))

    def _schedule_fly(self):
        if self._fly_active and self._movement_keys_down() and self._fly_after is None:
            self._fly_after = self.after(16, self._fly_step)

    def _fly_step(self):
        self._fly_after = None
        if not self._fly_active or not self._movement_keys_down():
            return
        now = time.perf_counter()
        dt = min(max(now - self._fly_last_time, 0.0), 0.05)
        self._fly_last_time = now
        _eye, right, _up, forward = self._camera_basis()
        move = np.zeros(3, dtype=np.float32)
        move += forward * (int("w" in self._fly_keys) - int("s" in self._fly_keys))
        move += right * (int("d" in self._fly_keys) - int("a" in self._fly_keys))
        move[2] += int("e" in self._fly_keys) - int("q" in self._fly_keys)
        length = float(np.linalg.norm(move))
        if length > 0.0:
            speed = max(1.5, self.distance * 0.45)
            if "shift_l" in self._fly_keys or "shift_r" in self._fly_keys:
                speed *= 3.5
            self.target = self.target + (move / length) * speed * dt
            self.draw()
        self._schedule_fly()

    def _pan_drag(self, event):
        if not self.drag or self.drag[2] != "pan":
            return
        dx, dy = event.x - self.drag[0], event.y - self.drag[1]
        _eye, right, up, _forward = self._camera_basis()
        factor = self.distance / max(self.winfo_height(), 1) * 1.5
        self.target = self.target - right * dx * factor + up * dy * factor
        self.drag = (event.x, event.y, "pan")
        self.draw()

    def _wheel(self, event):
        self._zoom(0.86 if event.delta > 0 else 1.16)

    def _zoom(self, factor):
        self.distance = max(0.25, min(10000.0, self.distance * factor))
        self.draw()

    def focus_selected(self):
        actor = self.app.selected_actor()
        if not actor:
            return
        self.target = np.asarray(actor["position"], dtype=np.float32)
        model = self.app.catalog.model(actor["model_tag"])
        radius = model["radius"] if model else 1.0
        self.distance = max(1.5, radius * max(actor.get("scale", 1.0), 0.1) * 3.0)
        self.draw()

    def focus_scene(self):
        actors = list(self.app.visible_actors().values())
        if not actors:
            return
        points = np.asarray([actor["position"] for actor in actors], dtype=np.float32)
        self.target = points.mean(axis=0)
        spread = float(np.linalg.norm(points - self.target, axis=1).max())
        radii = [self.app.catalog.model(actor["model_tag"])["radius"]
                 for actor in actors if self.app.catalog.model(actor["model_tag"])]
        self.distance = max(5.0, min(1000.0, spread + max(radii, default=1.0) * 2.5))
        self.draw()
