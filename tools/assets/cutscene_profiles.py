#!/usr/bin/env python3
"""Saved map/cutscene editor settings, build-version pin, validator and card availability.

Profile schema 3 (schema 1 and 2 files load transparently, a missing list means none):
  { schema, id, name, created_utc, baseline, source_fingerprint,
    actors:     [{scene, object_index, object_name, representation?, model_tag?, model_name?, variant?, lod?, cutscene_hidden?,
                  offset?, yaw_offset?, hero?, dynamic_lights?}],
    placements: [{kind, block_index, name?, model_tag, pos:[x,y,z], representation?, cull_distance?, disabled?, lod?,
                  cutscene_hidden?, offset?, yaw_offset?, halo?}],
    spawns:     [{id, encounter, squad, disabled?, model_tag?, model_name?, lod?}] }
  lod: 'high' | 'low' (absent = Auto): the per-instance character LOD (src/level.c placement_t.lod; a Dreamcast departure,
  docs/PERF_NOTES.md). Baked as cinematics.bin OP_LOD (actors), .pl byte 29 bits 2-3 (placements) and campaign spawn
  flags bits 1-2 (spawns); codes 1 high / 2 low.
  spawns: AI spawn rows of campaign/a10.dccp (id = row index, names from campaign/runtime_audit.json). `disabled: true`
  leaves the spawn out of the Dreamcast build (convert_campaign.py writes CAMPAIGN_SPAWN_DISABLED); `model_tag` draws the
  actor with another model (the row's model_tag in the package; health, shield, size and behaviour stay those of the
  original actor kind). `offset` [dx, dy, dz] wu (at most OFFSET_MAX each) moves the spawn: convert_campaign adds it to the row's starting position only (#320 D2; the patrol
  waypoints and the facing stay: the actor starts elsewhere and walks the original route). Key 'gp:spawn:<id>'.
Representation vocabulary: "Default" = no representation key / no row (port policy decides), "Model" = 'mesh', "Card" = 'card'.
Legacy 'source' rows are read as Default.
Schema 3 placement fields (Dreamcast departures the user asks for; OpenCE has neither, docs/DCE_MAP_EDITOR.md):
  cull_distance  world units (0.1 wu steps, at most CULL_MAX); the runtime stops drawing the placement beyond it instead of
                 its MODEL_FAR / CARD_FAR default (src/level.c placement_reach). Written to .pl bytes 30-31 as u16 x10.
  disabled       true: the row is left out of every .pl (the object does not exist on the Dreamcast).
cutscene_hidden (actors and placements): true = 'Hide in cutscene'. The object still exists (it moves, speaks, carries what is
  attached to it, collides in gameplay) but a cutscene never draws it, and a model nothing visible uses loads no texture or card
  there (src/level.c cinema_invisible). Gameplay draws a placement as before. OpenCE draws every object (render_objects.c
  render_object_list): a Dreamcast VRAM / fill departure . Baked as cinematics.bin OP_HIDE (actors) and .pl byte
  29 bit 4 (placements).

draw_off (placements only): true = 'Draw: off (still in game)'. The object is still loaded and stays in the game (collision, door / device state, script create /
  destroy / alive) but gameplay never draws it. Cutscenes ignore it (a cinematic keeps its own budget). OpenCE draws every object (render_objects.c
  render_object_list): a Dreamcast draw-cost departure . Baked as .pl byte 29 bit 6 (src/level.c PL_NO_DRAW).

hero (actors only): 'on' | 'off' (absent = the rules): the 'Hero shadow' checkbox. The WORLD SERIES / CALIBUR / HIGH shadow volumes go to the hero list
  (the Chief, Keyes, Johnson, the speaking pilot, engineer and crew: src/shadow.c shadow_character_class); 'on' puts this actor on it (a hostile
  or an extra too, never Cortana), 'off' takes it off. A Dreamcast budget choice, OpenCE has one shadow rule. Baked as cinematics.bin OP_HERO
  (aux 1 on / 2 off), src/cinematic.c actor->shadow_hero, src/level.c placement_t.shadow_hero. Actors only: gameplay characters have no profile row.

character_lod_distance (profile-wide, #321): ONE number of world units (4 .. 255; absent or 0 = the game's 12): the distance past which a character that is not a hero or movie star
  draws its low version (src/level.c ACTOR_LOW_DISTANCE). Not per actor (the per-actor `lod` high / low overrides it). Baked into map.bin's pad word in 1/16 wu (export_map_info.py).

dynamic_lights (actors only, #318): 'off' = the actor takes no dynamic lights in the cutscene (it keeps the baked room glow); absent = Automatic (lit by nearby lights). No default
  by name: the player picks the characters (Chief, Cortana, ...). A Dreamcast frame-time departure (OpenCE lights every object). Baked as cinematics.bin OP_LIGHTS (op 45, aux 1).

offset / yaw_offset (actors and placements): nudge an object that sits in a bad spot on the Dreamcast. `offset` is [dx, dy, dz]
  world units added to the position (0.1 wu steps, at most OFFSET_MAX each), `yaw_offset` degrees added to the yaw (1 degree
  steps, at most YAW_OFFSET_MAX). Absent = none. A user departure, OpenCE has no per-instance offset. Baked as cinematics.bin
  OP_OFFSET (actors; applied after the floor snap, children mounted on the actor follow) and into the .pl row position / yaw
  (placements, so it holds in gameplay too). The row's `pos` stays the SCENARIO position (the staleness check). Machines and
  controls refuse it (doors bind to their position, mission scripts address them by name).

halo (placements only): a camera-facing soft additive glow disc at the object, the same primitive the gallery viewer already
  draws on Cortana (src/level.c gallery_halo_draw, SH4DER-CORE's feathered disc). A dict {brightness, size, feather, depth, hue,
  x, y, z, top}, all optional; absent or brightness 0/absent = no halo (zero bytes of behaviour change, matches `offset`'s
  "absent = none"). brightness: the disc's intensity, HALO_BRIGHT_MAX at most. size: its radius in world units, HALO_SIZE_MAX at
  most. feather: 0..1, the edge falloff (0 hard edge, 1 fully soft). depth: world units the disc is pulled toward the camera so
  it sorts over nearer translucent geometry, HALO_DEPTH_MAX at most. hue: 0..360 degrees on the same ramp Cortana's halo uses.
  x / y / z: offset from the placement's position, world units, HALO_OFFSET_MAX each. top: true = DRAW ON TOP (depth compare
  ALWAYS, over everything, never culled by what is in front); false/absent = DRAW TEST (the default: depth tested, so a wall or
  another opaque object in front of it hides it, matching the gallery viewer's TEST/ON TOP wording). A user departure: OpenCE
  has no per-object sprite glow (render_objects.c render_object_list draws every object as its mesh only). Drawn in real
  gameplay (campaign, FIREFIGHT, OUTPOST all share src/level.c draw_models), not only the PC gallery viewer, and it draws
  through the same per-frame vertex budget and placement culling as everything else draw_models shows: a halo on a placement
  the engine has already culled out never draws. Baked into the .pl row (bytes 32-47); older 32-byte .pl files have no halo
  bytes at all and are read as if none of their rows had one.

Keys: cutscene actor 'cs:<scene>:<object_index>', level placement 'pl:<kind>:<block_index>'.

The source fingerprint hashes IDENTITY inputs only (campaign/inventory.json, campaign/scripts.json): baking a card or
reconverting a model never invalidates a saved version. Schema-1 versions carry the old five-file fingerprint; they stay
loadable (see ProfileStore.status). Validation by names/positions, not by fingerprint alone, decides staleness.

validate_profile raises ProfileError (a ValueError) on any ERROR issue, for builds; check_profile returns every Issue
(error/warning/info) for the editor. An unsatisfiable card request is only a WARNING: the runtime degrades to mesh.
"""
from __future__ import annotations

import copy
from dataclasses import dataclass, field
from datetime import datetime, timezone
from functools import cached_property
import hashlib
import json
from pathlib import Path
import struct
import uuid
import zlib

ROOT = Path(__file__).resolve().parents[2]
PROJECT = ROOT / "assets_editable" / "dce-map-editor"
LEGACY_PROJECT = ROOT / "assets_editable" / "cutscene-editor"   # pre-rename folder, moved once by migrate_project_dir()
VERSIONS = PROJECT / "versions"
DEFAULTS = PROJECT / "defaults"
WORKING = PROJECT / "working.json"
PROJECT_FILE = PROJECT / "project.json"
SCHEMA = 3
SUPPORTED_SCHEMAS = (1, 2, 3)
RECOMMENDED_DIR = ROOT / "tools" / "mapeditor" / "recommended"   # Recommended Settings: her pinned version of each map (profiles/<map>.json) and reflection files
RECOMMENDED_NAME = "Recommended Settings"
CULL_UNIT = 0.1          # .pl bytes 30-31: u16 in tenths of a world unit (0 = default)
CULL_MAX = 65535 * CULL_UNIT
OFFSET_UNIT = 0.1        # profile offset: world units, 0.1 wu steps
OFFSET_MAX = 500.0       # per axis, wu (#288: was 100; an actor placed far from where he belongs needs more. NaN, infinity and anything past it stay refused; src/cinematic.c apply validation holds the same 500)
YAW_OFFSET_MAX = 180.0   # degrees, 1 degree steps
# .pl bytes 32-47 (halo): fixed-point ranges, chosen so every field fits one byte except the offset (reuses OFFSET_UNIT).
HALO_BRIGHT_MAX = 2.0     # u8 / 127.5: 0 = off, matches gallery_ui.h GH_BRIGHT's practical range
HALO_SIZE_MAX = 6.0       # u8 x (HALO_SIZE_MAX / 255), world units
HALO_DEPTH_MAX = 12.0     # u8 x (HALO_DEPTH_MAX / 255), world units
HALO_OFFSET_MAX = 100.0        # the halo's x/y/z share the offset field's UNIT only: the .pl halo bytes are s16 tenths and stay at +-100 wu (the move offset's range is OFFSET_MAX above)
# Kinds the scripts address by object name (devices): removing one would strand a door/control event. Validator error.
NEVER_DISABLE_KINDS = ("machine", "control")
# Only characters, vehicles and props are ever cards. Doors, gates, lifts and the other device machines and controls are always
# meshes: the editor refuses Card for them, a profile that holds one is corrected when it loads (upgrade_profile), and the .pl
# writer stores Model for every such placement (convert_placements.py), src/level.c ignores a card request for them as well.
NEVER_CARD_KINDS = NEVER_DISABLE_KINDS
import campaign_maps   # noqa: E402
SCENES = tuple(row[0] for row in campaign_maps.cinematic_scenes(campaign_maps.load("a10")))   # a10's scene table (campaign_maps/a10.py CINEMATIC_SCENES)
IDENTITY_FILES = ("campaign/inventory.json", "campaign/scripts.json")
LEGACY_FILES = ("campaign/inventory.json", "campaign/scripts.json", "models.json", "bitmaps.json", "impostors.json")
SOURCE_FILES = IDENTITY_FILES   # kept name: what source_fingerprint hashes

# placement kind -> (id written to .pl byte 28, inventory table, palette table)
PLACEMENT_KINDS = {
    "scenery": (0, "scenery", "scenery palette"), "biped": (1, "bipeds", "biped palette"),
    "vehicle": (2, "vehicles", "vehicle palette"), "equipment": (3, "equipment", "equipment palette"),
    "weapon": (4, "weapons", "weapon palette"), "machine": (5, "machines", "machine palette"),
    "control": (6, "controls", "control palette"), "light_fixture": (7, "light fixtures", "light fixture palette"),
}
KIND_BY_ID = {v[0]: k for k, v in PLACEMENT_KINDS.items()}
# Campaign mode never loads .pl biped/vehicle rows (src/level.c load_models: `campaign_mode && (kind==1 || kind==2)`).
CAMPAIGN_PL_KINDS = ("scenery", "equipment", "weapon", "machine", "control", "light_fixture")
# Advisory only: model family folders each object kind normally uses. Crossing it is a warning, not a build failure.
MODEL_FAMILIES = {
    "biped": {"characters"}, "vehicle": {"vehicles", "scenery"},
    "weapon": {"weapons"}, "equipment": {"powerups", "weapons"},
    "machine": {"devices", "scenery"}, "control": {"devices", "scenery"},
    "light_fixture": {"devices", "scenery"},
    "scenery": {"scenery", "devices", "powerups", "effects", "cinematics"},
}
# Same rules as tools/assets/bake_impostors.py EXCLUDE and bake_scripted_impostors.py HEROES (tests pin the equality).
EXCLUDE_PREFIXES = ("sky\\", "\\fp\\", "scenery\\halo\\halo", "scenery\\planets\\", "effects\\",
                    "single_marker", "point light", "emitters\\", "blast bolt", "\\custom\\", "characters\\cortana\\")
HERO_PREFIXES = ("characters\\captain\\", "characters\\cyborg\\")
VEHICLE_PREFIXES = ("vehicles\\", "scenery\\vehicles\\")   # vehicle models: a model by default, like everything else (Card allowed)
# Atlas sizes (docs/IMPOSTORS.md): DCIM 512 side / 256 side blobs; scripted DCIA clips ~92 KB.
STATIC_ATLAS_BYTES = 91574
SMALL_ATLAS_BYTES = 26038
CLIP_ATLAS_BYTES = 92150
CINEMA_CARD_CAP = 4096 * 1024     # src/level.c CARD_VRAM_MAX in cinema mode
GAMEPLAY_CARD_CAP = 2048 * 1024
CARD_RESERVE = 768 * 1024         # src/level.c CARD_VRAM_RESERVE: free VRAM that must remain after an atlas upload

READY, NEEDS_STATIC_BAKE, NEEDS_SCRIPTED_BAKE = "READY", "NEEDS_STATIC_BAKE", "NEEDS_SCRIPTED_BAKE"
EXCLUDED, HERO_UNBAKED = "EXCLUDED", "HERO_UNBAKED"
ERROR, WARNING, INFO = "error", "warning", "info"

HELD_BASE = 0x8000   # build_cinematics.py HELD_BASE, src/cinematic.h CINEMATIC_HELD_BASE
PART_OBJECT_BASE = 0x7000   # build_cinematics.py PART_OBJECT_BASE: objects an effect part makes, no scenario object
OP_BSP, OP_CAMERA, OP_CREATE, OP_DESTROY, OP_RECORDING, OP_CLEAR, OP_REPRESENTATION = 1, 2, 3, 4, 16, 10, 18


