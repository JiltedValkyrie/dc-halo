"""Halo: DCE launcher window (Tk view), Cortana's mocks / Gouache's direction 2026-11-06: dark only, one accent, flat, a rail and four pages (PLAY, BUILD, SETUP, SETTINGS),
a log drawer, its own minimise and close buttons on a borderless window. It decides nothing: every click goes to controller.Controller, every page is drawn from its models.

Window chrome (approach B, rebuilt 2026-11-06): Windows only. Tk's own borderless mode (overrideredirect: a WS_POPUP window, so Tk's cached frame sizes are 0 and match what Windows draws), made
a normal taskbar / Alt+Tab window with WS_EX_APPWINDOW, the drop shadow back through DwmExtendFrameIntoClientArea. Dragging is plain Tk (the pointer offset, then geometry("+x+y"): a position only,
never a size). The first approach stripped WS_CAPTION / WS_THICKFRAME from the window Tk had already wrapped and sent HTCAPTION to Windows: Tk kept the old frame sizes, the modal move loop
re-entered Python without the GIL (a crash) and the window grew wider on every drag step. ANY ctypes failure leaves the normal native frame and the window works with the buttons hidden.
One close path: the X, Alt+F4 and WM_DELETE_WINDOW all end in Controller.request_close. DPI awareness is declared before the root exists; every size is `px(n)` (n at 96 dpi)."""
from __future__ import annotations

import os
import sys
import tkinter as tk
import tkinter.font as tkfont
from pathlib import Path

PAL = dict(PAGE="#15181d", RAIL="#1a1f26", SURF="#1f252d", LINE="#2c343d", TXT="#e6e9ed", SEC="#9aa4b0", ACC="#8fb8d8", ONACC="#15181d", ERR="#e06c6c")
W, H, RAIL_W, GUTTER = 1000, 720, 180, 56   # Gouache 2026-11-06: 1000 x 720 fixed (her Settings shot: the last row sat under the log drawer at 600)
DRAWER_SHUT, DRAWER_OPEN = 44, 280   # the log drawer, BUILD page only; PLAY, SETUP and SETTINGS get the full height
LOG_LINES_MAX = 4000                 # the log keeps the newest lines of a long run
TASKBAR = 48   # the work area when Windows cannot say: the screen less a taskbar
PAGES = ("play", "build", "setup", "settings")
DIALOG_BUTTONS = {   # title -> (accept label, cancel label, the accept is the quiet red link)
    "Stop the build?": ("Stop", "Keep building", True),
    "Update now": ("Update", "Not now", False),
    "Update": ("Restart", "Not now", False),
    "Install Flycast": ("Download", "Build it", False),
}


def make_dpi_aware():
    """Before the first Tk root: without it Windows scales the window as a bitmap and the text is blurry."""
    if os.name != "nt":
        return
    import ctypes
    try:
        ctypes.windll.shcore.SetProcessDpiAwareness(2)
    except Exception:
        try:
            ctypes.windll.user32.SetProcessDPIAware()
        except Exception:
            pass


def work_area(root):
    """(width, height) in pixels of the desktop without the taskbar: SPI_GETWORKAREA on Windows, else the screen less a taskbar."""
    if os.name == "nt":
        try:
            import ctypes
            from ctypes import wintypes
            rect = wintypes.RECT()
            if ctypes.windll.user32.SystemParametersInfoW(0x0030, 0, ctypes.byref(rect), 0):   # SPI_GETWORKAREA
                return rect.right - rect.left, rect.bottom - rect.top
        except Exception:
            pass
    return root.winfo_screenwidth(), root.winfo_screenheight() - TASKBAR


def fit_scale(scale, area):
    """The display scale, lowered when W x H at that scale would not fit the work area (a 768 px laptop at 125 %): the window stays one fixed size, only smaller."""
    width, height = area
    return min(scale, width / W, height / H) if width > 0 and height > 0 else scale


def own_taskbar_button():
    """The window groups under its own taskbar button with its own icon, not under pythonw.exe's (an explicit app id, before the first window)."""
    if os.name != "nt":
        return
    try:
        import ctypes
        ctypes.windll.shell32.SetCurrentProcessExplicitAppUserModelID("HaloDCE.Launcher")
    except Exception:
        pass


class Chrome:
    """The borderless frame. Never raises: `ok` says whether it took, and the view then keeps the native frame (and its own buttons stay hidden)."""

    GWL_STYLE, GWL_EXSTYLE = -16, -20
    WS_SYSMENU, WS_MINIMIZEBOX = 0x00080000, 0x00020000
    WS_EX_TOOLWINDOW, WS_EX_APPWINDOW = 0x00000080, 0x00040000
    SWP = 0x0001 | 0x0002 | 0x0004 | 0x0010 | 0x0020   # NOSIZE NOMOVE NOZORDER NOACTIVATE FRAMECHANGED
    SW_MINIMIZE = 6

    def __init__(self, root):
        self.root, self.ok, self.hwnd = root, False, None
        self._grab = (0, 0)
        if os.name != "nt":
            return
        try:
            import ctypes
            root.overrideredirect(True)
            root.update_idletasks()
            user32, dwm = ctypes.windll.user32, ctypes.windll.dwmapi
            self.hwnd = user32.GetParent(root.winfo_id()) or root.winfo_id()
            ex = user32.GetWindowLongW(self.hwnd, self.GWL_EXSTYLE)
            user32.SetWindowLongW(self.hwnd, self.GWL_EXSTYLE, (ex & ~self.WS_EX_TOOLWINDOW) | self.WS_EX_APPWINDOW)   # a taskbar button and Alt+Tab, as a popup has none
            style = user32.GetWindowLongW(self.hwnd, self.GWL_STYLE)
            user32.SetWindowLongW(self.hwnd, self.GWL_STYLE, style | self.WS_SYSMENU | self.WS_MINIMIZEBOX)
            margins = (ctypes.c_int * 4)(1, 1, 1, 1)   # a 1 px extension brings the drop shadow back
            dwm.DwmExtendFrameIntoClientArea(self.hwnd, ctypes.byref(margins))
            user32.SetWindowPos(self.hwnd, 0, 0, 0, 0, 0, self.SWP)
            self.ok = True
        except Exception:
            self.ok = False
            try:
                root.overrideredirect(False)
            except Exception:
                pass

    def press(self, event):
        """A button press on a drag area: where in the window the pointer is."""
        if self.ok:
            self._grab = (event.x_root - self.root.winfo_x(), event.y_root - self.root.winfo_y())

    def motion(self, event):
        """The pointer moved with the button down: move the window, position only (the size is never part of it)."""
        if self.ok:
            self.root.geometry("+%d+%d" % (event.x_root - self._grab[0], event.y_root - self._grab[1]))

    def minimise(self):
        if self.ok:
            try:
                import ctypes
                ctypes.windll.user32.ShowWindow(self.hwnd, self.SW_MINIMIZE)   # a popup cannot be iconified through Tk; the taskbar button restores it
                return
            except Exception:
                pass
        self.root.iconify()


