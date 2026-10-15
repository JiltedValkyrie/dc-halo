#!/usr/bin/env python3
"""Saved cutscene editor settings and build-version pin."""
from __future__ import annotations

from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import uuid

ROOT = Path(__file__).resolve().parents[2]
PROJECT = ROOT / "assets_editable" / "cutscene-editor"
VERSIONS = PROJECT / "versions"
DEFAULTS = PROJECT / "defaults"
WORKING = PROJECT / "working.json"
PROJECT_FILE = PROJECT / "project.json"
SCHEMA = 1
MODEL_FAMILIES = {
    "biped": {"characters"}, "vehicle": {"vehicles", "scenery"},
    "weapon": {"weapons"}, "equipment": {"powerups", "weapons"},
    "machine": {"devices", "scenery"}, "control": {"devices", "scenery"},
    "scenery": {"scenery", "devices", "powerups", "effects", "cinematics"},
}
SOURCE_FILES = (
    "campaign/inventory.json",
    "campaign/scripts.json",
    "models.json",
    "bitmaps.json",
    "impostors.json",
)
SCENES = ("x10", "x20", "x30")


def source_fingerprint(assets: Path) -> str:
    digest = hashlib.sha256()
    for rel in SOURCE_FILES:
        path = assets / rel
        if not path.is_file():
            raise FileNotFoundError(f"asset input missing: {path}")
        digest.update(rel.encode("utf-8"))
        digest.update(b"\0")
        with path.open("rb") as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(block)
        digest.update(b"\0")
    return digest.hexdigest()