# ---------------------------------------------------------------- small helpers
def is_vehicle_model(name: str) -> bool:
    return str(name).startswith(VEHICLE_PREFIXES)


def is_excluded_model(name: str) -> bool:
    return any(e in str(name) for e in EXCLUDE_PREFIXES)


def is_hero_model(name: str) -> bool:
    return any(h in str(name) for h in HERO_PREFIXES)


def model_family(name: str) -> str:
    return str(name).split("\\", 1)[0]


def normalize_object_kind(object_type: str) -> str:
    """Inventory 'object type' ('device machine', 'scenery', ...) -> placement kind ('machine', ...)."""
    text = str(object_type).strip().lower()
    if text.startswith("device "):
        text = text[7:]
    return text.replace(" ", "_")


def normalize_representation(value) -> str | None:
    """None/'source'/'default' -> None (Default); 'mesh'/'model' -> 'mesh'; 'card' -> 'card'."""
    if value is None or value in ("", "source", "default", "Default"):
        return None
    if value in ("mesh", "model", "Model"):
        return "mesh"
    if value in ("card", "Card"):
        return "card"
    raise ValueError(f"unknown representation {value!r}")


# Per-instance character LOD (docs/DCE_MAP_EDITOR.md): None = Auto (src/level.c character LOD rule), 'high' = never lowered,
# 'low' = always the low version. The binary code is src/level.c PLACEMENT_LOD_AUTO / _HIGH / _LOW.
LOD_CODE = {None: 0, "high": 1, "low": 2}


def normalize_lod(value) -> str | None:
    """None/''/'auto' -> None (Auto); 'high' -> 'high'; 'low' -> 'low'."""
    if value is None or value in ("", "auto", "Auto"):
        return None
    if value in ("high", "High"):
        return "high"
    if value in ("low", "Low"):
        return "low"
    raise ValueError(f"unknown lod {value!r}")


HERO_CODE = {None: 0, "on": 1, "off": 2}


def normalize_hero(value) -> str | None:
    """None/''/'auto' -> None (the rules); 'on' / True -> 'on'; 'off' / False -> 'off'."""
    if value is None or value in ("", "auto", "Auto"):
        return None
    if value is True or value in ("on", "On"):
        return "on"
    if value is False or value in ("off", "Off"):
        return "off"
    raise ValueError(f"unknown hero {value!r}")


# #299 (Halo: DCE DEPARTURE,: OpenCE object_lights.c picks the lights of an object by distance and brightness only): a placement that owns a light may keep that light
# off one class of thing. The profile row's `light_mask` lists the classes the light does NOT affect; absent = every class (the default, nothing changes). Bit values =
# src/dynlight.h DYNLIGHT_CLASS_*, written into bits 8..15 of the light's flags in bsp/<name>.dyl (tools/assets/export_dynamic_lights.py).
LIGHT_CLASSES = ("characters", "vehicles", "scenery", "pickups", "level")
LIGHT_CLASS_BITS = {name: 1 << i for i, name in enumerate(LIGHT_CLASSES)}


def normalize_light_mask(value) -> list | None:
    """#299: None / '' / [] -> None (the light affects everything); else the class names it leaves out, in LIGHT_CLASSES order without repeats. ValueError for a name that is not a
    class or for all five (a light that lights nothing is a removed light: say so with 'disabled')."""
    if value is None or value == "" or value == []:
        return None
    if isinstance(value, str) or not isinstance(value, (list, tuple, set)):
        raise ValueError(f"light_mask {value!r} must be a list of {', '.join(LIGHT_CLASSES)}")
    names = []
    for v in value:
        name = str(v).strip().lower()
        if name not in LIGHT_CLASS_BITS:
            raise ValueError(f"unknown light class {v!r} ({', '.join(LIGHT_CLASSES)})")
        if name not in names:
            names.append(name)
    if len(names) == len(LIGHT_CLASSES):
        raise ValueError("light_mask leaves out every class: a light that affects nothing is a disabled placement")
    names.sort(key=LIGHT_CLASSES.index)
    return names or None


def light_mask_bits(value) -> int:
    """The bit set of a normalized (or raw) light_mask: 0 for None."""
    return sum(LIGHT_CLASS_BITS[n] for n in (normalize_light_mask(value) or ()))


def row_light_mask(row) -> list | None:
    """normalize_light_mask of a profile row's `light_mask`, None when absent or invalid (the validator reports an invalid one)."""
    try:
        return normalize_light_mask((row or {}).get("light_mask"))
    except ValueError:
        return None


def normalize_dynamic_lights(value) -> str | None:
    """#318: None / '' / 'auto' / 'automatic' -> None (Automatic: lit by nearby lights); 'off' / False -> 'off' (the actor keeps the room's glow only). No other value."""
    if value is None or str(value).strip().lower() in ("", "auto", "automatic"):
        return None
    if value is False or str(value).strip().lower() == "off":
        return "off"
    raise ValueError(f"unknown dynamic_lights {value!r} (automatic or off)")


CHARACTER_LOD_DEFAULT = 12.0       # src/level.c ACTOR_LOW_DISTANCE: what an absent / 0 `character_lod_distance` means
CHARACTER_LOD_RANGE = (4.0, 255.0)  # wu; map.bin holds it in 1/16 wu (64 .. 4080, tools/assets/export_map_info.py char_lod16)


def normalize_character_lod_distance(value) -> float | None:
    """#321: the profile's ONE universal character LOD distance (wu): None / 0 / '' -> None (the game's default 12); else a number within 4 .. 255, rounded to 0.1. ValueError otherwise."""
    if value is None or value is False or value == "" or value == 0:
        return None
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise ValueError(f"character_lod_distance {value!r} must be a number of world units")
    v = float(value)
    if v != v or not CHARACTER_LOD_RANGE[0] <= v <= CHARACTER_LOD_RANGE[1]:
        raise ValueError(f"character_lod_distance {value!r} must be 0 (the default {CHARACTER_LOD_DEFAULT:g}) or {CHARACTER_LOD_RANGE[0]:g} .. {CHARACTER_LOD_RANGE[1]:g} world units")
    return round(v, 1) + 0.0


def hero_code(row) -> int:
    """The binary OP_HERO aux (0 rules / 1 on / 2 off) of a profile row; an unknown value is the rules (the validator reports it)."""
    try:
        return HERO_CODE[normalize_hero((row or {}).get("hero"))]
    except ValueError:
        return 0


def lod_code(row) -> int:
    """The binary LOD code (0 auto / 1 high / 2 low) of a profile row; an unknown value is Auto (the validator reports it)."""
    try:
        return LOD_CODE[normalize_lod((row or {}).get("lod"))]
    except ValueError:
        return 0


def actor_key(scene: str, object_index: int) -> str:
    return f"cs:{scene}:{int(object_index)}"


def placement_key(kind: str, block_index: int) -> str:
    return f"pl:{kind}:{int(block_index)}"


def spawn_key(spawn_id: int) -> str:
    return f"gp:spawn:{int(spawn_id)}"


def parse_key(key: str) -> tuple:
    """'cs:x10:250' -> ('cs', 'x10', 250); 'pl:scenery:12' -> ('pl', 'scenery', 12); 'gp:spawn:7' -> ('gp', 'spawn', 7)."""
    head, middle, tail = key.split(":")
    return head, middle, int(tail)


def resolve_scene(scene) -> int:
    if isinstance(scene, int):
        return scene
    return SCENES.index(scene) if scene in SCENES else int(scene)


@dataclass
class Issue:
    """severity 'error' | 'warning' | 'info'; keys = the actor/placement keys ('cs:x10:250', 'pl:scenery:12') to select."""
    severity: str
    code: str
    message: str
    keys: list = field(default_factory=list)

    def as_dict(self) -> dict:
        return {"severity": self.severity, "code": self.code, "message": self.message, "keys": list(self.keys)}

    def __str__(self) -> str:
        return f"{self.severity}: [{self.code}] {self.message}"


def _issue(severity, code, message, *keys) -> Issue:
    return Issue(severity, code, message, list(keys))


class ProfileError(ValueError):
    """Raised by the build wrapper; .issues holds the structured ERROR issues."""

    def __init__(self, issues):
        self.issues = list(issues)
        lines = [str(i) for i in self.issues[:8]]
        if len(self.issues) > 8:
            lines.append(f"... and {len(self.issues) - 8} more")
        super().__init__("cutscene/placement profile rejected:\n  " + "\n  ".join(lines))


@dataclass(frozen=True)
class CardStatus:
    state: str
    reason: str = ""
    bytes: int = 0                 # static atlas + every needed clip atlas that exists (VRAM upper bound)
    static_bytes: int = 0
    clip_bytes: int = 0
    clips_have: int = 0
    clips_need: int = 0
    stale: bool | None = None      # static atlas baked from a different models.pak blob (None = unknown)
    missing_clips: tuple = ()

    @property
    def ready(self) -> bool:
        return self.state == READY


# ---------------------------------------------------------------- fingerprints
def _hash_files(assets: Path, files, domain: bytes = b"") -> str:
    digest = hashlib.sha256()
    digest.update(domain)
    for rel in files:
        path = Path(assets) / rel
        if not path.is_file():
            raise FileNotFoundError(f"asset input missing: {path}")
        digest.update(rel.encode("utf-8"))
        digest.update(b"\0")
        with path.open("rb") as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(block)
        digest.update(b"\0")
    return digest.hexdigest()


def source_fingerprint(assets: Path) -> str:
    """Identity fingerprint: the scenario the object indices come from. Cards/models/bitmaps are NOT part of it."""
    h2_bsp = f"{Path(assets).name}.dcb"
    if not (Path(assets) / IDENTITY_FILES[0]).is_file() and (Path(assets) / h2_bsp).is_file():
        return _hash_files(assets, (h2_bsp,), b"cutscene-identity-h2\0")   # a Halo 2 map has no campaign files
    return _hash_files(assets, IDENTITY_FILES, b"cutscene-identity-v2\0")


def legacy_fingerprint(assets: Path) -> str:
    """The schema-1 fingerprint (five files). Only used to recognise old versions."""
    return _hash_files(assets, LEGACY_FILES)


# ---------------------------------------------------------------- profile data
def default_profile(profile_id: str = "", fingerprint: str = "", name: str = "Defaults") -> dict:
    return {"schema": SCHEMA, "id": profile_id, "name": name,
            "created_utc": datetime.now(timezone.utc).isoformat(),
            "source_fingerprint": fingerprint, "actors": [], "placements": [], "spawns": []}


def upgrade_profile(profile: dict, fingerprint: str | None = None) -> dict:
    """Schema-1/2 -> schema-3 copy. Optionally stamps `fingerprint` (caller verified identity)."""
    if not isinstance(profile, dict) or profile.get("schema") not in SUPPORTED_SCHEMAS \
            or not isinstance(profile.get("actors"), list):
        raise ValueError("invalid cutscene profile data")
    out = copy.deepcopy(profile)
    if out["schema"] == 1:
        out["migrated"] = {"from_schema": 1, "legacy_fingerprint": profile.get("source_fingerprint", "")}
    out["schema"] = SCHEMA
    if not isinstance(out.get("placements"), list):
        out["placements"] = []
    if not isinstance(out.get("spawns"), list):
        out["spawns"] = []
    if out.get("character_lod_distance") in (None, 0, 0.0, ""):
        out.pop("character_lod_distance", None)
    for row in (*out["actors"], *out["placements"], *out["spawns"]):
        if isinstance(row, dict) and "lod" in row and row["lod"] in (None, "", "auto", "Auto"):
            row.pop("lod")
    for row in out["spawns"]:
        if isinstance(row, dict) and "offset" in row and row["offset"] in (None, [], [0, 0, 0], [0.0, 0.0, 0.0]):
            row.pop("offset")
    out["spawns"] = [r for r in out["spawns"] if isinstance(r, dict) and (r.get("disabled") or r.get("model_tag") is not None
                                                                          or r.get("lod") is not None or r.get("offset") is not None)]
    for row in out["actors"]:
        if isinstance(row, dict) and row.get("representation") in (None, "", "source", "default"):
            row.pop("representation", None)
    for row in out["placements"]:
        if isinstance(row, dict):
            if row.get("representation") in (None, "", "source", "default"):
                row.pop("representation", None)
            if row.get("kind") in NEVER_CARD_KINDS and row.get("representation") in ("card", "Card"):
                row["representation"] = "mesh"   # saved with a card before this rule: overridden to Model
            if row.get("cull_distance") in (None, 0, 0.0):
                row.pop("cull_distance", None)
            if not row.get("disabled"):
                row.pop("disabled", None)
    for row in out["placements"]:
        if isinstance(row, dict) and row.get("draw_off") in (None, False):
            row.pop("draw_off", None)
    for row in (*out["actors"], *out["placements"]):
        if isinstance(row, dict) and row.get("cutscene_hidden") in (None, False):
            row.pop("cutscene_hidden", None)
        if isinstance(row, dict) and row.get("hero") in (None, "", "auto", "Auto"):
            row.pop("hero", None)
        if isinstance(row, dict) and str(row.get("dynamic_lights", "")).strip().lower() in ("", "auto", "automatic"):
            row.pop("dynamic_lights", None)
        if isinstance(row, dict):
            if row.get("offset") in (None, [0, 0, 0], [0.0, 0.0, 0.0]):
                row.pop("offset", None)
            if row.get("yaw_offset") in (None, 0, 0.0):
                row.pop("yaw_offset", None)
    for row in out["placements"]:
        if isinstance(row, dict) and not row.get("halo"):
            row.pop("halo", None)
        if isinstance(row, dict) and row.get("light_mask") in (None, "", []):
            row.pop("light_mask", None)
    if fingerprint:
        out["source_fingerprint"] = fingerprint
    return out


def actor_override(profile: dict, scene: str, object_index: int) -> dict:
    for row in profile.get("actors", []):
        if row.get("scene") == scene and int(row.get("object_index", -1)) == object_index:
            return row
    return {}


def clear_actor_override(profile: dict, scene: str, object_index: int) -> None:
    profile["actors"] = [r for r in profile.get("actors", [])
                         if not (r.get("scene") == scene and int(r.get("object_index", -1)) == object_index)]


