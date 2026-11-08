"""Headless render-to-PNG of a map editor scene (QOffscreenSurface + QOpenGLContext + FBO) with the SAME renderer the viewport uses.

  python -m tools.mapeditor.snapshot --scene x10 --tick 1400 --out shot.png [--map a30] [--bsp a10a] [--select key,key] [--mode lit]
  python -m tools.mapeditor.snapshot --bsp a10a --placements --out level.png
  python -m tools.mapeditor.snapshot --model 420 --cards all --out marine_card.png          (one model on the grid origin)

Scene sources: --scene/--tick (cutscene actors at that tick, the BSP of that tick unless --bsp is given), or --placements with
--bsp (the level's placed objects). --cards default|all|none forces every entity to a card / model for comparisons. Camera: framed
on the entities (or --focus KEY / --select), looking along --yaw/--pitch degrees (default: at the front of the actors, from above), or
explicit --camera x,y,z,yaw,pitch (degrees), or --look-through (the cinematic camera of the tick, 4:3 letterboxed).
Needs a working OpenGL 3.3 driver; exit code 2 when no context can be created.
"""
import argparse
import math
import sys
from pathlib import Path

import numpy as np

from .camera import EditorCamera
from .render.geometry import letterbox_rect


class NoGL(RuntimeError):
    """No OpenGL 3.3 core context could be created (headless box without a GPU driver)."""


def ensure_app():
    from PySide6.QtGui import QGuiApplication
    app = QGuiApplication.instance()
    if app is None:
        from PySide6.QtWidgets import QApplication
        app = QApplication.instance() or QApplication(sys.argv[:1])
    return app


class OffscreenGL:
    """An OpenGL 3.3 core context on an offscreen surface, made current. Use as a context manager."""

    def __init__(self, samples=0):
        from PySide6.QtGui import QOffscreenSurface, QOpenGLContext, QSurfaceFormat
        ensure_app()
        fmt = QSurfaceFormat()
        fmt.setVersion(3, 3)
        fmt.setProfile(QSurfaceFormat.CoreProfile)
        fmt.setDepthBufferSize(24)
        fmt.setSamples(samples)
        self.context = QOpenGLContext()
        self.context.setFormat(fmt)
        if not self.context.create():
            raise NoGL("QOpenGLContext.create() failed (no OpenGL 3.3 core driver)")
        self.surface = QOffscreenSurface()
        self.surface.setFormat(self.context.format())
        self.surface.create()
        if not self.surface.isValid() or not self.context.makeCurrent(self.surface):
            raise NoGL("could not make the offscreen OpenGL context current")

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def close(self):
        try:
            self.context.doneCurrent()
        except Exception:  # noqa: BLE001
            pass
        self.surface.destroy()


def _target_fbo(width, height):
    from OpenGL import GL
    fbo = int(GL.glGenFramebuffers(1))
    rb = int(GL.glGenRenderbuffers(1))
    GL.glBindRenderbuffer(GL.GL_RENDERBUFFER, rb)
    GL.glRenderbufferStorage(GL.GL_RENDERBUFFER, GL.GL_RGBA8, width, height)
    GL.glBindFramebuffer(GL.GL_FRAMEBUFFER, fbo)
    GL.glFramebufferRenderbuffer(GL.GL_FRAMEBUFFER, GL.GL_COLOR_ATTACHMENT0, GL.GL_RENDERBUFFER, rb)
    return fbo, rb


def array_to_qimage(arr):
    from PySide6.QtGui import QImage
    h, w = arr.shape[:2]
    arr = np.ascontiguousarray(arr)
    return QImage(arr.data, w, h, 4 * w, QImage.Format_RGBA8888).copy()


def render_image(renderer, camera, size=(1280, 720), viewport=None, overlay=True, hover_key=None, letterbox=False,
                 marquee=None, speed_text=None, readout_lines=None):
    """Render with `renderer` (already initialised in the current context) -> QImage (overlay painted)."""
    from OpenGL import GL
    from PySide6.QtGui import QPainter
    w, h = int(size[0]), int(size[1])
    fbo, rb = _target_fbo(w, h)
    if hover_key is not None:
        renderer.set_hover(hover_key)
    renderer.pilot = renderer.pilot or bool(letterbox)
    renderer.render(camera, fbo, w, h, viewport)
    # textures stream in under a per-frame budget: draw again until everything is resident
    for _ in range(200):
        if not renderer.needs_redraw:
            break
        renderer.render(camera, fbo, w, h, viewport)
    image = array_to_qimage(renderer.read_pixels())
    GL.glBindFramebuffer(GL.GL_FRAMEBUFFER, 0)
    GL.glDeleteFramebuffers(1, [fbo])
    GL.glDeleteRenderbuffers(1, [rb])
    if overlay:
        p = QPainter(image)
        from .render.overlay import draw_overlay
        draw_overlay(p, renderer, camera, w, h, viewport, 1.0, hover_key, marquee, letterbox, speed_text,
                     renderer.show["game_view"], readout_lines=readout_lines)
        p.end()
    return image


