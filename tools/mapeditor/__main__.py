"""python -m tools.mapeditor  (from the project root)."""
import sys

INSTALL_HINT = "python -m pip install PySide6-Essentials PyOpenGL numpy pillow"


def run() -> int:
    try:
        from .app import main
    except ImportError as error:
        print(f"The map editor could not start: {error}\nInstall what it needs with:\n  {INSTALL_HINT}", file=sys.stderr)
        return 1
    return main()


if __name__ == "__main__":
    sys.exit(run())