def set_actor_override(profile: dict, scene: str, object_index: int, object_name: str,
                       model_tag: int | None, variant: int | None, representation: str | None,
                       model_name: str | None = None, *, lod: str | None = None, hidden: bool = False,
                       offset=None, yaw_offset=None, hero: str | None = None, dynamic_lights: str | None = None) -> None:
    clear_actor_override(profile, scene, object_index)
    rep = normalize_representation(representation)
    level = normalize_lod(lod)
    hidden = bool(hidden)
    move, turn = normalize_offset(offset), normalize_yaw_offset(yaw_offset)
    force = normalize_hero(hero)
    lights = normalize_dynamic_lights(dynamic_lights)
    # Empty values mean source behaviour; avoid filling a profile with no-op overrides.
    if model_tag is not None or variant is not None or rep is not None or level is not None or hidden or move or turn or force or lights:
        row = {"scene": scene, "object_index": int(object_index), "object_name": object_name}
        if rep is not None:
            row["representation"] = rep
        if level is not None:
            row["lod"] = level
        if hidden:
            row["cutscene_hidden"] = True
        if move:
            row["offset"] = move
        if turn:
            row["yaw_offset"] = turn
        if force:
            row["hero"] = force
        if lights:
            row["dynamic_lights"] = lights
        if model_tag is not None:
            row["model_tag"] = int(model_tag)
            if model_name:
                row["model_name"] = model_name
        if variant is not None:
            row["variant"] = int(variant)
        profile["actors"].append(row)
    profile["actors"] = sorted(profile["actors"], key=lambda r: (SCENES.index(r["scene"]), r["object_index"]))


# ------------------------------------------------------------------------------------------------------ camera keyframes (#319)
# Profile rows that change a cutscene's CAMERA events (cinematics.bin op 2: eye, yaw / pitch / roll, fov, duration; src/cinematic.c sample_camera lerps the Euler angles from the camera
# as it is to this key over `duration` ticks, 0 = a cut). `cameras` edit / delete / retime the scene's existing keys; `camera_inserts` add keys. Absent = the source camera. Units in
# the profile are the editor's: wu, DEGREES, ticks. build_cinematics.apply_camera_overrides applies them to the compiled events (no runtime change: the runtime plays whatever CAMERA
# events the bin holds). OpenCE has no such edit (a camera is the scenario's camera point): a user departure, per key, marked in the editor.
#   cameras:        [{scene, index, tick0, tick?, eye?, yaw?, pitch?, roll?, fov?, duration?, deleted?, needs_lead?, lead_ok?}]
#                   index = the key's ordinal among the scene's CAMERA events in the bin (what the editor's Cameras list shows); tick0 = its tick in the SOURCE bin, the staleness check.
#   camera_inserts: [{scene, tick, bsp, eye, yaw, pitch, roll, fov, duration, needs_lead?, lead_ok?}]
# needs_lead: Scholar's rule (2026-11-12): the edit may change who is framed or where the look points (a "not the same shot"), or the scene is camera-critical; the bake does NOT apply it
# until Lead clears it (lead_ok: true). A shot that only changes distance, height or move speed carries neither flag and is applied.
CAMERA_FIELDS = ("tick", "eye", "yaw", "pitch", "roll", "fov", "duration")
CAMERA_EYE_MAX = 100000.0      # wu per axis (a sanity bound; the largest map is about 2,000)
CAMERA_ANGLE_MAX = 720.0       # degrees: yaw / pitch / roll
CAMERA_FOV_RANGE = (11.5, 160.0)   # degrees: src/cinematic.c camera_at keeps 0.2 - 2.8 rad
CAMERA_DURATION_MAX = 3600.0   # ticks (two minutes)
CAMERA_TICK_MAX = 65535        # the DCCI scene row's tick range


def _camera_number(value, name, lo, hi, digits):
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise ValueError(f"camera {name} {value!r} must be a number")
    v = float(value)
    if v != v or v in (float("inf"), float("-inf")) or not lo <= v <= hi:
        raise ValueError(f"camera {name} {value!r} must be within {lo:g} .. {hi:g}")
    return round(v, digits) + 0.0


def normalize_camera_fields(fields: dict) -> dict:
    """The camera edit fields that are present, validated and rounded: eye [x, y, z] wu (0.01), yaw / pitch / roll degrees (0.01), fov degrees (0.1), duration ticks (0.1), tick (whole).
    Raises ValueError on a bad value or an unknown key. An absent key stays absent."""
    out = {}
    unknown = set(fields) - set(CAMERA_FIELDS)
    if unknown:
        raise ValueError(f"unknown camera field {sorted(unknown)[0]!r}")
    for name in ("yaw", "pitch", "roll"):
        if name in fields:
            v = _camera_number(fields[name], name, -CAMERA_ANGLE_MAX, CAMERA_ANGLE_MAX, 2)
            if name != "pitch":
                v = round(((v + 180.0) % 360.0) - 180.0, 2) + 0.0   # yaw and roll are stored in [-180, 180): the port lerps Euler angles the short way, so 200 and -160 are one angle
            out[name] = v
    if "eye" in fields:
        eye = fields["eye"]
        try:
            parts = list(eye)
        except TypeError:
            raise ValueError(f"camera eye {eye!r} must be three numbers") from None
        if len(parts) != 3:
            raise ValueError(f"camera eye {eye!r} must be three numbers")
        out["eye"] = [_camera_number(p, "eye", -CAMERA_EYE_MAX, CAMERA_EYE_MAX, 2) for p in parts]
    if "fov" in fields:
        out["fov"] = _camera_number(fields["fov"], "fov", CAMERA_FOV_RANGE[0], CAMERA_FOV_RANGE[1], 1)
    if "duration" in fields:
        out["duration"] = _camera_number(fields["duration"], "duration", 0.0, CAMERA_DURATION_MAX, 1)
    if "tick" in fields:
        t = fields["tick"]
        if isinstance(t, bool) or not isinstance(t, (int, float)) or float(t) != float(t) or not 0 <= float(t) <= CAMERA_TICK_MAX:
            raise ValueError(f"camera tick {t!r} must be a whole number within 0 .. {CAMERA_TICK_MAX}")
        out["tick"] = int(round(float(t)))
    return out


def camera_override(profile: dict, scene: str, index: int) -> dict:
    for row in profile.get("cameras", []):
        if row.get("scene") == scene and int(row.get("index", -1)) == int(index):
            return row
    return {}


def clear_camera_override(profile: dict, scene: str, index: int) -> None:
    rows = [r for r in profile.get("cameras", []) if not (r.get("scene") == scene and int(r.get("index", -1)) == int(index))]
    if rows:
        profile["cameras"] = rows
    else:
        profile.pop("cameras", None)


def set_camera_override(profile: dict, scene: str, index: int, tick0: int, fields: dict, *, deleted: bool = False, needs_lead: bool = False, lead_ok: bool = False) -> dict:
    """Replace the edit row of one key. `fields` is what differs from the source (normalize_camera_fields); nothing different and not deleted = no row (the key is the source's).
    Returns the row (or {})."""
    clear_camera_override(profile, scene, index)
    values = normalize_camera_fields(fields)
    if not values and not deleted:
        return {}
    row = {"scene": scene, "index": int(index), "tick0": int(tick0), **values}
    if deleted:
        row["deleted"] = True
    if needs_lead:
        row["needs_lead"] = True
        if lead_ok:
            row["lead_ok"] = True
    profile.setdefault("cameras", []).append(row)
    profile["cameras"] = sorted(profile["cameras"], key=lambda r: (SCENES.index(r["scene"]), r["index"]))
    return row


def camera_inserts(profile: dict, scene: str | None = None) -> list:
    return [r for r in profile.get("camera_inserts", []) if scene is None or r.get("scene") == scene]


def add_camera_insert(profile: dict, scene: str, tick: int, bsp: int, fields: dict, *, needs_lead: bool = False, lead_ok: bool = False) -> dict:
    """A new camera key at `tick` (all of eye / yaw / pitch / roll / fov / duration given). Several inserts may share a tick (a cut then a move, like the source pairs)."""
    values = normalize_camera_fields({**fields, "tick": tick})
    missing = [k for k in ("eye", "yaw", "pitch", "roll", "fov", "duration") if k not in values]
    if missing:
        raise ValueError(f"a new camera key needs {', '.join(missing)}")
    row = {"scene": scene, "tick": values.pop("tick"), "bsp": int(bsp), **values}
    if needs_lead:
        row["needs_lead"] = True
        if lead_ok:
            row["lead_ok"] = True
    profile.setdefault("camera_inserts", []).append(row)
    return row


def remove_camera_insert(profile: dict, row: dict) -> None:
    rows = [r for r in profile.get("camera_inserts", []) if r is not row]
    if rows:
        profile["camera_inserts"] = rows
    else:
        profile.pop("camera_inserts", None)


def camera_row_applies(row: dict) -> bool:
    """A camera row is baked unless it waits for Lead (needs_lead and not lead_ok)."""
    return not row.get("needs_lead") or bool(row.get("lead_ok"))


def _check_camera_rows(profile: dict, issues: list) -> None:
    for row in profile.get("cameras", []):
        where = f"camera {row.get('scene')} #{row.get('index')}"
        try:
            if row.get("scene") not in SCENES or isinstance(row.get("index"), bool) or not isinstance(row.get("index"), int) or row["index"] < 0:
                raise ValueError("a camera row names a scene and a key number")
            normalize_camera_fields({k: row[k] for k in CAMERA_FIELDS if k in row})
        except (TypeError, ValueError) as error:
            issues.append(_issue(ERROR, "camera_invalid", f"{where}: {error}", where))
            continue
        _camera_note(row, where, "camera key", issues)
    for row in profile.get("camera_inserts", []):
        where = f"new camera {row.get('scene')} @ tick {row.get('tick')}"
        try:
            if row.get("scene") not in SCENES or isinstance(row.get("bsp"), bool) or not isinstance(row.get("bsp"), int) or row["bsp"] < 0:
                raise ValueError("a new camera key names a scene and a BSP")
            values = normalize_camera_fields({k: row[k] for k in CAMERA_FIELDS if k in row})
            missing = [k for k in ("eye", "yaw", "pitch", "roll", "fov", "duration", "tick") if k not in values]
            if missing:
                raise ValueError(f"missing {', '.join(missing)}")
        except (TypeError, ValueError) as error:
            issues.append(_issue(ERROR, "camera_invalid", f"{where}: {error}", where))
            continue
        _camera_note(row, where, "new camera key", issues)


def _camera_note(row: dict, where: str, what: str, issues: list) -> None:
    if not camera_row_applies(row):
        issues.append(_issue(WARNING, "camera_needs_lead", f"{where}: waiting for Lead (a 'not the same shot' or a camera-critical scene): it is NOT baked until Lead clears it", where))
    else:
        issues.append(_issue(INFO, "camera_set", f"{where}: the {what} is changed from the source (user departure: OpenCE plays the scenario's camera point)" + (" - deleted" if row.get("deleted") else ""), where))


def placement_override(profile: dict, kind: str, block_index: int) -> dict:
    for row in profile.get("placements", []):
        if row.get("kind") == kind and int(row.get("block_index", -1)) == block_index:
            return row
    return {}


def clear_placement_override(profile: dict, kind: str, block_index: int) -> None:
    profile["placements"] = [r for r in profile.get("placements", [])
                             if not (r.get("kind") == kind and int(r.get("block_index", -1)) == block_index)]


def normalize_cull_distance(value) -> float | None:
    """World units rounded to CULL_UNIT; None/0 = default. Raises ValueError outside (0, CULL_MAX]."""
    if value is None or value == 0:
        return None
    if isinstance(value, bool):
        raise ValueError("cull_distance must be a number")
    v = float(value)
    if v != v or v > CULL_MAX:
        raise ValueError(f"cull_distance {value!r} must be between {CULL_UNIT} and {CULL_MAX} world units")
    v = round(round(v / CULL_UNIT) * CULL_UNIT, 1)
    if v < CULL_UNIT:
        raise ValueError(f"cull_distance {value!r} must be between {CULL_UNIT} and {CULL_MAX} world units")
    return v


def cull_distance_u16(value) -> int:
    """.pl bytes 30-31 for a cull_distance (0 = default)."""
    v = normalize_cull_distance(value)
    return 0 if v is None else int(round(v / CULL_UNIT))


def normalize_offset(value) -> list | None:
    """[dx, dy, dz] world units rounded to OFFSET_UNIT; None / all zero = no offset. Raises ValueError for a bad shape or
    an axis beyond OFFSET_MAX."""
    if value is None:
        return None
    try:
        parts = list(value)
    except TypeError:
        raise ValueError(f"offset {value!r} must be three numbers") from None
    if len(parts) != 3 or any(isinstance(v, bool) or not isinstance(v, (int, float)) for v in parts):
        raise ValueError(f"offset {value!r} must be three numbers")
    out = []
    for v in parts:
        v = float(v)
        if v != v or abs(v) > OFFSET_MAX:
            raise ValueError(f"offset {value!r}: each axis must be within {OFFSET_MAX:g} world units")
        out.append(round(round(v / OFFSET_UNIT) * OFFSET_UNIT, 1) + 0.0)
    return None if not any(out) else out


def normalize_yaw_offset(value) -> int | None:
    """Degrees rounded to 1; None / 0 = none. Raises ValueError beyond YAW_OFFSET_MAX."""
    if value is None:
        return None
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise ValueError(f"yaw_offset {value!r} must be a number of degrees")
    v = float(value)
    if v != v or abs(v) > YAW_OFFSET_MAX:
        raise ValueError(f"yaw_offset {value!r} must be within {YAW_OFFSET_MAX:g} degrees")
    v = int(round(v))
    return v or None


def row_offset(row) -> tuple:
    """((dx, dy, dz), yaw degrees) of a profile row, zeros when none or invalid (the validator reports an invalid one)."""
    try:
        off = normalize_offset((row or {}).get("offset")) or [0.0, 0.0, 0.0]
        yaw = normalize_yaw_offset((row or {}).get("yaw_offset")) or 0
    except ValueError:
        return (0.0, 0.0, 0.0), 0
    return tuple(off), yaw


HALO_FIELDS = ("brightness", "size", "feather", "depth", "hue", "x", "y", "z", "top")