def default_camera(renderer, yaw_deg=180.0, pitch_deg=-22.0, margin=1.35, aspect=16 / 9, fov_deg=75.0, focus_keys=None):
    """A camera framing the entities (or the BSP) looking along yaw/pitch (default: toward -X, i.e. at the fronts of actors)."""
    cam = EditorCamera(yaw=math.radians(yaw_deg), pitch=math.radians(pitch_deg), fov=math.radians(fov_deg), aspect=aspect)
    bounds = renderer.entity_bounds(focus_keys) if focus_keys is not None else renderer.focus_bounds()
    if bounds is None:
        bounds = renderer.scene_bounds()
    if bounds is not None:
        centre, radius = bounds
        cam.frame_bounds(centre, radius, margin)
    return cam


def parse_args(argv=None):
    ap = argparse.ArgumentParser(prog="python -m tools.mapeditor.snapshot", description=__doc__.split("\n\n")[0])
    ap.add_argument("--map", default="a10", help="map id of assets_build/<map> (default a10)")
    ap.add_argument("--out", required=True, help="PNG to write")
    ap.add_argument("--scene", choices=("x10", "x20", "x30"))
    ap.add_argument("--tick", type=int, default=0)
    ap.add_argument("--bsp", help="BSP name (a10a...) shown behind the entities; default: the BSP of the tick")
    ap.add_argument("--no-bsp", action="store_true")
    ap.add_argument("--placements", action="store_true", help="show the level placements of --bsp")
    ap.add_argument("--model", type=int, help="show one models.pak tag at the origin")
    ap.add_argument("--only-model", help="keep only entities of these model tags (comma separated)")
    ap.add_argument("--select", default="", help="comma separated entity keys to select")
    ap.add_argument("--hover", default=None)
    ap.add_argument("--focus", default=None, help="comma separated keys to frame (default: all entities / the selection)")
    ap.add_argument("--mode", choices=("lit", "unlit", "wireframe", "representation"), default="lit")
    ap.add_argument("--cards", choices=("default", "all", "none"), default="default")
    ap.add_argument("--card-keys", default="", help="comma separated entity keys forced to Card (like a profile override)")
    ap.add_argument("--model-keys", default="", help="comma separated entity keys forced to Model")
    ap.add_argument("--size", default="1280x720")
    ap.add_argument("--camera", help="x,y,z,yaw_deg,pitch_deg")
    ap.add_argument("--yaw", type=float, default=180.0)
    ap.add_argument("--pitch", type=float, default=-22.0)
    ap.add_argument("--margin", type=float, default=1.35)
    ap.add_argument("--fov", type=float, default=75.0, help="horizontal field of view, degrees")
    ap.add_argument("--labels", choices=("off", "selected", "all"), default="selected")
    ap.add_argument("--no-grid", action="store_true")
    ap.add_argument("--bounds", action="store_true")
    ap.add_argument("--look-through", action="store_true", help="the cinematic camera of --tick, letterboxed 4:3")
    ap.add_argument("--exposure", type=float, default=None)
    ap.add_argument("--bsp-floor", type=float, default=None,
                    help="lift of the dark baked BSP light. Default: as the game: 0 for a cutscene and the a10_space BSP, 0.10 (the campaign "
                         "walk floor) for level placements")
    ap.add_argument("--full-textures", action="store_true", help="the full-resolution texture exports (the console never shows them)")
    ap.add_argument("--no-context", action="store_true",
                    help="a cutscene without the static .pl props the game draws around the actors (--no-bsp drops them too)")
    ap.add_argument("--samples", type=int, default=4)
    return ap.parse_args(argv)


