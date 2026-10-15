"""OpenGL 3.3 core renderer of the map editor (PyOpenGL, no Qt widgets here: the viewport and the snapshot tool both drive it).

Pure-numpy helpers (geometry, cards) import without a GL context so they can be unit tested headless; `Renderer` needs a
current OpenGL context. PyOpenGL error checking is switched off (it costs a glGetError per call) unless MAPEDITOR_GL_DEBUG=1.
"""
import os

if not os.environ.get("MAPEDITOR_GL_DEBUG"):
    import OpenGL

    OpenGL.ERROR_CHECKING = False
    OpenGL.ERROR_LOGGING = False

from .geometry import frustum_planes, project_points, spheres_visible, aabbs_visible  # noqa: E402,F401
from .cards import card_quads  # noqa: E402,F401


def make_surface_format(samples=4, vsync=True):
    """QSurfaceFormat for the editor's GL widget: 3.3 core, 24 bit depth, 8 bit stencil, 4x MSAA, vsync."""
    from PySide6.QtGui import QSurfaceFormat

    fmt = QSurfaceFormat()
    fmt.setVersion(3, 3)
    fmt.setProfile(QSurfaceFormat.CoreProfile)
    fmt.setDepthBufferSize(24)
    fmt.setStencilBufferSize(8)
    fmt.setSamples(samples)
    fmt.setSwapInterval(1 if vsync else 0)
    return fmt


def __getattr__(name):   # Renderer imports PyOpenGL.GL: only pay for it when it is asked for
    if name == "Renderer":
        from .renderer import Renderer
        return Renderer
    raise AttributeError(name)