def normalize_halo(value) -> dict | None:
    """A placement's `halo` dict with every field filled and clamped to its range, or None (absent, not a dict, or
    brightness absent/0: "no halo" by the GH_BRIGHT > 0 gate gallery_halo_draw already uses). Raises ValueError for an
    unknown key, a non-number field, or a field outside its range (HALO_*_MAX, OFFSET_MAX for x/y/z, 0..1 for feather, 0..360
    for hue)."""
    if value is None:
        return None
    if not isinstance(value, dict):
        raise ValueError(f"halo {value!r} must be a dict")
    unknown = set(value) - set(HALO_FIELDS)
    if unknown:
        raise ValueError(f"halo: unknown field(s) {sorted(unknown)!r}")
    bright = value.get("brightness", 0)
    if isinstance(bright, bool) or not isinstance(bright, (int, float)):
        raise ValueError(f"halo brightness {bright!r} must be a number")
    bright = float(bright)
    if bright != bright or not (0.0 <= bright <= HALO_BRIGHT_MAX):
        raise ValueError(f"halo brightness {bright!r} must be between 0 and {HALO_BRIGHT_MAX:g}")

    def _num(key, default, lo, hi):
        v = value.get(key, default)
        if isinstance(v, bool) or not isinstance(v, (int, float)):
            raise ValueError(f"halo {key} {v!r} must be a number")
        v = float(v)
        if v != v or not (lo <= v <= hi):
            raise ValueError(f"halo {key} {v!r} must be between {lo:g} and {hi:g}")
        return v

    # Every other field is checked whatever brightness is: a malformed value is reported even in an off (brightness 0)
    # halo, matching this function's own docstring, though the result below is still None (off is off).
    size = _num("size", 1.0, 0.0, HALO_SIZE_MAX)
    feather = _num("feather", 0.5, 0.0, 1.0)
    depth = _num("depth", 0.0, 0.0, HALO_DEPTH_MAX)
    hue = _num("hue", 0.0, 0.0, 360.0)
    x = _num("x", 0.0, -HALO_OFFSET_MAX, HALO_OFFSET_MAX)
    y = _num("y", 0.0, -HALO_OFFSET_MAX, HALO_OFFSET_MAX)
    z = _num("z", 0.0, -HALO_OFFSET_MAX, HALO_OFFSET_MAX)
    top = value.get("top", False)
    if not isinstance(top, bool):
        raise ValueError(f"halo top {top!r} must be true or false")
    if bright <= 0.0:
        return None
    return {"brightness": bright, "size": size, "feather": feather, "depth": depth, "hue": hue,
            "x": x, "y": y, "z": z, "top": top}


def row_halo(row) -> dict | None:
    """normalize_halo of a profile row's `halo`, None when absent or invalid (the validator reports an invalid one)."""
    try:
        return normalize_halo((row or {}).get("halo"))
    except ValueError:
        return None


HALO_STRUCT = struct.Struct("<BBBBBBHHhhh")   # brightness, size, feather, depth, hue, flags, 2 reserved u16, x, y, z (16 bytes)


def halo_bytes(halo: dict | None) -> bytes:
    """The 16 .pl bytes (32-47) for a placement's halo: all zero when `halo` is None (brightness 0 = off, the loader's gate)."""
    if not halo:
        return bytes(HALO_STRUCT.size)
    bright = int(round(halo["brightness"] / HALO_BRIGHT_MAX * 255))
    size = int(round(halo["size"] / HALO_SIZE_MAX * 255))
    feather = int(round(halo["feather"] * 255))
    depth = int(round(halo["depth"] / HALO_DEPTH_MAX * 255))
    hue = int(round(halo["hue"] / 360.0 * 255)) & 0xFF
    flags = 1 if halo["top"] else 0
    x = max(-32768, min(32767, int(round(halo["x"] / OFFSET_UNIT))))
    y = max(-32768, min(32767, int(round(halo["y"] / OFFSET_UNIT))))
    z = max(-32768, min(32767, int(round(halo["z"] / OFFSET_UNIT))))
    return HALO_STRUCT.pack(max(1, min(255, bright)), min(255, size), min(255, feather), min(255, depth),
                            hue, flags, 0, 0, x, y, z)


def set_placement_override(profile: dict, kind: str, block_index: int, model_tag: int, pos,
                           representation: str | None, name: str | None = None, *,
                           cull_distance=None, disabled=None, lod=None, hidden=None,
                           offset=None, yaw_offset=None, halo=None, draw_off=None, light_mask=None) -> None:
    """Set the overrides of one level placement: Model/Card, draw distance (world units), disabled (left out of the
    .pl), character LOD (high / low), hidden (not drawn in cutscenes), draw_off (not drawn in gameplay, still in the game), offset / yaw offset (world units / degrees) and halo
    (a camera-facing glow disc, see the module doc comment). A row with nothing set (Default everywhere) is removed.

    `model_tag` and `pos` are the staleness checks: the validator and the .pl writer reject the row when the
    scenario placement at (kind, block_index) no longer has this model tag and position."""
    if kind not in PLACEMENT_KINDS:
        raise ValueError(f"unknown placement kind {kind!r}")
    if int(block_index) < 0:
        raise ValueError("block_index must be >= 0")
    rep = normalize_representation(representation)
    if rep == "card" and kind in NEVER_CARD_KINDS:
        rep = "mesh"   # a door, gate or other machine is never a card
    cull = normalize_cull_distance(cull_distance)
    off = bool(disabled)
    level = normalize_lod(lod)
    hide = bool(hidden)
    nodraw = bool(draw_off)
    move, turn = normalize_offset(offset), normalize_yaw_offset(yaw_offset)
    glow = normalize_halo(halo)
    masked = normalize_light_mask(light_mask)
    clear_placement_override(profile, kind, block_index)
    if rep is not None or cull is not None or off or level is not None or hide or nodraw or move or turn or glow or masked:
        row = {"kind": kind, "block_index": int(block_index), "model_tag": int(model_tag),
               "pos": [float(v) for v in pos]}
        if rep is not None:
            row["representation"] = rep
        if level is not None:
            row["lod"] = level
        if cull is not None:
            row["cull_distance"] = cull
        if off:
            row["disabled"] = True
        if hide:
            row["cutscene_hidden"] = True
        if nodraw:
            row["draw_off"] = True
        if move:
            row["offset"] = move
        if turn:
            row["yaw_offset"] = turn
        if glow:
            row["halo"] = glow
        if masked:
            row["light_mask"] = masked
        if name:
            row["name"] = name
        profile.setdefault("placements", []).append(row)
    profile["placements"] = sorted(profile.get("placements", []),
                                   key=lambda r: (PLACEMENT_KINDS[r["kind"]][0], r["block_index"]))


def spawn_override(profile: dict, spawn_id: int) -> dict:
    for row in profile.get("spawns", []):
        if isinstance(row, dict) and row.get("id") == int(spawn_id):
            return row
    return {}


def set_spawn_override(profile: dict, spawn_id: int, encounter: str, squad: str, disabled: bool = False,
                       model_tag: int | None = None, model_name: str | None = None, *, lod: str | None = None, offset=None) -> None:
    """Disable one AI spawn of the campaign package, draw it with another model, pin its character LOD (high / low) and/or move it by `offset` [dx, dy, dz] wu.
    A row with none of these is removed. `encounter`/`squad` are the staleness checks against campaign/runtime_audit.json."""
    if int(spawn_id) < 0:
        raise ValueError("spawn id must be >= 0")
    level = normalize_lod(lod)
    move = normalize_offset(offset)
    profile["spawns"] = [r for r in profile.get("spawns", []) if not (isinstance(r, dict) and r.get("id") == int(spawn_id))]
    if disabled or model_tag is not None or level is not None or move is not None:
        row = {"id": int(spawn_id), "encounter": str(encounter or ""), "squad": str(squad or "")}
        if model_tag is not None:
            row["model_tag"] = int(model_tag)
            if model_name:
                row["model_name"] = model_name
        if disabled:
            row["disabled"] = True
        if level is not None:
            row["lod"] = level
        if move is not None:
            row["offset"] = move
        profile["spawns"].append(row)
    profile["spawns"].sort(key=lambda r: r["id"])


REPRESENTATION_BYTE = {None: 0, "mesh": 1, "card": 2}   # .pl byte 29 bits 0-1 (src/cinematic.h placement representation)
PL_LOD_SHIFT = 2   # .pl byte 29 bits 2-3: the LOD code (LOD_CODE; src/level.c placement_t.lod)
PL_CUTSCENE_HIDDEN = 0x10   # .pl byte 29 bit 4: 'Hide in cutscene' (src/level.c PL_CINEMA_HIDDEN)
PL_AT_REST = 0x20   # .pl byte 29 bit 5: a scenario item created at rest (weapon flags / equipment misc flags bit 0; src/level.c PL_AT_REST)
PL_NO_DRAW = 0x40   # .pl byte 29 bit 6: 'Draw: off (still in game)' (src/level.c PL_NO_DRAW): loaded and solid, never drawn in gameplay


def pl_flags_byte(representation_byte: int, lod: int, cutscene_hidden: bool = False, at_rest: bool = False, no_draw: bool = False) -> int:
    """.pl byte 29: representation in bits 0-1, LOD code in bits 2-3, hidden in cutscenes bit 4, item at rest bit 5, not drawn in gameplay bit 6 (bit 7 zero)."""
    if not 0 <= int(representation_byte) <= 2 or not 0 <= int(lod) <= 2:
        raise ValueError(f".pl representation {representation_byte} / lod {lod} out of range")
    return int(representation_byte) | int(lod) << PL_LOD_SHIFT | (PL_CUTSCENE_HIDDEN if cutscene_hidden else 0) | (PL_AT_REST if at_rest else 0) | (PL_NO_DRAW if no_draw else 0)


def placement_representation_byte(profile: dict | None, kind: str, block_index: int) -> int:
    if not profile:
        return 0
    return REPRESENTATION_BYTE[normalize_representation(placement_override(profile, kind, block_index).get("representation"))]


def _read_json(path: Path) -> dict:
    data = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(data, dict) or data.get("schema") not in SUPPORTED_SCHEMAS:
        raise ValueError(f"unsupported cutscene profile: {path}")
    return data