def gather(catalog, args):
    """-> (entities, bsp_data or None, camera_state or None)."""
    from .catalog import Entity
    entities, bsp, cam_state = [], None, None
    bsp_name = args.bsp
    if args.scene:
        tl = catalog.timeline(args.scene)
        entities = tl.entities_at(args.tick)
        if bsp_name is None:
            bsp_name = tl.bsp_at(args.tick)
        cam_state = tl.camera_at(args.tick)
        if bsp_name is not None and not args.no_context and not args.no_bsp:   # the static .pl props the game draws around the actors
            from .catalog import context_entities
            entities = entities + context_entities(catalog.placements(catalog.bsp_index(bsp_name)), entities)
    if args.placements:
        entities = catalog.placements(catalog.bsp_index(bsp_name) if bsp_name is not None else None)
    if args.model is not None:
        name = catalog.model_name(args.model)
        entities = [Entity("pl:scenery:0", "placement", name.split("\\")[-1], "scenery", args.model, name, (0.0, 0.0, 0.0),
                           (0.0, 0.0, 0.0))]
    if bsp_name is not None and not args.no_bsp:
        bsp = catalog.bsp(bsp_name)
    if args.only_model:
        keep = {int(x) for x in args.only_model.split(",")}
        entities = [e for e in entities if e.model_tag in keep]
    if args.cards != "default":
        for e in entities:
            e.override = "card" if args.cards == "all" else "mesh"
    for e in entities:
        if e.key in {k for k in args.card_keys.split(",") if k}:
            e.override = "card"
        elif e.key in {k for k in args.model_keys.split(",") if k}:
            e.override = "mesh"
    return entities, bsp, cam_state


def main(argv=None):
    args = parse_args(argv)
    from .catalog import Catalog
    catalog = Catalog.open(map_id=args.map)
    size = tuple(int(x) for x in args.size.lower().split("x"))
    entities, bsp, cam_state = gather(catalog, args)
    known = {e.key for e in entities}
    for option in ("select", "focus", "hover", "card_keys", "model_keys"):
        missing = [k for k in (getattr(args, option) or "").split(",") if k and k not in known]
        if missing:
            print(f"snapshot: warning: --{option.replace('_', '-')} keys not among the {len(entities)} entities shown: "
                  f"{', '.join(missing)}", file=sys.stderr)
    try:
        gl = OffscreenGL()
    except NoGL as e:
        print(f"snapshot: {e}", file=sys.stderr)
        return 2
    with gl:
        from .render.renderer import Renderer
        r = Renderer(samples=args.samples)
        r.initialize()
        r.set_catalog(catalog)
        r.set_environment(bsp)
        r.set_entities(entities)
        r.set_selection({k for k in args.select.split(",") if k})
        r.set_view_mode(args.mode)
        r.set_show(labels=args.labels, bounds=args.bounds, grid=not args.no_grid)
        floor = args.bsp_floor
        if floor is None:      # what the game does: no lift in cinematics and in space, the 0.10 campaign floor in walk mode
            floor = 0.0 if args.scene or (bsp is not None and bsp.name == "a10_space") else 0.10
        r.set_show(exposure=args.exposure, bsp_floor=floor, cinematic=bool(args.scene),
                   texture_source="auto" if args.full_textures else "pak")
        viewport, letterbox = None, False
        aspect = size[0] / size[1]
        if args.look_through and cam_state is not None:
            viewport, letterbox = letterbox_rect(*size), True
            cam = EditorCamera(aspect=4.0 / 3.0)
            cam.apply_camera_state(cam_state, "port")
        elif args.camera:
            x, y, z, yaw, pitch = (float(v) for v in args.camera.split(","))
            cam = EditorCamera((x, y, z), math.radians(yaw), math.radians(pitch), math.radians(args.fov), aspect=aspect)
        else:
            focus = {k for k in (args.focus or "").split(",") if k} or (set(r_key for r_key in args.select.split(",") if r_key) or None)
            cam = default_camera(r, args.yaw, args.pitch, args.margin, aspect, args.fov, focus)
            if focus is None and entities == [] and bsp is not None:
                start = bsp.start
                cam = EditorCamera((start[0], start[1], start[2] + 0.6), start[3], 0.0, math.radians(args.fov), aspect=aspect)
        image = render_image(r, cam, size, viewport, True, args.hover, letterbox)
        r.dispose()
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    image.save(str(out))
    print(f"snapshot: wrote {out} ({size[0]}x{size[1]}, {len(entities)} entities, bsp {bsp.name if bsp else '-'}, {r.gl_info})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
