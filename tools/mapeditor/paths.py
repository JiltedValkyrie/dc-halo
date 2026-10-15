"""Workspace and asset paths, presence checks and the user-actionable 'assets missing' error."""
from dataclasses import dataclass, field
from pathlib import Path

from . import ROOT

MAP = "a10"

# (label, path relative to assets_build/<map>, required, command that produces it)
BUILD = "python tools/assets/build_a10.py --only {steps}"
_FILES = (
    ("models.pak", "models.pak", True, BUILD.format(steps="models")),
    ("models.json", "models.json", True, BUILD.format(steps="models")),
    ("bitmaps.pak", "bitmaps.pak", True, BUILD.format(steps="bitmaps")),
    ("bitmaps.json", "bitmaps.json", True, BUILD.format(steps="bitmaps")),
    ("bsp/bsp_index.json", "bsp/bsp_index.json", True, BUILD.format(steps="bsp")),
    ("tags.pak", "tags.pak", True, BUILD.format(steps="tags")),
    ("campaign/inventory.json", "campaign/inventory.json", True, BUILD.format(steps="campaign")),
    ("anims.pak", "anims.pak", False, BUILD.format(steps="anims")),
    ("impostors.pak", "impostors.pak", False, f"python tools/assets/bake_impostors.py --map {MAP} --preview"),
    ("impostors.json", "impostors.json", False, f"python tools/assets/bake_impostors.py --map {MAP} --preview"),
    ("campaign/a10.dccp", "campaign/a10.dccp", False, BUILD.format(steps="campaign-runtime")),
    ("campaign/cinematics.bin", "campaign/cinematics.bin", False, BUILD.format(steps="campaign-runtime,cinematics")),
    ("campaign/cinematic_anims.json", "campaign/cinematic_anims.json", False,
     BUILD.format(steps="campaign-runtime,cinematics")),
    ("campaign/scripted_impostors.json", "campaign/scripted_impostors.json", False,
     BUILD.format(steps="scripted-impostors")),
    ("campaign/scripted_impostors.pak", "campaign/scripted_impostors.pak", False,
     BUILD.format(steps="scripted-impostors")),
)


class AssetsMissing(RuntimeError):
    """Raised by Catalog.open when files the editor cannot work without are absent.

    `.missing` is a list of (label, path); `.commands` the distinct commands that create them (in the order to run);
    str(error) is the whole human message."""

    def __init__(self, missing, commands, extra=""):
        self.missing = list(missing)
        self.commands = list(commands)
        lines = ["dce-map-editor needs files from the Dreamcast asset build that are missing:"]
        lines += [f"  - {label}  ({path})" for label, path in self.missing]
        lines.append("Build them from the project root (needs the retail map: HALO_XISO in config/config.local):")
        lines += [f"  {cmd}" for cmd in self.commands]
        if extra:
            lines.append(extra)
        self.message = "\n".join(lines)
        super().__init__(self.message)


@dataclass(frozen=True)
class Paths:
    root: Path
    assets: Path = field(init=False)
    campaign: Path = field(init=False)
    bsp: Path = field(init=False)
    export_textures: Path = field(init=False)
    preview: Path = field(init=False)
    profiles: Path = field(init=False)

    def __post_init__(self):
        object.__setattr__(self, "root", Path(self.root))
        a = Path(self.root) / "assets_build" / MAP
        object.__setattr__(self, "assets", a)
        object.__setattr__(self, "campaign", a / "campaign")
        object.__setattr__(self, "bsp", a / "bsp")
        object.__setattr__(self, "export_textures", Path(self.root) / "export" / "3d" / "textures")
        object.__setattr__(self, "preview", a / "preview")
        object.__setattr__(self, "profiles", Path(self.root) / "assets_editable" / "dce-map-editor")

    def file(self, rel):
        return self.assets / rel

    @property
    def placements_json(self):
        return self.assets / "placements.json"

    def scan(self):
        """-> (missing_required, missing_optional): lists of (label, path, command)."""
        required, optional = [], []
        for label, rel, must, cmd in _FILES:
            if not (self.assets / rel).exists():
                (required if must else optional).append((label, self.assets / rel, cmd))
        if not any(self.bsp.glob("*.dcb")):
            required.append(("bsp/*.dcb", self.bsp, BUILD.format(steps="bsp")))
        if not self.export_textures.is_dir() or not any(self.export_textures.glob("*.png")):
            optional.append(("export/3d/textures", self.export_textures, "python tools/assets/export_3d.py"))
        return required, optional


def workspace_root(workspace=None):
    """The project root from an explicit path (the root itself or any folder inside it) or the repository this file is in."""
    if workspace is None:
        return ROOT
    p = Path(workspace).resolve()
    for q in (p, *p.parents):
        if (q / "assets_build").exists() or (q / "tools" / "assets").exists():
            return q
    return p


def check_assets(paths):
    """Raise AssetsMissing when a required file is absent; -> the list of missing optional (label, path, command)."""
    required, optional = paths.scan()
    if required:
        cmds = []
        for _, _, cmd in required:
            if cmd not in cmds:
                cmds.append(cmd)
        extra = ""
        if optional:
            extra = "\n".join(["Also missing (optional, the editor still starts without them):",
                               *("  " + line for line in optional_hints(optional))])
        raise AssetsMissing([(l, p) for l, p, _ in required], cmds, extra)
    return optional


def optional_hints(optional):
    """Human lines for missing optional files: what stops working and the command that restores it."""
    why = {"impostors": "card (impostor) previews and bake status", "cinematics": "the cutscene timelines",
           "dccp": "the gameplay layers (spawns, triggers, events, doors, starts)",
           "cinematic_anims": "cutscene animation clip names", "scripted": "animated-card (scripted clip) status",
           "anims": "idle poses for characters", "textures": "full-resolution textures (the Dreamcast-size ones are used)"}
    out = []
    for label, path, cmd in optional:
        topic = next((v for k, v in why.items() if k in label), label)
        out.append(f"{label} missing: {topic} unavailable -> {cmd}")
    return out