def _write_json(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    temp = path.with_suffix(path.suffix + ".tmp")
    temp.write_text(json.dumps(data, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    temp.replace(path)


# ---------------------------------------------------------------- context (asset data the checks read)
def _read_pak_index(path: Path, magic: bytes):
    data = path.read_bytes()
    if data[:4] != magic:
        raise ValueError(f"{path.name}: bad magic")
    count = struct.unpack_from("<I", data, 4)[0]
    rows = {}
    for i in range(count):
        key, offset, size = struct.unpack_from("<III", data, 8 + 12 * i)
        rows[key] = data[offset:offset + size]
    return rows


class ProfileContext:
    """Asset data for validation/estimates. Build with from_assets(); tests pass data directly.

    Everything loads lazily so a plain 'does this profile parse' check never reads 20 MB of JSON."""

    def __init__(self, inventory=None, model_rows=None, impostor_rows=None, scripted_rows=None, anim_rows=None,
                 object_models=None, cinematics=None, placements_db=None, runtime_audit=None,
                 scripted_crcs=None, graph_crcs=None, model_crcs=None, assets=None):
        self.assets = Path(assets) if assets else None
        pairs = {"inventory": inventory, "model_rows": model_rows, "impostor_rows": impostor_rows,
                 "scripted_rows": scripted_rows, "anim_rows": anim_rows, "object_models": object_models,
                 "cinematics": cinematics, "placements_db": placements_db, "runtime_audit": runtime_audit,
                 "scripted_crcs": scripted_crcs, "graph_crcs": graph_crcs, "model_crcs": model_crcs}
        for name, value in pairs.items():
            if value is not None:
                self.__dict__[name] = value
        self._status_cache = {}

    @classmethod
    def from_assets(cls, assets, object_models=None):
        return cls(assets=Path(assets), object_models=object_models)

    # -- loaders
    def _json(self, rel, default):
        if self.assets is not None and (self.assets / rel).is_file():
            return json.loads((self.assets / rel).read_text(encoding="utf-8"))
        return default

    @cached_property
    def inventory(self):
        data = self._json("campaign/inventory.json", None)
        if data is None:
            raise FileNotFoundError("campaign/inventory.json missing: run tools/assets/inspect_campaign.py")
        return data

    @cached_property
    def model_rows(self):
        return self._json("models.json", [])

    @cached_property
    def impostor_rows(self):
        return self._json("impostors.json", [])

    @cached_property
    def scripted_rows(self):
        return self._json("campaign/scripted_impostors.json", [])

    @cached_property
    def anim_rows(self):
        return self._json("campaign/cinematic_anims.json", [])

    @cached_property
    def placements_db(self):
        return self._json("placements.json", [])

    @cached_property
    def runtime_audit(self):
        return self._json("campaign/runtime_audit.json", {})

    @cached_property
    def object_models(self):
        """object tag -> model tag. The palette tag is the OBJECT tag (bipd 207), never a model tag (208)."""
        if self.assets is None:
            return None
        try:
            import sys
            sys.path.insert(0, str(Path(__file__).resolve().parent))
            import build_cinematics
            return build_cinematics.object_models(self.assets)
        except Exception:   # halotags schema/numpy unavailable: checks that need it degrade to an info issue
            return None

    @cached_property
    def cinematics(self):
        path = self.assets / "campaign/cinematics.bin" if self.assets else None
        return read_cinematics(path) if path and path.is_file() else None

    @cached_property
    def model_crcs(self):
        path = self.assets / "models.pak" if self.assets else None
        if not path or not path.is_file():
            return {}
        return {tag: zlib.crc32(blob) for tag, blob in _read_pak_index(path, b"DCMP").items()}

    @cached_property
    def graph_crcs(self):
        """(scene, model) -> crc32 of the DCN2 graph blob the scripted bake keyed on."""
        path = self.assets / "campaign/cinematic_anims.pak" if self.assets else None
        if not path or not path.is_file():
            return {}
        try:
            return {(k >> 16, k & 0xFFFF): zlib.crc32(b) for k, b in _read_pak_index(path, b"DCAP").items()}
        except ValueError:
            return {}

    @cached_property
    def scripted_crcs(self):
        """(scene, model, clip) -> (graph_crc, model_crc) read from DCIA headers; {} when the pak is absent."""
        path = self.assets / "campaign/scripted_impostors.pak" if self.assets else None
        if not path or not path.is_file():
            return {}
        out = {}
        for key, blob in _read_pak_index(path, b"DCSP").items():
            if len(blob) >= 32 and blob[:4] == b"DCIA":
                graph_crc, model_crc = struct.unpack_from("<2I", blob, 24)
                out[(key >> 24, key & 0xFFFF, (key >> 16) & 0xFF)] = (graph_crc, model_crc)
        return out

    # -- derived tables
    @cached_property
    def models(self) -> dict:
        return {int(r["tag"]): r for r in self.model_rows}

    @cached_property
    def impostors(self) -> dict:
        return {int(r["tag"]): r for r in self.impostor_rows}

    @cached_property
    def objects(self) -> list:
        return self.inventory.get("object names", [])

    @cached_property
    def bsp_names(self) -> list:
        return [str(b.get("structure bsp", {}).get("path", "")).split("\\")[-1] for b in self.inventory.get("structure bsps", [])]

    def model_name(self, tag) -> str:
        row = self.models.get(int(tag)) if tag is not None else None
        return row["name"] if row else ""

    def is_vehicle(self, tag) -> bool:
        return is_vehicle_model(self.model_name(tag))

    def placement_table(self, kind: str) -> list:
        table = PLACEMENT_KINDS[kind][1]
        return self.inventory.get(table, [])

    def placement_source_model(self, kind: str, block_index: int):
        """Model tag a scenario placement draws, via palette -> object tag -> Object.model (None if unknown)."""
        if kind not in PLACEMENT_KINDS:
            return None
        table, palette = self.placement_table(kind), self.inventory.get(PLACEMENT_KINDS[kind][2], [])
        if not 0 <= block_index < len(table):
            return None
        index = table[block_index].get("type", -1)
        if not 0 <= index < len(palette) or self.object_models is None:
            return None
        return self.object_models.get(palette[index].get("name", {}).get("tag_index", -1) & 0xFFFF)

    def actor_placement(self, object_index: int):
        """(kind, block_index) of the scenario placement behind an 'object names' row."""
        row = self.objects[object_index]
        return normalize_object_kind(row.get("object type", "")), row.get("object index", -1)

    def actor_source_model(self, object_index: int):
        kind, block = self.actor_placement(object_index)
        return self.placement_source_model(kind, block)

    def clip_need(self, scene_index: int, tag: int) -> list:
        for row in self.anim_rows:
            if row.get("scene") == scene_index and row.get("model") == tag:
                return [int(c["index"]) for c in row.get("clips", [])]
        return []

    def clip_rows(self, scene_index: int, tag: int) -> dict:
        return {int(r["clip"]): r for r in self.scripted_rows if r.get("scene") == scene_index and r.get("model") == tag}

    # -- card availability
    def card_status(self, model_tag: int, scene=None) -> CardStatus:
        key = (int(model_tag), None if scene is None else resolve_scene(scene))
        if key not in self._status_cache:
            self._status_cache[key] = self._card_status(*key)
        return self._status_cache[key]

    def _card_status(self, tag: int, scene_index) -> CardStatus:
        name = self.model_name(tag)
        if tag not in self.models:
            return CardStatus(EXCLUDED, f"model tag {tag} is not in models.pak")
        row = self.impostors.get(tag)
        stale = None
        if row is not None and row.get("skipped"):
            why = row["skipped"]
            return CardStatus(EXCLUDED, "excluded from impostor baking (sky, first-person rig, effect, marker, planet)"
                              if why == "excluded" else f"{why}: nothing opaque to draw as a card")
        if row is None:
            if is_excluded_model(name):
                return CardStatus(EXCLUDED, "excluded from impostor baking (sky, first-person rig, effect, marker, planet)")
            return CardStatus(NEEDS_STATIC_BAKE, "no static card atlas has been baked for this model")
        static_bytes = int(row.get("bytes", 0))
        crc = row.get("model_crc")
        if crc is not None and tag in self.model_crcs:
            stale = int(crc) != self.model_crcs[tag]
        need = self.clip_need(scene_index, tag) if scene_index is not None else []
        if not need:
            reason = "baked from an older model; rebake recommended" if stale else ""
            return CardStatus(READY, reason, static_bytes, static_bytes, 0, 0, 0, stale)
        have_rows = self.clip_rows(scene_index, tag)
        graph_crc = self.graph_crcs.get((scene_index, tag))
        model_crc = self.model_crcs.get(tag)
        good, missing, clip_bytes = [], [], 0
        for clip in need:
            crcs = self.scripted_crcs.get((scene_index, tag, clip))
            ok = clip in have_rows
            if ok and crcs is not None and graph_crc is not None and model_crc is not None:
                ok = crcs == (graph_crc, model_crc)
            if ok:
                good.append(clip)
                clip_bytes += int(have_rows[clip].get("bytes", CLIP_ATLAS_BYTES))
            else:
                missing.append(clip)
        total = static_bytes + clip_bytes + len(missing) * CLIP_ATLAS_BYTES
        if not missing:
            return CardStatus(READY, "baked from an older model; rebake recommended" if stale else "",
                              static_bytes + clip_bytes, static_bytes, clip_bytes, len(good), len(need), stale)
        if is_hero_model(name):
            return CardStatus(HERO_UNBAKED, f"hero model: {len(missing)} of {len(need)} cutscene clips are not baked; "
                              "bake with --include-heroes", total, static_bytes, clip_bytes, len(good), len(need),
                              stale, tuple(missing))
        return CardStatus(NEEDS_SCRIPTED_BAKE, f"{len(missing)} of {len(need)} cutscene clips are missing or stale",
                          total, static_bytes, clip_bytes, len(good), len(need), stale, tuple(missing))

    def card_bytes_estimate(self, tag: int) -> int:
        row = self.impostors.get(tag)
        if row and not row.get("skipped") and row.get("bytes"):
            return int(row["bytes"])
        radius = (row or {}).get("radius")
        return SMALL_ATLAS_BYTES if radius is not None and radius < 0.25 else STATIC_ATLAS_BYTES


def card_status(model_tag: int, scene=None, assets: Path | None = None, ctx: ProfileContext | None = None) -> CardStatus:
    """Module-level convenience: card_status(tag, scene, assets=...) or with an existing ProfileContext."""
    ctx = ctx or ProfileContext.from_assets(assets or ROOT / "assets_build" / "a10")
    return ctx.card_status(model_tag, scene)


def read_cinematics(path: Path):
    """Parse DCCI -> {'scenes': [(first, count, ticks, bsp)], 'events': [(tick, op, arg, aux, v0..v7)]}."""
    data = Path(path).read_bytes()
    magic, version, scene_count, count, size, _ = struct.unpack_from("<4s5I", data)
    if magic != b"DCCI" or size != 48 or len(data) != 24 + scene_count * 16 + count * 48:
        raise ValueError(f"{path}: not a DCCI pack")
    # the scene's bsp word: its first BSP in the low byte, flags above (src/cinematic.h CINEMATIC_SCENE_BSP / _LOCKED)
    scenes = [(*struct.unpack_from("<3I", data, 24 + i * 16), struct.unpack_from("<I", data, 36 + i * 16)[0] & 0xFF) for i in range(scene_count)]
    base = 24 + scene_count * 16
    events = [struct.unpack_from("<4I8f", data, base + i * 48) for i in range(count)]
    return {"scenes": scenes, "events": events}


# ---------------------------------------------------------------- residency scan (port of src/cinematic.c collectors)
def effective_actor(profile: dict, ctx: ProfileContext, scene: str, object_index: int, bin_model: int):
    """(model tag, representation 'mesh'|'card'|None, variant) after overrides for an actor created in `scene`."""
    if object_index >= PART_OBJECT_BASE:   # the weapon a biped holds (attach_held_weapons), an effect part's object: no scenario object, no override
        return int(bin_model), None, None
    row = actor_override(profile, scene, object_index)
    model = row.get("model_tag")
    if model is None:
        model = ctx.actor_source_model(object_index) if ctx.object_models is not None else None
    if model is None:
        model = bin_model
    rep = normalize_representation(row.get("representation"))
    return int(model), rep, row.get("variant")


def scan_scene(profile: dict, ctx: ProfileContext, scene_index: int) -> dict:
    """Per cinematic BSP: which models are card-requested / mesh-resident, and which actors cause it.

    Mirrors cinematic_card_model_tags + cinematic_mesh_model_tags (src/cinematic.c) for the effective representation of
    each actor: an actor with representation 'card' behaves like a REPRESENTATION=2 event after its CREATE. Vehicles
    follow the same rule (a model unless Card)."""
    cin = ctx.cinematics
    if cin is None:
        return {}
    first, count, _, start_bsp = cin["scenes"][scene_index]
    scene = SCENES[scene_index]
    out = {}

    def bucket(bsp):
        return out.setdefault(bsp, {"card": {}, "mesh": {}})

    active, current = [], start_bsp   # entries: [object, model, token, card]
    events = cin["events"][first:first + count]
    i = 0
    while i < len(events):
        tick = events[i][0]
        while True:
            tick_, op, arg, aux = events[i][:4]
            i += 1
            if op == OP_BSP:
                current = arg
            elif op == OP_CAMERA:
                current = aux
            if op == OP_CREATE:
                model, rep, _variant = effective_actor(profile, ctx, scene, arg, aux)
                hidden = actor_override(profile, scene, arg).get("cutscene_hidden") is True
                entry = next((a for a in active if a[0] == arg), None)
                if entry is None:
                    entry = [arg, model, 0, False, False, False]
                    active.append(entry)
                entry[1:] = [model, 0, False, rep == "mesh", hidden]
                if rep == "card" and not hidden:
                    entry[3] = True
                    bucket(current)["card"].setdefault(model, set()).add(arg)
            elif op == OP_RECORDING:
                for a in active:
                    if a[0] == arg:
                        a[2] = aux
            elif op == OP_DESTROY:
                for a in active:
                    if a[0] == arg and (not aux or a[2] == aux):
                        active.remove(a)
                        break
            elif op == OP_CLEAR:
                active.clear()
            if op in (OP_BSP, OP_CAMERA):
                for a in active:
                    if a[3]:
                        bucket(current)["card"].setdefault(a[1], set()).add(a[0])
            if i >= len(events) or events[i][0] != tick:
                break
        for a in active:
            if not a[3] and not a[5]:   # a hidden actor (OP_HIDE) draws nothing: no mesh, no card
                bucket(current)["mesh"].setdefault(a[1], set()).add(a[0])
    return out


def estimate_budget(profile: dict, assets=None, ctx: ProfileContext | None = None) -> dict:
    """Card VRAM estimates the editor can show, per cinematic (scene, BSP) and per gameplay BSP.

    Upper bounds from the baked blob sizes (the runtime uploads the texture part only). The free-VRAM reserve is a
    runtime property (pvr_mem_available after BSP and mesh textures), so `headroom_bytes` is against the cap only."""
    ctx = ctx or ProfileContext.from_assets(assets or ROOT / "assets_build" / "a10")
    result = {"caps": {"cinema_bytes": CINEMA_CARD_CAP, "gameplay_bytes": GAMEPLAY_CARD_CAP, "reserve_bytes": CARD_RESERVE},
              "cinematics_available": ctx.cinematics is not None, "scenes": [], "gameplay": [], "notes": []}
    if ctx.cinematics is None:
        result["notes"].append("campaign/cinematics.bin missing: cinematic estimates unavailable")
    for scene_index in range(len(ctx.cinematics["scenes"]) if ctx.cinematics else 0):
        scene = SCENES[scene_index]
        scan = scan_scene(profile, ctx, scene_index)
        for bsp in sorted(scan):
            data = scan[bsp]
            cards = sorted(data["card"])
            rows, total = [], 0
            for tag in cards:
                status = ctx.card_status(tag, scene)
                static = ctx.card_bytes_estimate(tag)
                clips = status.bytes - status.static_bytes if status.state in (READY, NEEDS_SCRIPTED_BAKE, HERO_UNBAKED) else 0
                size = static + max(0, clips)
                total += size
                rows.append({"tag": tag, "name": ctx.model_name(tag), "state": status.state, "static_bytes": static,
                             "clip_bytes": max(0, clips), "bytes": size,
                             "keys": sorted(actor_key(scene, o) for o in data["card"].get(tag, set()))})
            mixed = sorted(set(data["card"]) & set(data["mesh"]))
            result["scenes"].append({
                "scene": scene, "bsp": bsp, "bsp_name": ctx.bsp_names[bsp] if bsp < len(ctx.bsp_names) else str(bsp),
                "card_models": rows, "mesh_models": sorted(data["mesh"]), "mixed_models": mixed,
                "card_bytes": total, "cap_bytes": CINEMA_CARD_CAP, "reserve_bytes": CARD_RESERVE,
                "headroom_bytes": CINEMA_CARD_CAP - total, "over_cap": total > CINEMA_CARD_CAP,
                "tight": total > CINEMA_CARD_CAP - CARD_RESERVE})
    result["gameplay"] = _gameplay_budget(profile, ctx, result["notes"])
    return result


def _gameplay_budget(profile: dict, ctx: ProfileContext, notes: list) -> list:
    """Gameplay cards per BSP: models carded by placement overrides (vehicles are models unless Card, like everything else)."""
    db = ctx.placements_db
    if not db:
        notes.append("placements.json missing (run tools/assets/convert_placements.py): gameplay estimates unavailable")
        return []
    overrides = {(r["kind"], int(r["block_index"])): normalize_representation(r.get("representation"))
                 for r in profile.get("placements", [])}
    per_bsp = {}
    for row in db:
        if not row.get("in_campaign", True) and row["kind"] in ("biped", "vehicle"):
            continue
        rep = overrides.get((row["kind"], row["block_index"]))
        carded = rep == "card" and row["kind"] in CAMPAIGN_PL_KINDS
        if not carded:
            continue
        for bsp in row.get("bsps", []):
            entry = per_bsp.setdefault(bsp, {"profile": {}, "baseline": {}})
            entry["profile" if carded else "baseline"].setdefault(row["model_tag"], set()).add(row["id"])
    out = []
    for bsp in sorted(per_bsp):
        models = {**per_bsp[bsp]["baseline"], **per_bsp[bsp]["profile"]}
        rows = [{"tag": t, "name": ctx.model_name(t), "state": ctx.card_status(t).state, "bytes": ctx.card_bytes_estimate(t),
                 "from_profile": t in per_bsp[bsp]["profile"],
                 "keys": sorted(per_bsp[bsp]["profile"].get(t, set()))} for t in sorted(models)]
        total = sum(r["bytes"] for r in rows)
        out.append({"bsp_name": bsp, "card_models": rows, "card_bytes": total, "cap_bytes": GAMEPLAY_CARD_CAP,
                    "reserve_bytes": CARD_RESERVE, "headroom_bytes": GAMEPLAY_CARD_CAP - total,
                    "over_cap": total > GAMEPLAY_CARD_CAP, "tight": total > GAMEPLAY_CARD_CAP - CARD_RESERVE})
    return out


# ---------------------------------------------------------------- validator
def _card_issue(ctx, status: CardStatus, model_tag, keys, scene_note="") -> Issue | None:
    name = ctx.model_name(model_tag) or f"tag {model_tag}"
    codes = {NEEDS_STATIC_BAKE: "card_needs_static_bake", NEEDS_SCRIPTED_BAKE: "card_needs_scripted_bake",
             EXCLUDED: "card_excluded", HERO_UNBAKED: "card_hero_unbaked"}
    if status.state == READY:
        if status.stale:
            return _issue(WARNING, "card_stale", f"card for {name} was baked from an older model: {status.reason}", *keys)
        return None
    tail = "the Dreamcast will draw the model instead" if status.state != EXCLUDED else "this model can never be a card; the Dreamcast will draw the model"
    return _issue(WARNING, codes[status.state], f"{name}{scene_note}: {status.reason} ({tail})", *keys)


def _check_hidden(row, key, issues: list):
    """The row's cutscene_hidden as a bool, or None after an ERROR (not true / false)."""
    hidden = row.get("cutscene_hidden", False)
    if not isinstance(hidden, bool):
        issues.append(_issue(ERROR, "cutscene_hidden_invalid", f"{key}: cutscene_hidden must be true or false, not {hidden!r}", key))
        return None
    return hidden


def is_door_machine(kind: str, model_name: str | None) -> bool:
    """A machine whose model is a door (src/level.c door_named: the last path part holds 'door'): an undrawn door leaves a hole where it gates a portal
    (door_gates_portal), so 'Draw: off' is refused for it."""
    return kind == "machine" and "door" in (model_name or "").replace("/", "\\").rsplit("\\", 1)[-1].lower()


def _check_draw_off(row, key, issues: list):
    """The row's draw_off as a bool, or None after an ERROR (not true / false)."""
    value = row.get("draw_off", False)
    if not isinstance(value, bool):
        issues.append(_issue(ERROR, "draw_off_invalid", f"{key}: draw_off must be true or false, not {value!r}", key))
        return None
    return value


def _check_dynamic_lights(row, key, issues: list):
    """The row's dynamic_lights ('off' / None), or False (an ERROR issue added) when it is neither."""
    try:
        return normalize_dynamic_lights(row.get("dynamic_lights"))
    except (TypeError, ValueError):
        issues.append(_issue(ERROR, "dynamic_lights_unknown", f"unknown dynamic_lights {row.get('dynamic_lights')!r} for {key} (automatic or off)", key))
        return False


def _check_hero(row, key, issues: list):
    """The row's hero ('on' / 'off' / None), or False (an ERROR issue added) when it is not one of them."""
    try:
        return normalize_hero(row.get("hero"))
    except (TypeError, ValueError):
        issues.append(_issue(ERROR, "hero_unknown", f"unknown hero {row.get('hero')!r} for {key} (auto, on or off)", key))
        return False


def _check_offset(row, key, issues: list):
    """(offset or None, yaw_offset or None) of the row, or False after an ERROR (out of range / wrong shape)."""
    try:
        return normalize_offset(row.get("offset")), normalize_yaw_offset(row.get("yaw_offset"))
    except (TypeError, ValueError) as error:
        issues.append(_issue(ERROR, "offset_invalid", f"{key}: {error}", key))
        return False


def _offset_info(key, move, turn, issues: list):
    parts = ([f"{move[0]:g}, {move[1]:g}, {move[2]:g} wu"] if move else []) + ([f"{turn} degrees of yaw"] if turn else [])
    if parts:
        issues.append(_issue(INFO, "offset_set", f"{key} is moved by {' and '.join(parts)} (user departure: OpenCE places "
                             "it where the scenario says)", key))


def _check_light_mask(row, key, issues: list):
    """The row's normalized light_mask (None: absent), or False after an ERROR (a name that is not a class, or all of them)."""
    try:
        return normalize_light_mask(row.get("light_mask"))
    except ValueError as error:
        issues.append(_issue(ERROR, "light_mask_invalid", f"{key}: {error}", key))
        return False


def _check_halo(row, key, issues: list):
    """The row's normalize_halo() (None: absent or off), or False after an ERROR (bad shape or a field out of range)."""
    try:
        return normalize_halo(row.get("halo"))
    except ValueError as error:
        issues.append(_issue(ERROR, "halo_invalid", f"{key}: {error}", key))
        return False


def _check_lod(row, key, issues: list):
    """The row's LOD (None / 'high' / 'low'), or False (an ERROR issue added) when it is not one of them."""
    try:
        return normalize_lod(row.get("lod"))
    except (TypeError, ValueError):
        issues.append(_issue(ERROR, "lod_unknown", f"unknown lod {row.get('lod')!r} for {key} (auto, high or low)", key))
        return False


def _check_actor(row, ctx: ProfileContext, issues: list, seen: set):
    scene, index = row.get("scene"), row.get("object_index")
    objects = ctx.objects
    if scene not in SCENES or not isinstance(index, int) or isinstance(index, bool) or not 0 <= index < len(objects):
        issues.append(_issue(ERROR, "actor_key", f"invalid cutscene actor key: {row!r}"))
        return
    key = actor_key(scene, index)
    if (scene, index) in seen:
        issues.append(_issue(ERROR, "actor_duplicate", f"duplicate cutscene actor override {key}", key))
        return
    seen.add((scene, index))
    source = objects[index]
    if row.get("object_name") and row["object_name"] != source.get("name"):
        issues.append(_issue(ERROR, "actor_stale", f"source actor name changed for {key}: profile says "
                             f"{row['object_name']!r}, scenario says {source.get('name')!r}; review this override", key))
        return
    try:
        rep = normalize_representation(row.get("representation"))
    except ValueError:
        issues.append(_issue(ERROR, "representation_unknown", f"unknown representation {row.get('representation')!r} for {key}", key))
        return
    level = _check_lod(row, key, issues)
    if level is False:
        return
    hidden = _check_hidden(row, key, issues)
    if hidden is None:
        return
    if hidden:
        issues.append(_issue(INFO, "actor_hidden", f"{key} is not drawn in {scene} (user departure: OpenCE draws it)", key))
    hero = _check_hero(row, key, issues)
    if hero is False:
        return
    if hero:
        issues.append(_issue(INFO, "actor_hero", f"{key} is a shadow hero {hero.upper()} in {scene} (user departure: the shadow volume list is forced)", key))
    lights = _check_dynamic_lights(row, key, issues)
    if lights is False:
        return
    if lights:
        issues.append(_issue(INFO, "actor_lights_off", f"{key} takes no dynamic lights in {scene} (user departure: OpenCE lights every object; it keeps the room's glow only)", key))
    moved = _check_offset(row, key, issues)
    if moved is False:
        return
    move, turn = moved
    _offset_info(key, move, turn, issues)
    variant = row.get("variant")
    if variant is not None and (not isinstance(variant, int) or isinstance(variant, bool) or not -32768 <= variant <= 32767):
        issues.append(_issue(ERROR, "variant_range", f"variant must fit a signed 16-bit value for {key}", key))
    model_tag = row.get("model_tag")
    chosen = None
    if model_tag is not None:
        chosen = ctx.models.get(int(model_tag))
        if chosen is None:
            issues.append(_issue(ERROR, "model_missing", f"model tag {model_tag} is not in models.pak ({key})", key))
            return
        if row.get("model_name") and row["model_name"] != chosen.get("name"):
            issues.append(_issue(ERROR, "model_renamed", f"model tag {model_tag} now names {chosen.get('name')}; "
                                 f"review this override ({key})", key))
            return
    kind = normalize_object_kind(source.get("object type", ""))
    effective = int(model_tag) if model_tag is not None else (ctx.actor_source_model(index) if ctx.object_models is not None else None)
    if model_tag is not None:
        family = model_family(chosen["name"])
        allowed = MODEL_FAMILIES.get(kind)
        if allowed is not None and family not in allowed:
            issues.append(_issue(WARNING, "model_family", f"model {chosen['name']} is outside the usual {kind} families "
                                 f"({', '.join(sorted(allowed))}); animation or collision may not fit ({key})", key))
    if effective is None:
        if rep is not None or model_tag is not None:
            issues.append(_issue(INFO, "model_lookup_unavailable", f"default model of {source.get('name')} could not be resolved "
                                 "(tags.pak/halotags unavailable); card checks skipped", key))
        return
    if rep == "mesh":
        issues.append(_issue(INFO, "mesh_is_default", f"{source.get('name')} already draws as a model in cutscenes", key))
    if rep == "card":
        status = ctx.card_status(effective, scene)
        found = _card_issue(ctx, status, effective, (key,), f" ({scene})")
        if found:
            issues.append(found)
    if rep is None and model_tag is None and variant is None and level is None and not hidden and not hero and not lights and not move and not turn:
        issues.append(_issue(INFO, "noop_row", f"{key} has no effect (Default everywhere)", key))


def _check_placement(row, ctx: ProfileContext, issues: list, seen: set):
    kind, block = row.get("kind"), row.get("block_index")
    if kind not in PLACEMENT_KINDS or not isinstance(block, int) or isinstance(block, bool) or block < 0:
        issues.append(_issue(ERROR, "placement_key", f"invalid placement key: {row!r}"))
        return
    key = placement_key(kind, block)
    if (kind, block) in seen:
        issues.append(_issue(ERROR, "placement_duplicate", f"duplicate placement override {key}", key))
        return
    seen.add((kind, block))
    try:
        rep = normalize_representation(row.get("representation"))
    except ValueError:
        issues.append(_issue(ERROR, "representation_unknown", f"unknown representation {row.get('representation')!r} for {key}", key))
        return
    try:
        cull = normalize_cull_distance(row.get("cull_distance"))
    except (TypeError, ValueError) as error:
        issues.append(_issue(ERROR, "cull_distance_invalid", f"{key}: {error}", key))
        return
    disabled = row.get("disabled", False)
    if not isinstance(disabled, bool):
        issues.append(_issue(ERROR, "disabled_invalid", f"{key}: disabled must be true or false, not {disabled!r}", key))
        return
    level = _check_lod(row, key, issues)
    if level is False:
        return
    hidden = _check_hidden(row, key, issues)
    if hidden is None:
        return
    nodraw = _check_draw_off(row, key, issues)
    if nodraw is None:
        return
    moved = _check_offset(row, key, issues)
    if moved is False:
        return
    move, turn = moved
    glow = _check_halo(row, key, issues)
    if glow is False:
        return
    masked = _check_light_mask(row, key, issues)
    if masked is False:
        return
    if masked and disabled:
        issues.append(_issue(WARNING, "light_mask_on_disabled", f"{key}: a light mask has no effect on a removed placement", key))
    elif masked:
        issues.append(_issue(INFO, "light_mask_set", f"{key}: its light leaves out {', '.join(masked)} (user departure: OpenCE picks the lights of an object by distance and "
                             "brightness only)", key))
    if rep is None and cull is None and not disabled and level is None and not hidden and not nodraw and not move and not turn and not glow and not masked:
        issues.append(_issue(INFO, "noop_row", f"{key} has no effect (Default)", key))
    if glow and disabled:
        issues.append(_issue(WARNING, "halo_on_disabled", f"{key}: a halo has no effect on a removed placement", key))
    elif glow:
        issues.append(_issue(INFO, "halo_set", f"{key} has a glow disc (user departure: OpenCE has no per-object sprite "
                             "glow)", key))
    if (move or turn) and kind in NEVER_DISABLE_KINDS:
        issues.append(_issue(ERROR, "offset_device", f"{key}: a {kind} cannot be moved, doors bind to their position and "
                             "the mission scripts address devices by name", key))
    elif (move or turn) and disabled:
        issues.append(_issue(WARNING, "offset_on_disabled", f"{key}: an offset has no effect on a removed placement", key))
    elif move or turn:
        _offset_info(key, move, turn, issues)
    if hidden and disabled:
        issues.append(_issue(WARNING, "hidden_on_disabled", f"{key}: hide in cutscene has no effect on a removed placement", key))
    if nodraw and disabled:
        issues.append(_issue(WARNING, "draw_off_on_disabled", f"{key}: draw off has no effect on a removed placement", key))
    elif nodraw:
        issues.append(_issue(INFO, "draw_off_set", f"{key} is loaded but never drawn in gameplay (user departure: OpenCE draws every object)", key))
    elif hidden:
        issues.append(_issue(INFO, "placement_hidden", f"{key} is not drawn in cutscenes (user departure: OpenCE draws it)", key))
    if disabled and kind in NEVER_DISABLE_KINDS:
        issues.append(_issue(ERROR, "disabled_device", f"{key}: a {kind} cannot be disabled, the mission scripts address "
                             "devices by name", key))
    elif disabled:
        issues.append(_issue(INFO, "placement_disabled", f"{key} is left out of the Dreamcast build (user departure: "
                             "OpenCE creates it)", key))
    if cull is not None:
        issues.append(_issue(INFO, "placement_culled", f"{key} stops drawing beyond {cull:g} wu (user departure: OpenCE "
                             "has no per-object draw distance)", key))
        if disabled:
            issues.append(_issue(WARNING, "cull_on_disabled", f"{key}: draw distance has no effect on a disabled placement", key))
    table = ctx.placement_table(kind)
    if kind != "light_fixture" or table:
        if block >= len(table):
            issues.append(_issue(ERROR, "placement_stale", f"{key}: the scenario has only {len(table)} {kind} placements", key))
            return
        scenario = table[block]
        pos = row.get("pos")
        if not isinstance(pos, list) or len(pos) != 3 or any(abs(float(a) - float(b)) > 1e-3 for a, b in zip(pos, scenario.get("position", [0, 0, 0]))):
            issues.append(_issue(ERROR, "placement_stale", f"{key}: position no longer matches the scenario placement "
                                 f"{scenario.get('position')}; review this override", key))
            return
        if row.get("name") and scenario.get("name", -1) >= 0 and ctx.objects[scenario["name"]].get("name") != row["name"]:
            issues.append(_issue(ERROR, "placement_stale", f"{key}: name changed to {ctx.objects[scenario['name']].get('name')!r}", key))
            return
        if (move or turn) and scenario.get("name", -1) >= 0:
            issues.append(_issue(ERROR, "offset_named", f"{key}: a named placement cannot be moved, the runtime finds its "
                                 "script name by the scenario position", key))
            return
        if scenario.get("not placed"):
            issues.append(_issue(INFO, "placement_script_created", f"{key} is created by a script (not automatic), "
                                 "the override applies when it exists", key))
        source = ctx.placement_source_model(kind, block)
        if source is not None and row.get("model_tag") is not None and int(row["model_tag"]) != source:
            issues.append(_issue(ERROR, "placement_stale", f"{key}: model tag {row['model_tag']} is now {source}; review this override", key))
            return
    tag = row.get("model_tag")
    if tag is None or int(tag) not in ctx.models:
        issues.append(_issue(ERROR, "model_missing", f"{key}: model tag {tag} is not in models.pak", key))
        return
    if kind in ("biped", "vehicle") and not disabled:
        issues.append(_issue(WARNING, "placement_not_in_campaign", f"{key}: campaign mode does not load .pl {kind} rows; "
                             "this override has no effect in the campaign", key))
    if rep == "card":
        found = _card_issue(ctx, ctx.card_status(int(tag)), int(tag), (key,))
        if found:
            issues.append(found)


def _check_spawn(row, ctx: ProfileContext, issues: list, seen: set):
    sid = row.get("id") if isinstance(row, dict) else None
    if not isinstance(sid, int) or isinstance(sid, bool) or sid < 0:
        issues.append(_issue(ERROR, "spawn_key", f"invalid spawn row: {row!r}"))
        return
    key = spawn_key(sid)
    if sid in seen:
        issues.append(_issue(ERROR, "spawn_duplicate", f"duplicate spawn override {key}", key))
        return
    seen.add(sid)
    disabled = row.get("disabled") is True
    tag = row.get("model_tag")
    if tag is not None and (not isinstance(tag, int) or isinstance(tag, bool)):
        issues.append(_issue(ERROR, "spawn_model_invalid", f"{key}: model_tag must be a number", key))
        return
    level = _check_lod(row, key, issues)
    if level is False:
        return
    try:
        move = normalize_offset(row.get("offset"))
    except (TypeError, ValueError) as error:
        issues.append(_issue(ERROR, "offset_invalid", f"{key}: {error}", key))
        return
    if not disabled and tag is None and level is None and move is None:
        issues.append(_issue(INFO, "noop_row", f"{key} has no effect (not disabled, no model change, Auto LOD, not moved)", key))
        return
    if tag is not None and tag not in ctx.models:
        issues.append(_issue(ERROR, "model_missing", f"{key}: model tag {tag} is not in models.pak", key))
        return
    manifest = (ctx.runtime_audit or {}).get("spawns") if ctx is not None else None
    if manifest:
        if sid >= len(manifest):
            issues.append(_issue(ERROR, "spawn_stale", f"{key}: the campaign package has only {len(manifest)} spawns", key))
            return
        entry = manifest[sid]
        for field_name in ("encounter", "squad"):
            if row.get(field_name) and entry.get(field_name) != row.get(field_name):
                issues.append(_issue(ERROR, "spawn_stale", f"{key}: {field_name} is now {entry.get(field_name)!r}, "
                                     f"the override named {row.get(field_name)!r}; review it", key))
                return
        where = f"{entry.get('encounter')}/{entry.get('squad')} ({entry.get('unit', '').split(chr(92))[-1]})"
        original = entry.get("model_original", entry.get("model"))
        if tag is not None and tag == original and not disabled and level is None:
            issues.append(_issue(INFO, "noop_row", f"{key} names the model the spawn already has", key))
            return
    else:
        where = f"{row.get('encounter')}/{row.get('squad')}"
    if move:
        issues.append(_issue(INFO, "spawn_moved", f"{key} {where} starts {move[0]:g}, {move[1]:g}, {move[2]:g} wu from the scenario's starting location (her request, authoring tool: the "
                             "actor keeps its AI, so the position changes the fight; OpenCE places it at the scenario's starting location, ai/encounters.c encounter_get_actor_starting_location)", key))
    if disabled:
        issues.append(_issue(INFO, "spawn_disabled", f"{key} {where} is left out of the Dreamcast build; scripts see the "
                             "squad as never placed (user departure: OpenCE places it)", key))
    if tag is not None:
        issues.append(_issue(INFO, "spawn_model_swapped", f"{key} {where} is drawn as {ctx.model_name(tag)}; its health, shield, "
                             "size and behaviour stay those of the original actor (user departure)", key))
        if model_family(ctx.model_name(tag)) != "characters":
            issues.append(_issue(WARNING, "spawn_model_family", f"{key}: {ctx.model_name(tag)} is not a character model; "
                                 "it has no walk or idle animation, so the actor stands in its bind pose", key))


def check_profile(profile: dict, ctx: ProfileContext | None = None, assets: Path | None = None) -> list[Issue]:
    """Structured validation. Never raises for content problems; returns Issues sorted error > warning > info."""
    issues: list[Issue] = []
    if not isinstance(profile, dict) or profile.get("schema") not in SUPPORTED_SCHEMAS \
            or not isinstance(profile.get("actors"), list):
        return [_issue(ERROR, "profile_format", "cutscene profile has invalid schema")]
    ctx = ctx or ProfileContext.from_assets(assets or ROOT / "assets_build" / "a10")
    seen_actors, seen_placements = set(), set()
    for row in profile["actors"]:
        if not isinstance(row, dict):
            issues.append(_issue(ERROR, "actor_key", f"invalid cutscene actor row: {row!r}"))
            continue
        _check_actor(row, ctx, issues, seen_actors)
    placements = profile.get("placements", [])
    if not isinstance(placements, list):
        issues.append(_issue(ERROR, "profile_format", "'placements' must be a list"))
        placements = []
    for row in placements:
        if not isinstance(row, dict):
            issues.append(_issue(ERROR, "placement_key", f"invalid placement row: {row!r}"))
            continue
        _check_placement(row, ctx, issues, seen_placements)
    spawns = profile.get("spawns", [])
    if not isinstance(spawns, list):
        issues.append(_issue(ERROR, "profile_format", "'spawns' must be a list"))
        spawns = []
    seen_spawns = set()
    for row in spawns:
        _check_spawn(row, ctx, issues, seen_spawns)
    if "character_lod_distance" in profile:
        try:
            if normalize_character_lod_distance(profile["character_lod_distance"]) is not None:
                issues.append(_issue(INFO, "character_lod_set", f"the character LOD distance is {profile['character_lod_distance']:g} wu instead of {CHARACTER_LOD_DEFAULT:g} "
                                     "(user departure: the rule is the port's own, OpenCE lowers by projected size)"))
        except ValueError as error:
            issues.append(_issue(ERROR, "character_lod_invalid", str(error)))
    for name in ("cameras", "camera_inserts"):
        if name in profile and not isinstance(profile[name], list):
            issues.append(_issue(ERROR, "profile_format", f"'{name}' must be a list"))
            profile = {**profile, name: []}
    _check_camera_rows(profile, issues)
    # whole-scene checks need the replay of the built event stream
    if ctx.cinematics is not None and profile["actors"]:
        created = {s: set() for s in range(len(ctx.cinematics["scenes"]))}
        for s, (first, count, *_rest) in enumerate(ctx.cinematics["scenes"]):
            created[s] = {e[2] for e in ctx.cinematics["events"][first:first + count] if e[1] == OP_CREATE}
        for row in profile["actors"]:
            if isinstance(row, dict) and row.get("scene") in SCENES and isinstance(row.get("object_index"), int)                     and row["object_index"] not in created[SCENES.index(row["scene"])]:
                key = actor_key(row["scene"], row["object_index"])
                issues.append(_issue(INFO, "actor_not_created", f"{key} is never created in {row['scene']}; the override has no effect", key))
    # Budgets: a profile that asks for cards on cutscene actors OR on gameplay placements gets checked. An empty profile does
    # not.
    def card_row(row):
        try:
            return isinstance(row, dict) and normalize_representation(row.get("representation")) == "card"
        except ValueError:   # already an ERROR from _check_placement, which skips the budget below
            return False
    has_pl = any(card_row(r) for r in placements)
    if (profile["actors"] or has_pl) and not any(i.severity == ERROR for i in issues):
        budget = estimate_budget(profile, ctx=ctx)
        for entry in (budget["scenes"] if profile["actors"] else []):
            keys = sorted({k for m in entry["card_models"] for k in m["keys"]})
            where = f"{entry['scene']}/{entry['bsp_name']}"
            if entry["mixed_models"]:
                names = ", ".join(ctx.model_name(t).split("\\")[-1] for t in entry["mixed_models"])
                mkeys = sorted({k for m in entry["card_models"] if m["tag"] in entry["mixed_models"] for k in m["keys"]})
                issues.append(_issue(INFO, "mixed_representation", f"{where}: {names} is both card and model in this BSP "
                                     "(supported, both stay resident)", *mkeys))
            if entry["over_cap"]:
                issues.append(_issue(WARNING, "card_budget_cap", f"{where}: cards need ~{entry['card_bytes'] // 1024} KB, over the "
                                     f"{entry['cap_bytes'] // 1024} KB cinematic card cap; some will draw as models", *keys))
            elif entry["tight"]:
                issues.append(_issue(WARNING, "card_budget_tight", f"{where}: cards need ~{entry['card_bytes'] // 1024} KB, within "
                                     f"{entry['reserve_bytes'] // 1024} KB of the {entry['cap_bytes'] // 1024} KB cap; the runtime also "
                                     "needs that much free VRAM after BSP/mesh textures, so some may fall back to models", *keys))
        for entry in budget["gameplay"]:
            keys = sorted({k for m in entry["card_models"] for k in m["keys"] if m["from_profile"]})
            if entry["over_cap"]:
                issues.append(_issue(WARNING, "card_budget_cap", f"gameplay {entry['bsp_name']}: cards need ~{entry['card_bytes'] // 1024} KB, over "
                                     f"the {entry['cap_bytes'] // 1024} KB gameplay cap; some will draw as models", *keys))
            elif entry["tight"]:
                issues.append(_issue(WARNING, "card_budget_tight", f"gameplay {entry['bsp_name']}: cards need ~{entry['card_bytes'] // 1024} KB, "
                                     f"within {entry['reserve_bytes'] // 1024} KB of the {entry['cap_bytes'] // 1024} KB cap", *keys))
    order = {ERROR: 0, WARNING: 1, INFO: 2}
    return sorted(issues, key=lambda i: order[i.severity])


def validate_profile(profile: dict, inventory: dict | None = None, model_rows: list | None = None,
                     impostor_rows: list | None = None, *, ctx: ProfileContext | None = None,
                     assets: Path | None = None, object_models: dict | None = None) -> list[Issue]:
    """Raising wrapper for builds: ProfileError on any ERROR issue, otherwise returns the warnings/infos."""
    if ctx is None:
        if assets is not None:
            ctx = ProfileContext.from_assets(assets, object_models=object_models)
        else:
            ctx = ProfileContext(inventory=inventory, model_rows=model_rows or [], impostor_rows=impostor_rows or [],
                                 object_models=object_models)
    issues = check_profile(profile, ctx)
    errors = [i for i in issues if i.severity == ERROR]
    if errors:
        raise ProfileError(errors)
    return issues


# ---------------------------------------------------------------- identity check (staleness without models/cards)
def identity_problems(profile: dict, inventory: dict) -> list[str]:
    """Reasons a profile's keys no longer point at the same scenario objects (names, positions)."""
    objects = inventory.get("object names", [])
    problems = []
    for row in profile.get("actors", []):
        index = row.get("object_index")
        if row.get("scene") not in SCENES or not isinstance(index, int) or not 0 <= index < len(objects):
            problems.append(f"actor {row.get('scene')}/{index}: no such scenario object")
        elif row.get("object_name") and row["object_name"] != objects[index].get("name"):
            problems.append(f"actor {row['scene']}/{index}: name {row['object_name']!r} is now {objects[index].get('name')!r}")
    for row in profile.get("placements", []):
        kind, block = row.get("kind"), row.get("block_index")
        if kind in PLACEMENT_KINDS and PLACEMENT_KINDS[kind][1] not in inventory:
            continue   # the scenario export has no such table (light fixtures): nothing to compare against
        table = inventory.get(PLACEMENT_KINDS[kind][1], []) if kind in PLACEMENT_KINDS else None
        if table is None or not isinstance(block, int) or not 0 <= block < len(table):
            problems.append(f"placement {kind}/{block}: no such scenario placement")
        elif any(abs(float(a) - float(b)) > 1e-3 for a, b in zip(row.get("pos", [0, 0, 0]), table[block].get("position", [0, 0, 0]))):
            problems.append(f"placement {kind}/{block}: position changed")
    return problems


# ---------------------------------------------------------------- store
_DEFAULT_PROJECT = PROJECT   # captured at import: migration only ever touches the real default folder, never a patched one


def migrate_project_dir(project_dir: Path | None = None, legacy: Path | None = None) -> Path | None:
    """One-time rename of the editor folder: assets_editable/cutscene-editor -> assets_editable/dce-map-editor.

    Moves the old folder when the new one does not exist yet and the old holds a project.json. Returns the old path when
    a move happened, else None. Never merges: when both exist the old folder is left alone (the new one wins).
    The old folder is always the new folder's sibling `cutscene-editor`, so a caller pointed at another directory
    (tests, --project-dir) can never pull the real project out of the repository."""
    import shutil
    new = Path(project_dir) if project_dir else PROJECT
    if legacy is None:
        if new.resolve() != _DEFAULT_PROJECT.resolve():
            return None
        legacy = new.parent / "cutscene-editor"
    old = Path(legacy)
    if new.exists() or not (old / "project.json").is_file():
        return None
    new.parent.mkdir(parents=True, exist_ok=True)
    shutil.move(str(old), str(new))
    return old


def recommended_file(map_id: str | None) -> Path | None:
    """The shipped Recommended Settings profile of a map (RECOMMENDED_DIR/profiles/<map>.json), None when the map has none."""
    path = RECOMMENDED_DIR / "profiles" / f"{map_id}.json" if map_id else None
    return path if path is not None and path.is_file() else None


def recommended_map_of(project_dir: Path) -> str | None:
    """The map id when project_dir is the editor's default profile folder (PROJECT = a10, PROJECT/maps/<map>) and that map ships
    Recommended Settings; None for any other folder (a test's or an explicit --project-dir: those stay exactly as they are)."""
    base, here = PROJECT.resolve(), Path(project_dir).resolve()
    map_id = "a10" if here == base else here.name if here.parent == base / "maps" else None
    return map_id if recommended_file(map_id) else None


def _legacy_fallback(project_dir: Path) -> Path:
    """Read-only callers (builds) never move anything: when the new folder is missing and the old sibling has a project,
    read the old one in place."""
    old = project_dir.parent / "cutscene-editor"
    if not (project_dir / "project.json").is_file() and (old / "project.json").is_file():
        return old
    return project_dir


class ProfileStore:
    """Immutable named versions, a separate editable copy, and a pinned build ID.

    read_only=True never creates directories or writes files (builds use it): a missing project is an error."""

    def __init__(self, assets: Path, *, read_only: bool = False, project_dir: Path | None = None, use_recommended: bool = True,
                 recommended_map: str | None = None):
        """use_recommended: a NEW project (the editor's default folder, a map that ships Recommended Settings) starts from them; False starts from the
        source defaults. recommended_map names the map explicitly (tests); None = found from the folder (recommended_map_of)."""
        self.assets = Path(assets).resolve()
        self.read_only = read_only
        self.project_dir = Path(project_dir) if project_dir else PROJECT
        if read_only:
            self.project_dir = _legacy_fallback(self.project_dir)
        elif not project_dir:
            migrate_project_dir()
        self.recommended_map = recommended_map if recommended_file(recommended_map) else recommended_map_of(self.project_dir)
        self.use_recommended = use_recommended
        self.versions_dir = self.project_dir / "versions"
        self.defaults_dir = self.project_dir / "defaults"
        self.working_path = self.project_dir / "working.json"
        self.project_path = self.project_dir / "project.json"
        self.fingerprint = source_fingerprint(self.assets)
        if read_only:
            if not self.project_path.is_file():
                if not self.recommended_map:
                    raise FileNotFoundError(f"no dce-map-editor project at {self.project_path}")
                self.project = self._recommended_project()   # a fresh clone: the build uses the shipped Recommended Settings, nothing is written
            else:
                self.project = self._read_project()
        else:
            # Opening an existing project writes nothing; files change only when something is saved.
            self.project = self._read_project() if self.project_path.is_file() else self._create()

    # -- plumbing
    def _require_writable(self):
        if self.read_only:
            raise PermissionError("profile store was opened read-only (build mode)")

    def _read_project(self) -> dict:
        project = json.loads(self.project_path.read_text(encoding="utf-8"))
        if project.get("schema") not in SUPPORTED_SCHEMAS or not isinstance(project.get("versions"), list):
            raise ValueError("cutscene editor project has unsupported format")
        return project

    def _write_project(self):
        self._require_writable()
        self.project["current_default"] = self.fingerprint
        snapshot = self.defaults_dir / f"{self.fingerprint}.json"
        if not snapshot.exists():
            _write_json(snapshot, default_profile(self.fingerprint, self.fingerprint))
        _write_json(self.project_path, self.project)

    def _create(self) -> dict:
        baseline_path = self.defaults_dir / f"{self.fingerprint}.json"
        if not baseline_path.exists():
            _write_json(baseline_path, default_profile(self.fingerprint, self.fingerprint))
        profile_id = str(uuid.uuid4())
        profile = default_profile(profile_id, self.fingerprint, "Source Default")
        profile["baseline"] = self.fingerprint
        _write_json(self.versions_dir / f"{profile_id}.json", profile)
        _write_json(self.working_path, profile)
        project = {"schema": SCHEMA, "current_default": self.fingerprint,
                   "versions": [{"id": profile_id, "name": "Source Default"}],
                   "build_version_id": profile_id, "working_version_id": profile_id}
        _write_json(self.project_path, project)
        if self.recommended_map and self.use_recommended:
            self.project = project
            rid = self.ensure_recommended()
            self.project["build_version_id"] = self.project["working_version_id"] = rid
            self._write_project()
            _write_json(self.working_path, self.load_version(rid))
        elif self.recommended_map:
            self._blank_reflection()   # the source-defaults start: no shipped reflection choice shows through
        return self.project if self.recommended_map and self.use_recommended else project

    # -- Recommended Settings (tools/mapeditor/recommended): her pinned version of the map, shipped with the repo
    def _recommended_raw(self) -> dict:
        return _read_json(recommended_file(self.recommended_map))

    def _recommended_project(self) -> dict:
        """The in-memory project of a clone that has no editor folder yet: the one Recommended Settings version, pinned and working. Nothing is written."""
        rid = self._recommended_raw()["id"]
        return {"schema": SCHEMA, "current_default": self.fingerprint, "versions": [{"id": rid, "name": RECOMMENDED_NAME}],
                "build_version_id": rid, "working_version_id": rid}

    def _blank_reflection(self):
        """Source-defaults start: empty reflection files where none exist, so reflection_materials does not fall back to the shipped ones."""
        import reflection_materials as rm
        for path, body in ((self.project_dir / rm.FILE, {"version": 1, "models": {}, "bsp": {}}),
                           (PROJECT / rm.GLOBAL_FILE, {"version": 1, "names": {}})):
            if not path.exists():
                _write_json(path, body)

    def ensure_recommended(self) -> str | None:
        """The id of the 'Recommended Settings' version, saved into the project when it is not there yet (never pinned, never made the working copy,
        never overwritten). None when this map ships none."""
        if not self.recommended_map:
            return None
        self._require_writable()
        raw = self._recommended_raw()
        rid = raw["id"]
        if not any(row["id"] == rid for row in self.project["versions"]):
            name = RECOMMENDED_NAME
            if any(row["name"].casefold() == name.casefold() for row in self.project["versions"]):
                name = f"{RECOMMENDED_NAME} ({rid[:4]})"
            _write_json(self.version_path(rid), dict(raw, name=name))
            self.project["versions"].append({"id": rid, "name": name})
            self._write_project()
        return rid

    @cached_property
    def inventory(self) -> dict:
        return json.loads((self.assets / "campaign/inventory.json").read_text(encoding="utf-8"))

    @cached_property
    def legacy_fingerprint(self) -> str | None:
        try:
            return legacy_fingerprint(self.assets)
        except FileNotFoundError:
            return None

    def version_path(self, profile_id: str) -> Path:
        path = self.versions_dir / f"{profile_id}.json"
        if self.recommended_map and not self.project_path.is_file() and not path.is_file() and profile_id == self._recommended_raw()["id"]:
            return recommended_file(self.recommended_map)   # the in-memory project of a fresh clone
        return path

    # -- staleness
    def status(self, profile: dict) -> tuple[str, list[str]]:
        """('current'|'legacy'|'accepted'|'stale', reasons).

        current  : identity fingerprint matches.
        legacy   : schema-1 fingerprint that still matches the five-file hash of the current assets (nothing changed).
        accepted : fingerprint differs (assets rebuilt) but every actor/placement key still names the same scenario object.
        stale    : a key no longer points at the same object; needs review."""
        fp = profile.get("source_fingerprint")
        if fp == self.fingerprint:
            return "current", []
        if profile.get("schema") == 1 and fp and fp == self.legacy_fingerprint:
            return "legacy", []
        problems = identity_problems(profile, self.inventory)
        return ("stale", problems) if problems else ("accepted", [])

    def versions(self) -> list[dict]:
        result = []
        for item in self.project["versions"]:
            path = self.version_path(item["id"])
            if path.is_file():
                profile = _read_json(path)
                state, reasons = self.status(profile)
                result.append({"id": item["id"], "name": item["name"], "stale": state == "stale",
                               "status": state, "reasons": reasons})
        return result

    # -- reads (always schema-2, in memory; files are untouched)
    def _upgraded(self, raw: dict) -> dict:
        state, _ = self.status(raw)
        return upgrade_profile(raw, self.fingerprint if state != "stale" else None)

    def load_working(self) -> dict:
        if self.working_path.is_file():
            return self._upgraded(_read_json(self.working_path))
        return self.load_version(self.project["working_version_id"])

    def load_version(self, profile_id: str) -> dict:
        return self._upgraded(_read_json(self.version_path(profile_id)))

    # -- writes
    def _normalize(self, profile: dict) -> dict:
        """Schema-2 copy. The fingerprint is re-stamped only when every key still names the same scenario object;
        a stale profile keeps its old fingerprint so it stays visibly stale."""
        if not isinstance(profile, dict) or profile.get("schema") not in SUPPORTED_SCHEMAS or not isinstance(profile.get("actors"), list):
            raise ValueError("invalid cutscene profile data")
        out = upgrade_profile(profile)
        problems = identity_problems(out, self.inventory)
        if not out.get("source_fingerprint") or not problems:
            out["source_fingerprint"] = self.fingerprint
        return out

    def write_working(self, profile: dict) -> None:
        self._require_writable()
        _write_json(self.working_path, self._normalize(profile))

    def activate_version(self, profile_id: str) -> dict:
        self._require_writable()
        profile = self.load_version(profile_id)
        self.project["working_version_id"] = profile_id
        self._write_project()
        self.write_working(profile)
        return profile

    def save_as_version(self, name: str, profile: dict) -> dict:
        self._require_writable()
        name = " ".join(name.split()).strip()
        if not name:
            raise ValueError("version name cannot be empty")
        if any(row["name"].casefold() == name.casefold() for row in self.project["versions"]):
            raise ValueError(f"version already exists: {name}")
        profile_id = str(uuid.uuid4())
        saved = self._normalize(profile)
        saved.update(id=profile_id, name=name, created_utc=datetime.now(timezone.utc).isoformat())
        _write_json(self.version_path(profile_id), saved)
        self.project["versions"].append({"id": profile_id, "name": name})
        self.project["working_version_id"] = profile_id
        self._write_project()
        self.write_working(saved)
        return saved

    def reset_defaults(self) -> dict:
        profile = default_profile("", self.fingerprint, "Defaults (working copy)")
        profile["baseline"] = self.fingerprint
        if not self.read_only:
            self.write_working(profile)
        return profile

    def restamp(self, profile: dict) -> tuple[dict, list[str]]:
        """Explicit review step: stamp the current fingerprint if the keys still match; else report why not."""
        problems = identity_problems(profile, self.inventory)
        out = upgrade_profile(profile)
        if not problems:
            out["source_fingerprint"] = self.fingerprint
        return out, problems

    def mark_build_version(self, profile_id: str) -> None:
        self._require_writable()
        self.load_version(profile_id)
        self.project["build_version_id"] = profile_id
        self._write_project()

    def build_profile(self) -> dict:
        """The pinned version for a build: schema 2 in memory, never written back."""
        profile_id = self.project.get("build_version_id")
        if not profile_id:
            return default_profile("", self.fingerprint)
        raw = _read_json(self.version_path(profile_id))
        state, reasons = self.status(raw)
        if state == "stale":
            raise ValueError("selected build version no longer matches the scenario assets: " + "; ".join(reasons[:4]) +
                             " -- open the editor, review it and save a new version")
        return upgrade_profile(raw, self.fingerprint)


def load_selected_build_profile(assets: Path | None = None, project_dir: Path | None = None) -> dict | None:
    """Read the saved build pin (read-only, no side effects); None when the editor has no project."""
    pdir = _legacy_fallback(Path(project_dir) if project_dir else PROJECT)
    if not (pdir / "project.json").is_file() and not recommended_map_of(pdir):   # no editor folder: the shipped Recommended Settings, if the map has them
        return None
    root = Path(assets or ROOT / "assets_build" / "a10")
    return ProfileStore(root, read_only=True, project_dir=pdir).build_profile()


# ACTORS ARE NEVER REMOVED BY A PIN (2026-11-04 "keep the spawns", 1:1 gameplay): in a non-a10 map's pin every spawn row and every biped / vehicle placement row loses its
# `disabled` flag before the bake. Scenery, light fixtures, LOD, cutscene-hidden, offsets, cull, halo and Card rows apply as saved. (a10 has its own pin and path.)
ACTOR_PLACEMENT_KINDS = ("biped", "vehicle")
# The one exception (2026-11-20, F-A30A-POD-HIDE: the crashed pod and the three dead marines in it cost frame rate at the a30 start; 2026-11-22 save also took the pilot out
# of it, Recommended Settings ship it): a30's `pilot_intro` and `dead_marine_1..3` rows keep their `disabled` flag, and convert_campaign.build_bodies leaves those four out of
# campaign/bodies.bin (a pilot left in would hang at the removed pod's driver marker). Named rows of one map only: every other map and every other row is as before.
HIDDEN_BODY_NAMES = {"a30": ("pilot_intro", "dead_marine_1", "dead_marine_2", "dead_marine_3")}


def map_pin(map_name: str, assets: Path | None = None) -> dict | None:
    """The build pin of a non-a10 map's own editor folder (assets_editable/dce-map-editor/maps/<map>, else its shipped Recommended Settings), read-only, as a profile whose
    `placements` and `spawns` rows the bake applies (convert_placements, convert_campaign). a10 and a map with no pin: None (a10 has its own pin, load_selected_build_profile).
    Disabled actor rows stay enabled (ACTOR_PLACEMENT_KINDS, every spawn row), except the named bodies of HIDDEN_BODY_NAMES."""
    pdir = PROJECT / "maps" / map_name
    if map_name == "a10" or not ((pdir / "project.json").is_file() or recommended_map_of(pdir)):
        return None
    pin = load_selected_build_profile(Path(assets) if assets else ROOT / "assets_build" / map_name, pdir)
    if not pin:
        return None
    out = dict(pin)
    keep = HIDDEN_BODY_NAMES.get(map_name, ())
    out["placements"] = [dict(r, disabled=False) if r.get("disabled") and r.get("kind") in ACTOR_PLACEMENT_KINDS and r.get("name") not in keep else r
                         for r in pin.get("placements", [])]
    out["spawns"] = [dict(r, disabled=False) if r.get("disabled") else r for r in pin.get("spawns", [])]
    return out


def hidden_bodies(pin: dict | None) -> set:
    """The scenario biped block indexes whose body a map_pin hides (the disabled rows map_pin kept: HIDDEN_BODY_NAMES); empty without a pin."""
    return {r["block_index"] for r in (pin or {}).get("placements", []) if r.get("kind") == "biped" and r.get("disabled") and isinstance(r.get("block_index"), int)}