class TkView:
    """The ui object of controller.Controller."""

    def __init__(self, make_controller, assets=None, version_text="", hidden=False, scale=None, page=None):
        make_dpi_aware()
        own_taskbar_button()
        self.root = root = tk.Tk()
        root.withdraw()   # built unseen, shown at the end (hidden: never, tests)
        self.assets = Path(assets) if assets else Path(__file__).with_name("assets")
        # scale: tests draw at 100 / 125 / 150 % as given; a real window takes the display's and fits it into the work area
        self.k = scale if scale is not None else fit_scale(max(1.0, root.winfo_fpixels("1i") / 96.0), work_area(root))
        root.title("Halo: DCE launcher")
        try:
            root.iconbitmap(default=str(self.assets / "halo_h.ico"))   # the Halo H (Cortana), the same icon as dc-halo.exe
        except tk.TclError:
            pass
        root.configure(bg=PAL["PAGE"])
        root.geometry(f"{self.px(W)}x{self.px(H)}")
        root.resizable(False, False)
        self.fonts = {n: tkfont.Font(root=root, family=f, size=-self.px(s), weight=w) for n, (f, s, w) in {
            "title": ("Segoe UI Semibold", 20, "normal"), "body": ("Segoe UI", 13, "normal"), "small": ("Segoe UI", 11, "normal"), "button": ("Segoe UI", 15, "normal"),
            "link": ("Segoe UI", 11, "normal"), "small_u": ("Segoe UI", 11, "normal")}.items()}
        self.fonts["link"].configure(underline=True)
        self.fonts["body_u"] = tkfont.Font(root=root, family="Segoe UI", size=-self.px(13), underline=True)
        self.page = "play"
        self.keys = {}
        self.log_open = False
        self.version_text = version_text
        self.chrome = Chrome(root)
        self.size = (self.px(W), self.px(H))
        root.geometry("%dx%d" % self.size)
        root.bind("<Configure>", self._keep_size)
        self._build_frame()
        self.c = make_controller(self)
        self._timer = False
        self._work_timer, self._work_phase = False, 0   # the moving bar of the Build page while a fetch or an install runs
        root.protocol("WM_DELETE_WINDOW", self.c.request_close)
        root.bind("<Alt-F4>", lambda e: (self.c.request_close(), "break")[1])
        first = self.c.start()
        self.select_page(page if page in PAGES else first)   # `launcher.py --page build` (the map editor's Build game): that page; no argument: the controller's own first page
        self.refresh()
        if not hidden:
            root.deiconify()
            root.focus_force()   # a popup window is not given the keyboard on its own

    def _keep_size(self, event):
        """The window is one fixed size: if anything ever changes it (a DPI change, a stale frame), it goes back, once, to that size."""
        if event.widget is not self.root or event.width <= 1:
            return
        if (event.width, event.height) == self.size:
            self._resets = 0
        elif getattr(self, "_resets", 0) < 2:   # twice at most in a row: a desktop that refuses the size never starts a resize loop
            self._resets = getattr(self, "_resets", 0) + 1
            self.root.geometry("%dx%d" % self.size)

    # ---- the ui contract -----------------------------------------------------------------------------------------------------
    def say(self, text):
        self.log.configure(state="normal")
        self.log.insert("end", text)
        extra = int(self.log.index("end-1c").split(".")[0]) - LOG_LINES_MAX
        if extra > 0:   # a long run never makes the window slow: the oldest lines go first
            self.log.delete("1.0", f"{extra + 1}.0")
        self.log.see("end")
        self.log.configure(state="disabled")

    def copy_log(self):
        """The whole log to the clipboard, so it can be pasted into a message."""
        self.root.clipboard_clear()
        self.root.clipboard_append(self.log.get("1.0", "end-1c"))
        self.root.update_idletasks()
        self.copy_link.configure(text="Copied")
        self.root.after(1500, self._copy_label_back)

    def _copy_label_back(self):
        try:
            self.copy_link.configure(text="Copy log")
        except tk.TclError:
            pass

    def clear_log(self):
        self.log.configure(state="normal")
        self.log.delete("1.0", "end")
        self.log.configure(state="disabled")

    def set_status(self, text):
        self.status = text

    def set_title(self, text):
        self.root.title(text)

    def after(self, ms, fn):
        self.root.after(ms, fn)

    def show_log(self, on):
        self.log_open = bool(on)
        self._layout_drawer()

    def select_page(self, name):
        self.page = name
        self.refresh()

    def refresh(self):
        self._draw_rail()
        for n in PAGES:
            self.pages[n].place_forget()
        self.pages[self.page].place(x=self.px(RAIL_W + 1), y=0, relwidth=1.0, width=-self.px(RAIL_W + 1), height=-self.px(self._drawer_h()), relheight=1.0)
        self._draw_page(self.page)
        self._layout_drawer()
        if self.c.building and not self._timer:
            self._timer = True
            self.root.after(1000, self._tick_progress)
        if self.c.worker_busy and not self._work_timer:
            self._work_timer = True
            self.root.after(100, self._tick_work)

    def close(self):
        self.root.destroy()

    def error(self, title, text): self._modal(title, text, [("OK", True, "primary")])
    def info(self, title, text): self._modal(title, text, [("OK", True, "primary")])
    def warn(self, title, text): self._modal(title, text, [("OK", True, "primary")])

    def yes_no(self, title, text):
        yes, no, danger = DIALOG_BUTTONS.get(title, ("Yes", "No", False))
        return self._modal(title, text, [(no, False, "primary"), (yes, True, "danger" if danger else "link")] if danger else [(yes, True, "primary"), (no, False, "link")])

    def yes_no_cancel(self, title, text):
        if title == "Which emulator?":
            return self._modal(title, text, [("Flycast", True, "primary"), ("Demul", False, "primary"), ("Cancel", None, "link")])
        return self._modal(title, text, [("Yes", True, "primary"), ("No", False, "primary"), ("Cancel", None, "link")])

    def ask_text(self, title, text, initial=""):   # F-BBA-BOOT: the console IP; None when cancelled
        from tkinter import simpledialog
        return simpledialog.askstring(title, text, initialvalue=initial, parent=self.root)

    def pick(self, kind, key, initial):
        from tkinter import filedialog   # the system dialogs stay native: they are the OS's, not the launcher's look
        if kind == "disc_folder":
            return filedialog.askdirectory(title="Extracted disc folder", initialdir=initial) or ""
        if kind == "disc_file":
            return filedialog.askopenfilename(title="Your Xbox disc image", filetypes=[("Disc image", "*.iso *.xiso"), ("All files", "*.*")]) or ""
        if kind == "image":
            return filedialog.askopenfilename(title="Bootable Dreamcast image", initialdir=initial, filetypes=[("Dreamcast images", "*.cdi *.gdi"), ("All files", "*.*")]) or ""
        if kind == "gdmenu":
            return filedialog.askdirectory(title="GDMENU Card Manager folder", initialdir=initial) or ""
        if kind in ("file", "exe"):
            return filedialog.askopenfilename(initialdir=initial) or ""
        return filedialog.askdirectory(initialdir=initial) or ""

    # ---- geometry helpers ---------------------------------------------------------------------------------------------------------
    def px(self, n):
        return int(round(n * self.k))

    def _drawer_h(self):
        if self.page != "build":
            return 0
        return DRAWER_OPEN if self.log_open else DRAWER_SHUT

    # ---- frame: rail, pages, drawer, window buttons ----------------------------------------------------------------------------
    def _build_frame(self):
        r, px = self.root, self.px
        self.rail = tk.Canvas(r, width=px(RAIL_W), height=px(H), bg=PAL["RAIL"], highlightthickness=0, bd=0)
        self.rail.place(x=0, y=0)
        self.line = tk.Frame(r, bg=PAL["LINE"], width=1)
        self.line.place(x=px(RAIL_W), y=0, width=1, height=px(H))
        self.pages = {n: tk.Frame(r, bg=PAL["PAGE"]) for n in PAGES}
        self.drawer = tk.Frame(r, bg=PAL["PAGE"])
        self.drawer_line = tk.Frame(self.drawer, bg=PAL["LINE"], height=1)
        self.drawer_line.pack(fill="x")
        self.drawer_head = self._link(self.drawer, ">  Log", lambda: self.show_log(not self.log_open), font="small", fg="SEC", underline=False)
        self.drawer_head.pack(anchor="w", padx=(px(GUTTER), 0), pady=(px(10), 0))
        self.copy_link = self._link(self.drawer, "Copy log", self.copy_log, font="small", fg="SEC", underline=False)
        self.copy_link.place(relx=1.0, x=-px(GUTTER), y=px(10), anchor="ne")
        self.log = tk.Text(self.drawer, bg=PAL["SURF"], fg=PAL["SEC"], bd=0, highlightthickness=0, font=self.fonts["small"], wrap="word", state="disabled", padx=px(GUTTER - 10), pady=px(8))
        self.status = ""
        self.min_btn = self._wbtn("min", px(W - 92))
        self.close_btn = self._wbtn("close", px(W - 46))
        if not self.chrome.ok:
            self.min_btn.place_forget()
            self.close_btn.place_forget()
        self.rail.bind("<ButtonPress-1>", lambda e: self.chrome.press(e) if e.y < px(80) else None)   # the logo area moves the window; the menu items stay clicks
        self.rail.bind("<B1-Motion>", lambda e: self.chrome.motion(e) if e.y < px(80) else None)
        self.header_drag = tk.Frame(r, bg=PAL["PAGE"], height=px(32))
        self.header_drag.place(x=px(RAIL_W + 1), y=0, width=px(W - RAIL_W - 1 - 92), height=px(32))
        self.header_drag.bind("<ButtonPress-1>", self.chrome.press)
        self.header_drag.bind("<B1-Motion>", self.chrome.motion)
        tk.Misc.lift(self.min_btn)
        tk.Misc.lift(self.close_btn)

    def _wbtn(self, kind, x):
        px = self.px
        c = tk.Canvas(self.root, width=px(46), height=px(32), bg=PAL["PAGE"], highlightthickness=0, bd=0, cursor="arrow")
        c.place(x=x, y=0)
        state = {"s": "rest"}

        def paint():
            c.delete("all")
            bg = {"rest": PAL["PAGE"], "hover": PAL["SURF"], "pressed": PAL["LINE"]}[state["s"]]
            fg = PAL["SEC"] if state["s"] == "rest" else PAL["TXT"]
            c.configure(bg=bg)
            if kind == "min":
                c.create_line(px(17), px(16), px(28), px(16), fill=fg)
            else:
                c.create_line(px(17), px(10), px(28), px(21), fill=fg)
                c.create_line(px(28), px(10), px(17), px(21), fill=fg)
        c.bind("<Enter>", lambda e: (state.update(s="hover"), paint()))
        c.bind("<Leave>", lambda e: (state.update(s="rest"), paint()))
        c.bind("<ButtonPress-1>", lambda e: (state.update(s="pressed"), paint()))
        c.bind("<ButtonRelease-1>", lambda e: (state.update(s="hover"), paint(), self.chrome.minimise() if kind == "min" else self.c.request_close()))
        paint()
        return c

    def _layout_drawer(self):
        px = self.px
        if not self._drawer_h():
            self.drawer.place_forget()
            self.pages[self.page].place_configure(height=0, relheight=1.0)
            return
        self.drawer.place(x=px(RAIL_W + 1), y=0, relwidth=1.0, width=-px(RAIL_W + 1), height=px(self._drawer_h()), rely=1.0, anchor="sw")
        self.drawer_head.configure(text=("v  Log" if self.log_open else ">  Log"))
        if self.log_open:
            self.log.pack(fill="both", expand=True, pady=(px(8), 0))
        else:
            self.log.pack_forget()
        self.pages[self.page].place_configure(height=-px(self._drawer_h()), relheight=1.0)
        self.drawer.lift()

    def _draw_rail(self):
        px, c, f = self.px, self.rail, self.fonts
        c.delete("all")
        logo = self._image("logo_title_156_%d.png" % (150 if self.k >= 1.5 else 100))
        y0 = 96
        if logo:
            c.create_image(px(RAIL_W) // 2, px(28), image=logo, anchor="n")
            y = px(28) + logo.height() + px(4)
            word, track = "DREAMCAST EVOLVED", px(2)
            width = sum(f["small"].measure(ch) for ch in word) + track * (len(word) - 1)
            x = px(RAIL_W) // 2 - width // 2
            for ch in word:
                if ch != " ":
                    c.create_text(x, y, text=ch, font=f["small"], fill=PAL["SEC"], anchor="nw")
                x += f["small"].measure(ch) + track
        else:
            c.create_text(px(24), px(28), text="HALO DCE", font=f["small"], fill=PAL["SEC"], anchor="nw")
            y0 = 80
        for i, name in enumerate(("PLAY", "BUILD", "SETUP", "SETTINGS")):
            y = px(y0 + i * 40)
            sel = name.lower() == self.page
            tag = f"nav_{name}"
            if sel:
                c.create_rectangle(0, y - px(8), px(4), y + px(22), fill=PAL["ACC"], outline="")
            c.create_text(px(24), y, text=name, font=f["body"], fill=PAL["TXT"] if sel else PAL["SEC"], anchor="nw", tags=tag)
            c.create_rectangle(0, y - px(8), px(RAIL_W), y + px(22), fill="", outline="", tags=tag)
            if name == "BUILD" and self.c.building:
                c.create_oval(px(150), y + px(5), px(157), y + px(12), fill=PAL["ACC"], outline="")
            c.tag_bind(tag, "<Button-1>", lambda e, n=name.lower(): self.select_page(n))
        c.create_text(px(24), px(H - 36), text=self.version_text, font=f["small"], fill=PAL["SEC"], anchor="nw")

    def _image(self, name):
        if name in self.keys:
            return self.keys[name]
        path = self.assets / name
        try:
            self.keys[name] = tk.PhotoImage(master=self.root, file=str(path))
        except Exception:
            self.keys[name] = None
        return self.keys[name]

    # ---- little widgets -----------------------------------------------------------------------------------------------------------
    def _label(self, parent, text, font="body", fg="TXT", **kw):
        return tk.Label(parent, text=text, font=self.fonts[font], fg=PAL[fg], bg=kw.pop("bg", PAL["PAGE"]), anchor="w", justify="left", **kw)

    def _link(self, parent, text, cmd, font="small", fg="SEC", underline=True, bg=None):
        lab = tk.Label(parent, text=text, font=self.fonts["link" if underline else font], fg=PAL[fg], bg=bg or parent.cget("bg"), cursor="hand2", anchor="w")
        lab.bind("<Button-1>", lambda e: cmd())
        return lab

    def _button(self, parent, text, cmd, w=220, h=48, enabled=True, kind="primary", font="button"):
        """A rounded flat button on a canvas: the accent fill, or the surface fill when it is disabled."""
        px = self.px
        bg = parent.cget("bg")
        c = tk.Canvas(parent, width=px(w), height=px(h), bg=bg, highlightthickness=0, bd=0, cursor="hand2" if enabled else "arrow")
        fill = PAL["ACC"] if enabled else PAL["LINE"]
        txt = PAL["ONACC"] if enabled else PAL["SEC"]
        self._round(c, 0, 0, px(w), px(h), px(6), fill)
        c.create_text(px(w) // 2, px(h) // 2, text=text, font=self.fonts[font], fill=txt)
        if enabled:
            c.bind("<Button-1>", lambda e: cmd())
        return c

    def _round(self, c, x0, y0, x1, y1, r, fill, outline=""):
        pts = [x0 + r, y0, x1 - r, y0, x1, y0, x1, y0 + r, x1, y1 - r, x1, y1, x1 - r, y1, x0 + r, y1, x0, y1, x0, y1 - r, x0, y0 + r, x0, y0]
        return c.create_polygon(pts, smooth=True, fill=fill, outline=outline)

    def _radio(self, parent, label, on, cmd, enabled=True, font="body"):
        px = self.px
        row = tk.Frame(parent, bg=parent.cget("bg"))
        d = tk.Canvas(row, width=px(16), height=px(16), bg=parent.cget("bg"), highlightthickness=0, bd=0, cursor="hand2" if enabled else "arrow")
        d.create_oval(px(1), px(1), px(15), px(15), outline=PAL["ACC"] if on else PAL["SEC"])
        if on:
            d.create_oval(px(5), px(5), px(11), px(11), fill=PAL["ACC"], outline="")
        d.pack(side="left")
        t = self._label(row, label, font=font, bg=parent.cget("bg"))
        t.pack(side="left", padx=(px(6), 0))
        if enabled:
            for w in (d, t):
                w.bind("<Button-1>", lambda e: cmd())
                w.configure(cursor="hand2")
        return row

    def _toggle(self, parent, label, on, cmd, enabled=True):
        px = self.px
        row = tk.Frame(parent, bg=parent.cget("bg"))
        b = tk.Canvas(row, width=px(16), height=px(16), bg=parent.cget("bg"), highlightthickness=0, bd=0, cursor="hand2" if enabled else "arrow")
        b.create_rectangle(px(1), px(2), px(15), px(16), outline=PAL["LINE"] if enabled else PAL["LINE"], fill=PAL["ACC"] if on else "")
        if on:
            b.create_line(px(4), px(9), px(7), px(12), px(12), px(5), fill=PAL["ONACC"], width=2)
        b.pack(side="left")
        t = self._label(row, label, font="body", fg="TXT" if enabled else "SEC", bg=parent.cget("bg"))
        t.pack(side="left", padx=(px(6), 0))
        if enabled:
            for w in (b, t):
                w.bind("<Button-1>", lambda e: cmd())
        return row

    def _modal(self, title, text, buttons):
        """An in-window dialog in the page's own look (the Stop dialog of the mock). Blocks the caller, returns the clicked button's value."""
        px = self.px
        veil = tk.Frame(self.root, bg=PAL["PAGE"])
        veil.place(x=px(RAIL_W + 1), y=px(32), width=px(W - RAIL_W - 1), height=px(H - 32 - self._drawer_h()))
        box = tk.Frame(veil, bg=PAL["SURF"], highlightbackground=PAL["LINE"], highlightthickness=1)
        box.place(x=px(40), y=px(40), width=px(480))
        self._label(box, title, bg=PAL["SURF"]).pack(anchor="w", padx=px(20), pady=(px(18), px(4)))
        self._label(box, text, font="small", fg="SEC", bg=PAL["SURF"], wraplength=px(440)).pack(anchor="w", padx=px(20))
        row = tk.Frame(box, bg=PAL["SURF"])
        row.pack(anchor="w", padx=px(20), pady=px(18))
        var = tk.StringVar(value="")
        result = {}
        for i, (label, value, kind) in enumerate(buttons):
            def pick(v=value, i=i):
                result["v"] = v
                var.set(str(i))
            if kind == "primary":
                b = self._button(row, label, pick, w=max(120, 14 * len(label) // 2 + 40), h=32, font="body")
                b.pack(side="left", padx=(0, px(20)))
            else:
                self._link(row, label, pick, fg="ERR" if kind == "danger" else "SEC", bg=PAL["SURF"], font="body").pack(side="left", padx=(0, px(20)))
        veil.lift()
        self.root.wait_variable(var)
        veil.destroy()
        return result.get("v")

    # ---- pages --------------------------------------------------------------------------------------------------------------------------
    def _page_head(self, f, title, sub):
        px = self.px
        self._label(f, title, font="title").place(x=px(GUTTER), y=px(58))
        if sub:
            self._label(f, sub, fg="SEC").place(x=px(GUTTER), y=px(96 - 2))

    def _draw_page(self, name):
        frame = self.pages[name]
        key = (name, repr(self._sig(name)))
        if self.keys.get("sig_" + name) == key:
            return
        self.keys["sig_" + name] = key
        for w in frame.winfo_children():
            w.destroy()
        getattr(self, "_page_" + name)(frame)

    def _sig(self, name):
        """What a redraw depends on: the model without callables and without the clock-driven progress text."""
        c = self.c
        if name == "play":
            m = dict(c.play_model())
            return m
        if name == "build":
            m = dict(c.build_model())
            p = m.pop("progress", None)
            m["has_progress"] = bool(p)
            if p:
                m["label"] = p["label"]
            return m
        if name == "setup":
            return [(r["id"], r["state"], r.get("detail"), tuple(a["label"] for a in r["actions"]), tuple(r.get("options") or ())) for r in c.setup_model()["rows"]]
        m = c.settings_model()
        return [(g["title"], tuple((i["key"], i["value"]) for i in g["items"])) for g in m["groups"]], m["auto_update"], m["badge"], m["updating"]

    def _page_play(self, f):
        px, c = self.px, self.c
        m = c.play_model()
        self._label(f, m["title"], font="title").place(x=px(GUTTER), y=px(58))
        y = 96
        if m.get("built"):
            self._label(f, m["built"], font="small", fg="SEC").place(x=px(GUTTER), y=px(y))
        if m["state"] == "noimage":
            self._label(f, m["line"], fg="SEC").place(x=px(GUTTER), y=px(96))
            self._button(f, m["button"], lambda: self.select_page("build")).place(x=px(GUTTER), y=px(150))
            self._link(f, m["other"], c.browse_image).place(x=px(GUTTER), y=px(216))
            self._cover(f, m, 262)
            return
        if m["state"] == "ready":
            self._emulator_menu(f, m).place(x=px(GUTTER), y=px(150))
            self._toggle(f, "Save the emulator's serial log", m["console"]["on"], lambda: c.set_console(not m["console"]["on"]), enabled=m["console"]["enabled"]).place(x=px(GUTTER), y=px(184))
            self._toggle(f, "Play with keyboard and mouse", m["km"]["on"], lambda: c.set_km(not m["km"]["on"]), enabled=m["km"]["enabled"]).place(x=px(GUTTER), y=px(208))
            self._button(f, m["button"], c.launch, enabled=m["enabled"]).place(x=px(GUTTER), y=px(232))
            self._link(f, m["other"], c.browse_image).place(x=px(GUTTER), y=px(298))
            self._bba(f, m, 298)
            self._cover(f, m, 344)
            return
        self._label(f, m["line"], fg="SEC").place(x=px(GUTTER), y=px(140))
        self._button(f, m["button"], c.open_output).place(x=px(GUTTER), y=px(180))
        if m.get("link"):
            self._link(f, m["link"], lambda: self.select_page(m["link_page"]), fg="ACC").place(x=px(GUTTER), y=px(244))
        else:
            self._label(f, m["note"], fg="TXT").place(x=px(GUTTER), y=px(244))
        self._link(f, m["other"], c.browse_image).place(x=px(GUTTER), y=px(290))
        self._bba(f, m, 290)
        self._cover(f, m, 336)

    def _bba(self, f, m, y):
        """F-BBA-BOOT: boot this image on a Dreamcast over the Broadband Adapter (tools/bba_boot.py)."""
        b = m.get("bba")
        if b:
            self._link(f, b["label"], self.c.boot_bba if b["enabled"] else (lambda: None), fg="SEC" if b["enabled"] else "LINE").place(x=self.px(GUTTER + 200), y=self.px(y))

    def _cover(self, f, m, y):
        """F-GDEMU-COVER: the GDemu menu's cover, NA / EU / JP as the Build page's Content row, and the link that writes it."""
        cov = m.get("cover")
        if not cov:
            return
        px, c = self.px, self.c
        self._label(f, cov["title"], font="small", fg="SEC").place(x=px(GUTTER), y=px(y))
        row = tk.Frame(f, bg=PAL["PAGE"])
        row.place(x=px(GUTTER), y=px(y + 20))
        for key, label in cov["options"]:
            self._radio(row, label, key == cov["selected"], lambda k=key: c.set_setting("GDEMU_COVER", k)).pack(side="left", padx=(0, px(34)))
        self._link(f, cov["link"], c.write_cover).place(x=px(GUTTER), y=px(y + 52))

    def _emulator_menu(self, parent, m):
        """'Flycast v' with a hairline: the emulator Play starts; a click opens the three choices."""
        px, c = self.px, self.c
        lab = tk.Label(parent, text=f"{m['emulator']}  ▾", font=self.fonts["body"], fg=PAL["TXT"], bg=PAL["PAGE"], cursor="hand2")
        menu = tk.Menu(parent, tearoff=0, bg=PAL["SURF"], fg=PAL["TXT"], activebackground=PAL["LINE"], activeforeground=PAL["TXT"], bd=0, relief="flat")
        for name, key in (("Flycast", "flycast"), ("Demul", "demul"), ("Ask me", "ask")):
            menu.add_command(label=name, command=lambda key=key: c.set_setting("EMU", key))
        lab.bind("<Button-1>", lambda e: menu.tk_popup(e.x_root, e.y_root))
        return lab

    def _page_build(self, f):
        px, c = self.px, self.c
        m = c.build_model()
        self._label(f, m["title"], font="title").place(x=px(GUTTER), y=px(58))
        self._label(f, m["subtitle"], fg="SEC").place(x=px(GUTTER), y=px(96))
        y = 140
        if m["error"]:
            self._label(f, m["error"][0], fg="ERR").place(x=px(GUTTER), y=px(y))
            self._label(f, m["error"][1]).place(x=px(GUTTER), y=px(y + 20))
            y += 64
        work = m.get("work")
        if work:   # a fetch, an install or a check runs: what it does now, for how long, and to wait
            y = 150
            self.prog = tk.Canvas(f, width=px(520), height=px(64), bg=PAL["PAGE"], highlightthickness=0, bd=0)
            self.prog.place(x=px(GUTTER), y=px(y))
            self._paint_work(work)
            self._label(f, "Wait here until it says done. Closing the launcher stops it.", fg="TXT").place(x=px(GUTTER), y=px(y + 78))
            self._label(f, "A slow step can be quiet for minutes. The bar keeps moving while it runs.", font="small", fg="SEC").place(x=px(GUTTER), y=px(y + 104))
            y += 140
        elif not m["building"]:
            self._label(f, "Content", font="small", fg="SEC").place(x=px(GUTTER), y=px(y))
            row = tk.Frame(f, bg=PAL["PAGE"])
            row.place(x=px(GUTTER), y=px(y + 20))
            for key, label in m["content"]["options"]:
                self._radio(row, label, key == m["content"]["selected"], lambda k=key: c.set_setting("BUILD_CONTENT", k)).pack(side="left", padx=(0, px(34)))
            y += 56
            self._cores(f, m["cores"], y)
            y += 104
        else:
            y = 150
            p = m.get("progress") or {"label": "Starting", "step": 0, "total": 0, "fraction": 0.0, "text": "", "started": ""}
            self.prog = tk.Canvas(f, width=px(520), height=px(48), bg=PAL["PAGE"], highlightthickness=0, bd=0)
            self.prog.place(x=px(GUTTER), y=px(y))
            self._paint_progress(p)
            self._link(f, "Stop", c.stop_build, font="body", fg="SEC").place(x=px(GUTTER), y=px(y + 58))
            self._label(f, p["started"], font="small", fg="SEC").place(x=px(GUTTER), y=px(y + 86))
            y += 114
        if not work:   # the long-build note does not belong under a fetch or an install
            self._label(f, m["long"], fg="TXT" if not m["building"] else "SEC", font="body" if not m["building"] else "small").place(x=px(GUTTER), y=px(y))
            self._label(f, m["background"], font="small", fg="SEC").place(x=px(GUTTER), y=px(y + 18))
        if m["last"] and not m["building"] and not work:
            self._label(f, m["last"], font="small", fg="SEC").place(x=px(GUTTER), y=px(y + 36))
            y += 18
        if not m["building"]:
            self._button(f, m["button"], c.start_build, enabled=m["button_enabled"]).place(x=px(GUTTER), y=px(y + 66))

    def _cores(self, f, m, y):
        px, c = self.px, self.c
        self._label(f, "Cores", font="small", fg="SEC").place(x=px(GUTTER), y=px(y))
        row = tk.Frame(f, bg=PAL["PAGE"])
        row.place(x=px(GUTTER), y=px(y + 20))

        def step(text, cmd, enabled):
            b = tk.Canvas(row, width=px(28), height=px(28), bg=PAL["PAGE"], highlightthickness=0, bd=0, cursor="hand2" if enabled else "arrow")
            self._round(b, 0, 0, px(28), px(28), px(5), PAL["SURF"], PAL["LINE"])
            b.create_text(px(14), px(14), text=text, font=self.fonts["button"], fill=PAL["TXT"] if enabled else PAL["SEC"])
            if enabled:
                b.bind("<Button-1>", lambda e: cmd())
            return b
        step("-", lambda: c.set_threads(m["use"] - 1), m["can_dec"]).pack(side="left")
        self._label(row, f"Build uses {m['use']} of {m['of']} cores", bg=PAL["PAGE"]).pack(side="left", padx=px(12))
        step("+", lambda: c.set_threads(m["use"] + 1), m["can_inc"]).pack(side="left")
        self._label(f, m["recommend_text"], font="small", fg="ACC").place(x=px(GUTTER), y=px(y + 56))
        self._label(f, m["hint"], font="small", fg="SEC").place(x=px(GUTTER), y=px(y + 72))
        if m["note"]:
            self._label(f, m["note"], font="small", fg="SEC").place(x=px(GUTTER), y=px(y + 88))

    def _paint_progress(self, p):
        px, c = self.px, self.prog
        c.delete("all")
        self._round(c, 0, 0, px(520), px(48), px(6), PAL["SURF"])
        w = max(px(12), int(px(520) * p["fraction"]))
        self._round(c, 0, 0, w, px(48), px(6), PAL["ACC"])
        c.create_text(px(16), px(24), text=p["label"], font=self.fonts["button"], fill=PAL["ONACC"], anchor="w")
        c.create_text(px(504), px(24), text=p["text"], font=self.fonts["body"], fill=PAL["TXT"], anchor="e")

    def _tick_progress(self):   # one timer for the whole window: the elapsed clock moves once a second, nothing else redraws
        self._timer = False
        if not self.c.building:
            return
        p = self.c.build_model().get("progress")
        if p and self.page == "build" and getattr(self, "prog", None) is not None:
            try:
                self._paint_progress(p)
            except tk.TclError:
                pass
        self._timer = True
        self.root.after(1000, self._tick_progress)

    def _paint_work(self, w):
        """The panel of a running fetch or install: its step and running time, a bar that keeps moving, and what it reports right now."""
        px, c = self.px, self.prog
        c.delete("all")
        self._round(c, 0, 0, px(520), px(40), px(6), PAL["SURF"])
        c.create_text(px(16), px(18), text=w["label"], font=self.fonts["button"], fill=PAL["TXT"], anchor="w")
        c.create_text(px(504), px(18), text=w["text"], font=self.fonts["body"], fill=PAL["TXT"], anchor="e")
        c.create_line(px(16), px(34), px(504), px(34), fill=PAL["LINE"], width=px(3))
        seg = px(120)
        start = (self._work_phase * px(12)) % (px(488) + seg) - seg
        c.create_line(px(16) + max(0, start), px(34), px(16) + min(px(488), start + seg), px(34), fill=PAL["ACC"], width=px(3))
        if w["report"]:
            c.create_text(px(16), px(54), text=w["report"], font=self.fonts["small"], fill=PAL["SEC"], anchor="w")

    def _tick_work(self):   # moves the bar ten times a second, only while a fetch or an install runs
        self._work_timer = False
        if not self.c.worker_busy:
            return
        self._work_phase += 1
        w = self.c.work_model()
        if w and self.page == "build" and getattr(self, "prog", None) is not None:
            try:
                self._paint_work(w)
            except tk.TclError:
                pass
        self._work_timer = True
        self.root.after(100, self._tick_work)

    def _page_setup(self, f):
        px, c = self.px, self.c
        m = c.setup_model()
        self._page_head(f, m["title"], m["subtitle"])
        y = 136
        rows = m["rows"]
        main_state = "pending"   # the state of the last main step: the line through an indented step follows it
        for i, r in enumerate(rows):
            sub = bool(r.get("sub"))   # an optional step under the one above: indented, a small dot of its own
            ind = px(30) if sub else 0
            cv = tk.Canvas(f, width=px(24) + ind, height=px(48), bg=PAL["PAGE"], highlightthickness=0, bd=0)
            cv.place(x=px(GUTTER), y=px(y))
            cx, st = px(7), r["state"]
            if sub:
                line = PAL["ACC"] if main_state in ("done", "skipped") else PAL["LINE"]
                cv.create_line(cx, 0, cx, px(48), fill=line)
                cv.create_line(cx, px(10), cx + ind - px(4), px(10), fill=PAL["ACC"] if st == "done" else PAL["LINE"])
                box = (cx + ind - px(4), px(6), cx + ind + px(4), px(14))
            else:
                main_state = st
                if i < len(rows) - 1:
                    cv.create_line(cx, px(18), cx, px(48), fill=PAL["ACC"] if st in ("done", "skipped") else PAL["LINE"])
                box = (cx - px(6), px(4), cx + px(6), px(16))
            dash = (box[0] + px(2), (box[1] + box[3]) // 2, box[2] - px(2), (box[1] + box[3]) // 2)
            if st == "done":
                cv.create_oval(*box, fill=PAL["ACC"], outline="")
            elif st == "current":
                cv.create_oval(*box, outline=PAL["ACC"], width=2)
            elif st == "skipped":
                cv.create_oval(*box, outline=PAL["ACC"])
                cv.create_line(*dash, fill=PAL["ACC"], width=2)
            else:
                cv.create_oval(cx - px(5), px(5), cx + px(5), px(15), outline=PAL["LINE"])
            self._label(f, r["title"], fg="TXT" if st != "pending" else "SEC").place(x=px(GUTTER + 28) + ind, y=px(y - 1))
            if r.get("options") is not None:
                orow = tk.Frame(f, bg=PAL["PAGE"])
                orow.place(x=px(GUTTER + 28), y=px(y + 18))
                for mode, label, on in r["options"]:
                    self._radio(orow, label, on, lambda mo=mode: c.set_setting("PLAY_MODE", mo), font="small").pack(side="left", padx=(0, px(22)))
            elif r["detail"]:
                self._label(f, r["detail"].split("\n")[0], font="small", fg="SEC").place(x=px(GUTTER + 28) + ind, y=px(y + 17))
            acts = [a for a in r["actions"] if a["fn"] is not None]
            if acts and (st in ("current", "skipped") or sub) and r["id"] not in ("mode",):
                first, rest = acts[0], acts[1:]
                if st == "skipped" and not sub:
                    self._link(f, first["label"], first["fn"], fg="SEC").place(x=px(GUTTER + 380), y=px(y + 6))
                else:
                    b = self._button(f, first["label"], first["fn"], w=90, h=28, enabled=not c.worker_blocks(first["fn"]), font="body")
                    b.place(x=px(GUTTER + 380), y=px(y))
                    for j, a in enumerate(rest[:1]):
                        self._link(f, a["label"], a["fn"], fg="SEC").place(x=px(GUTTER + 490), y=px(y + 6))
            y += 48
        queue = m.get("queue")
        if queue:   # one button for every step the launcher can do itself: it asks once, then runs them all
            self._button(f, queue["label"], queue["fn"], w=200, h=40, enabled=queue["enabled"], font="button").place(x=px(GUTTER), y=px(y + 14))

    def _page_settings(self, f):
        px, c = self.px, self.c
        m = c.settings_model()
        self._page_head(f, "Settings", "Saved as you change them.")
        y = 136
        for g in m["groups"]:
            self._label(f, g["title"].upper(), font="small", fg="SEC").place(x=px(GUTTER), y=px(y))
            y += 24   # the group header gap (Gouache)
            for it in g["items"]:
                tk.Frame(f, bg=PAL["LINE"], height=1).place(x=px(GUTTER), y=px(y), width=px(W - RAIL_W - 1 - 2 * GUTTER))
                self._label(f, it["label"]).place(x=px(GUTTER), y=px(y + 8))
                val = it["value"] or "Not set"
                self._label(f, val if len(val) < 52 else "..." + val[-49:], fg="SEC" if not it["value"] else "TXT").place(x=px(GUTTER + 180), y=px(y + 8))
                br = self._link(f, "Change" if it.get("text") else "Browse", lambda k=it["key"]: c.browse(k), font="body", fg="SEC", underline=False)
                br.place(x=px(W - RAIL_W - 1 - GUTTER - 46), y=px(y + 8))
                y += 36
            y += 10
        row = tk.Frame(f, bg=PAL["PAGE"])
        row.place(x=px(GUTTER), y=px(y))
        for label, fn in m["actions"]:
            self._link(row, label, fn, font="small", fg="SEC").pack(side="left", padx=(0, px(18)))
        self._toggle(f, "Check for updates automatically", m["auto_update"], lambda: c.set_auto_update(not m["auto_update"])).place(x=px(GUTTER), y=px(y + 26))
        if m["badge"]:
            self._label(f, m["badge"], font="small", fg="ACC").place(x=px(GUTTER + 280), y=px(y + 28))
            self._link(f, "Update now", c.update_now, fg="ACC").place(x=px(GUTTER + 280), y=px(y + 46))


def run(make_controller, **kw):
    view = TkView(make_controller, **kw)
    view.root.mainloop()
    return 0
