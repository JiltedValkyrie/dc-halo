"""Workspace and asset paths, presence checks and the user-actionable 'assets missing' error."""
import re
from dataclasses import dataclass, field
from pathlib import Path

from . import ROOT

DEFAULT_MAP = "a10"

# (label, path relative to assets_build/<map>, required, command that produces it)
BUILD = "python tools/assets/build_a10.py --only {steps}"
BUILD_MAP = "python tools/assets/build_map.py --map {map_id} --only {steps}"


def _files(map_id):
    build = BUILD if map_id == DEFAULT_MAP else BUILD_MAP.replace("{map_id}", map_id)
    dccp = f"campaign/{map_id}.dccp"
    return (
        ("models.pak", "models.pak", True, build.format(steps="models")),
        ("models.json", "models.json", True, build.format(steps="models")),
        ("bitmaps.pak", "bitmaps.pak", True, build.format(steps="bitmaps")),
        ("bitmaps.json", "bitmaps.json", True, build.format(steps="bitmaps")),
        ("bsp/bsp_index.json", "bsp/bsp_index.json", True, build.format(steps="bsp")),
        ("tags.pak", "tags.pak", True, build.format(steps="tags")),
        ("campaign/inventory.json", "campaign/inventory.json", True, build.format(steps="campaign")),
        ("anims.pak", "anims.pak", False, build.format(steps="anims")),
        ("impostors.pak", "impostors.pak", False, f"python tools/assets/bake_impostors.py --map {map_id} --preview"),
        ("impostors.json", "impostors.json", False, f"python tools/assets/bake_impostors.py --map {map_id} --preview"),
        (dccp, dccp, False, build.format(steps="campaign-runtime")),
        ("campaign/cinematics.bin", "campaign/cinematics.bin", False, build.format(steps="campaign-runtime,cinematics")),
        ("campaign/cinematic_anims.json", "campaign/cinematic_anims.json", False,
         build.format(steps="campaign-runtime,cinematics")),
        ("campaign/scripted_impostors.json", "campaign/scripted_impostors.json", False,
         build.format(steps="scripted-impostors")),
        ("campaign/scripted_impostors.pak", "campaign/scripted_impostors.pak", False,
         build.format(steps="scripted-impostors")),
    )


def build_command(map_id, steps):
    """The command that builds `steps` of a map's assets."""
    return (BUILD if map_id == DEFAULT_MAP else BUILD_MAP.replace("{map_id}", map_id)).format(steps=steps)


def available_maps(root):
    """Ids of every assets_build/<id> the editor can open (models.pak + bsp/bsp_index.json): a10 first, then natural order."""
    base = Path(root) / "assets_build"
    found = []
    if base.is_dir():
        for d in base.iterdir():
            if d.is_dir() and (d / "models.pak").is_file() and (d / "bsp" / "bsp_index.json").is_file():
                found.append(d.name)
    def natural(name):
        return [int(t) if t.isdigit() else t for t in re.split(r"(\d+)", name)]
    found.sort(key=lambda n: (n != DEFAULT_MAP, natural(n)))
    return found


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
    map_id: str = DEFAULT_MAP
    assets: Path = field(init=False)
    campaign: Path = field(init=False)
    bsp: Path = field(init=False)
    export_textures: Path = field(init=False)
    preview: Path = field(init=False)
    profiles: Path = field(init=False)

    def __post_init__(self):
        object.__setattr__(self, "root", Path(self.root))
        a = Path(self.root) / "assets_build" / self.map_id
        object.__setattr__(self, "assets", a)
        object.__setattr__(self, "campaign", a / "campaign")
        object.__setattr__(self, "bsp", a / "bsp")
        object.__setattr__(self, "export_textures", self._export_base() / "textures")
        object.__setattr__(self, "preview", a / "preview")
        profiles = Path(self.root) / "assets_editable" / "dce-map-editor"
        object.__setattr__(self, "profiles", profiles if self.is_a10 else profiles / "maps" / self.map_id)

    @property
    def is_a10(self):
        return self.map_id == DEFAULT_MAP

    def _export_base(self):
        """export/3d (a10, legacy flat) or export/3d/<map>: where export_3d.py writes (import_3d.export_root)."""
        base = Path(self.root) / "export" / "3d"
        return base if self.is_a10 else base / self.map_id

    @property
    def reflection_file(self):
        """The per-material reflection choices (tools/assets/reflection_materials.file_path): next to the map's profile."""
        return self.profiles / "reflection_materials.json"

    @property
    def reflection_catalog(self):
        """Every material that qualified for reflection at the last convert (the converters write it beside the paks)."""
        return self.assets / "reflection_catalog.json"

    @property
    def dccp(self):
        return self.assets / "campaign" / f"{self.map_id}.dccp"

    @property
    def build_hint(self):
        return "python tools/assets/build_a10.py" if self.is_a10 else f"python tools/assets/build_map.py --map {self.map_id}"

    def file(self, rel):
        return self.assets / rel

    @property
    def placements_json(self):
        return self.assets / "placements.json"

    def scan(self):
        """-> (missing_required, missing_optional): lists of (label, path, command)."""
        required, optional = [], []
        for label, rel, must, cmd in _files(self.map_id):
            if not (self.assets / rel).exists():
                (required if must else optional).append((label, self.assets / rel, cmd))
        if not any(self.bsp.glob("*.dcb")):
            required.append(("bsp/*.dcb", self.bsp, _files(self.map_id)[4][3]))
        if not self.export_textures.is_dir() or not any(self.export_textures.glob("*.png")):
            optional.append((f"{self.export_textures.relative_to(self.root).as_posix()}", self.export_textures,
                             "python tools/assets/export_3d.py" + ("" if self.is_a10 else f" --map {self.map_id}")))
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


def rebuild_unavailable(paths):
    """'' when the editor may bake cards, run the disc build and import actors for this map; else the reason (non-a10 maps:
    those tools rewrite a10's pinned profile and cutscene files only)."""
    if getattr(paths, "is_a10", True):
        return ""
    return (f"Baking, the disc build and actor import only work on a10; {paths.map_id} is viewed here "
            f"(rebuild it with {paths.build_hint}).")