def _write_json(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    temp = path.with_suffix(path.suffix + ".tmp")
    temp.write_text(json.dumps(data, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    temp.replace(path)


def _read_json(path: Path) -> dict:
    data = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(data, dict) or data.get("schema") != SCHEMA:
        raise ValueError(f"unsupported cutscene profile: {path}")
    return data


class ProfileStore:
    """Immutable named versions, a separate editable copy, and pinned build ID."""

    def __init__(self, assets: Path):
        self.assets = Path(assets).resolve()
        self.fingerprint = source_fingerprint(self.assets)
        self.project_path = PROJECT_FILE
        PROJECT.mkdir(parents=True, exist_ok=True)
        VERSIONS.mkdir(parents=True, exist_ok=True)
        DEFAULTS.mkdir(parents=True, exist_ok=True)
        self.project = self._load_or_create()
        self._refresh_default_snapshot()

    def _load_or_create(self) -> dict:
        if PROJECT_FILE.is_file():
            project = json.loads(PROJECT_FILE.read_text(encoding="utf-8"))
            if project.get("schema") != SCHEMA or not isinstance(project.get("versions"), list):
                raise ValueError("cutscene editor project has unsupported format")
            return project

        baseline_id = self.fingerprint
        baseline_path = DEFAULTS / f"{baseline_id}.json"
        if not baseline_path.exists():
            _write_json(baseline_path, self._default_profile(baseline_id))
        profile_id = str(uuid.uuid4())
        profile = self._default_profile(profile_id)
        profile.update(id=profile_id, name="Source Default", baseline=baseline_id)
        _write_json(VERSIONS / f"{profile_id}.json", profile)
        _write_json(WORKING, profile)
        project = {
            "schema": SCHEMA,
            "current_default": baseline_id,
            "versions": [{"id": profile_id, "name": "Source Default"}],
            "build_version_id": profile_id,
            "working_version_id": profile_id,
        }
        _write_json(PROJECT_FILE, project)
        return project

    def _default_profile(self, profile_id: str) -> dict:
        return {
            "schema": SCHEMA,
            "id": profile_id,
            "name": "Defaults",
            "created_utc": datetime.now(timezone.utc).isoformat(),
            "source_fingerprint": self.fingerprint,
            "actors": [],
        }

    def _refresh_default_snapshot(self) -> None:
        path = DEFAULTS / f"{self.fingerprint}.json"
        if not path.exists():
            _write_json(path, self._default_profile(self.fingerprint))
        if self.project.get("current_default") != self.fingerprint:
            self.project["current_default"] = self.fingerprint
            _write_json(PROJECT_FILE, self.project)

    def version_path(self, profile_id: str) -> Path:
        return VERSIONS / f"{profile_id}.json"

    def versions(self) -> list[dict]:
        result = []
        for item in self.project["versions"]:
            path = self.version_path(item["id"])
            if path.is_file():
                profile = _read_json(path)
                result.append({"id": item["id"], "name": item["name"],
                               "stale": profile.get("source_fingerprint") != self.fingerprint})
        return result

    def load_working(self) -> dict:
        if WORKING.is_file():
            return _read_json(WORKING)
        return self.load_version(self.project["working_version_id"])

    def write_working(self, profile: dict) -> None:
        profile = self._normalize(profile)
        _write_json(WORKING, profile)

    def _normalize(self, profile: dict) -> dict:
        if profile.get("schema") != SCHEMA or not isinstance(profile.get("actors"), list):
            raise ValueError("invalid cutscene profile data")
        out = dict(profile)
        out["schema"] = SCHEMA
        out["source_fingerprint"] = self.fingerprint
        return out

    def load_version(self, profile_id: str) -> dict:
        return _read_json(self.version_path(profile_id))

    def activate_version(self, profile_id: str) -> dict:
        profile = self.load_version(profile_id)
        self.project["working_version_id"] = profile_id
        _write_json(PROJECT_FILE, self.project)
        self.write_working(profile)
        return profile

    def save_as_version(self, name: str, profile: dict) -> dict:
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
        _write_json(PROJECT_FILE, self.project)
        self.write_working(saved)
        return saved

    def reset_defaults(self) -> dict:
        source = _read_json(DEFAULTS / f"{self.fingerprint}.json")
        profile = dict(source)
        profile.update(id="", name="Defaults (working copy)", baseline=self.fingerprint)
        self.write_working(profile)
        return profile

    def mark_build_version(self, profile_id: str) -> None:
        self.load_version(profile_id)
        self.project["build_version_id"] = profile_id
        _write_json(PROJECT_FILE, self.project)

    def build_profile(self) -> dict:
        profile_id = self.project.get("build_version_id")
        if not profile_id:
            return self._default_profile("")
        profile = self.load_version(profile_id)
        if profile.get("source_fingerprint") != self.fingerprint:
            raise ValueError("selected build version uses different source assets; reopen editor and save a new version")
        return profile


def actor_override(profile: dict, scene: str, object_index: int) -> dict:
    for row in profile.get("actors", []):
        if row.get("scene") == scene and int(row.get("object_index", -1)) == object_index:
            return row
    return {}


def set_actor_override(profile: dict, scene: str, object_index: int, object_name: str,
                       model_tag: int | None, variant: int | None, representation: str,
                       model_name: str | None = None) -> None:
    rows = [row for row in profile.get("actors", [])
            if not (row.get("scene") == scene and int(row.get("object_index", -1)) == object_index)]
    # Empty values mean source behavior; avoid filling a profile with no-op overrides.
    if model_tag is not None or variant is not None or representation != "source":
        row = {"scene": scene, "object_index": object_index, "object_name": object_name,
               "representation": representation}
        if model_tag is not None:
            row["model_tag"] = int(model_tag)
            if model_name:
                row["model_name"] = model_name
        if variant is not None:
            row["variant"] = int(variant)
        rows.append(row)
    profile["actors"] = sorted(rows, key=lambda row: (SCENES.index(row["scene"]), row["object_index"]))


def validate_profile(profile: dict, inventory: dict, model_rows: list[dict],
                     impostor_rows: list[dict] | None = None) -> None:
    """Reject stale actor keys and model/render choices the runtime cannot honor."""
    if profile.get("schema") != SCHEMA or not isinstance(profile.get("actors"), list):
        raise ValueError("cutscene profile has invalid schema")
    models = {int(row["tag"]): row for row in model_rows}
    cards = {int(row["tag"]): row for row in (impostor_rows or [])}
    objects = inventory.get("object names", [])
    placement_tables = {
        "scenery": ("scenery", "scenery palette"), "biped": ("bipeds", "biped palette"),
        "vehicle": ("vehicles", "vehicle palette"), "equipment": ("equipment", "equipment palette"),
        "weapon": ("weapons", "weapon palette"), "machine": ("machines", "machine palette"),
        "control": ("controls", "control palette"),
    }
    seen = set()
    for override in profile["actors"]:
        scene = override.get("scene")
        index = override.get("object_index")
        if scene not in SCENES or not isinstance(index, int) or not 0 <= index < len(objects):
            raise ValueError(f"invalid cutscene actor key: {override!r}")
        if override.get("object_name") and override["object_name"] != objects[index].get("name"):
            raise ValueError(f"source actor name changed for {scene}/{index}; review this override")
        key = (scene, index)
        if key in seen:
            raise ValueError(f"duplicate cutscene actor override: {scene}/{index}")
        seen.add(key)
        model_tag = override.get("model_tag")
        if model_tag is not None and int(model_tag) not in models:
            raise ValueError(f"model tag {model_tag} missing for {scene}/{index}")
        kind = objects[index].get("object type")
        chosen = models.get(int(model_tag)) if model_tag is not None else None
        if chosen and override.get("model_name") and override["model_name"] != chosen.get("name"):
            raise ValueError(f"model tag {model_tag} now names {chosen.get('name')}; review this override")
        if chosen:
            family = chosen["name"].split("\\", 1)[0]
            if family not in MODEL_FAMILIES.get(kind, set()):
                raise ValueError(f"model {chosen['name']} is incompatible with {kind} actor {objects[index]['name']}")
        variant = override.get("variant")
        if variant is not None and (not isinstance(variant, int) or not -32768 <= variant <= 32767):
            raise ValueError(f"variant must fit a signed 16-bit value for {scene}/{index}")
        representation = override.get("representation", "source")
        if representation not in ("source", "mesh", "card"):
            raise ValueError(f"unknown representation {representation!r} for {scene}/{index}")
        target = chosen
        if target is None:
            pair = placement_tables.get(kind)
            placement_index = objects[index].get("object index", -1)
            if pair and 0 <= placement_index < len(inventory.get(pair[0], [])):
                placement = inventory[pair[0]][placement_index]
                palette_index = placement.get("type", -1)
                palette = inventory.get(pair[1], [])
                if 0 <= palette_index < len(palette):
                    source_tag = palette[palette_index].get("name", {}).get("tag_index", -1) & 0xFFFF
                    target = models.get(source_tag)
        if target:
            is_vehicle = target["name"].startswith(("vehicles\\", "scenery\\vehicles\\"))
            if is_vehicle and representation == "mesh":
                raise ValueError(f"vehicle actor {objects[index]['name']} needs its Dreamcast card atlas")
            if representation == "card":
                row = cards.get(int(target["tag"]))
                if not row or row.get("skipped"):
                    raise ValueError(f"no baked card for model {target['name']}")


def load_selected_build_profile(assets: Path | None = None) -> dict | None:
    """Read the saved build pin; return None when editor has not made a project."""
    if not PROJECT_FILE.is_file():
        return None
    root = Path(assets or ROOT / "assets_build" / "a10")
    store = ProfileStore(root)
    return store.build_profile()
