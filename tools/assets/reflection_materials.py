#!/usr/bin/env python3
"""Per material reflection opt-out (a Dreamcast performance choice made in the map editor, docs/ASSETS.md "Per material reflections").

File: <project dir>/reflection_materials.json, project dir = assets_editable/dce-map-editor (a10) or .../maps/<map> (same rule as
tools/mapeditor/paths.py Paths.profiles).
  {"version": 1, "models": {"<model tag path>": {"<shader tag path>": false}}, "bsp": {"<bsp short>": {"<material key>": false}}}
Keys: model = model tag path, then the shader tag path; bsp = bsp short (a30_a), then "<material index>:<shader tag path>".
Only explicit entries exist: false = never reflect, true = default (only meaningful where the built-in rule qualifies), absent = default.
A true entry never adds reflection to a material the converters do not qualify.
Build side: convert_models.py / convert_bsp.py ask enabled() and, at convert time, record every qualifying material (before the opt-out)
in assets_build/<map>/reflection_catalog.json = {"models": {path: [shader paths]}, "bsp": {short: [{"key", "label"}]}}.
Shared rule (all maps): <root>/assets_editable/dce-map-editor/reflection_all_maps.json = {"version": 1, "names": {name_key: bool}}, keyed by the
material's file name (name_key). Precedence: per-map entry > shared rule > built-in default; a true never creates reflection."""
import json
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_MAP = "a10"
FILE = "reflection_materials.json"
CATALOG = "reflection_catalog.json"
SCOPES = ("model", "bsp")
_SECTION = {"model": "models", "bsp": "bsp"}
GLOBAL_FILE = "reflection_all_maps.json"
IGNORE = False   # --no-reflection-file: the converters skip the per-map and the shared file
_MATERIAL_N = re.compile(r"\s*\(material \d+\)\s*$")


def _root(root):
    return Path(root) if root is not None else ROOT


SHIPPED = ROOT / "tools" / "mapeditor" / "recommended" / "reflection"   # Recommended Settings: her choices, used where the editor folder has no file yet


def _read_file(path, shipped, root):
    """The file's text; the shipped Recommended Settings file when this clone's editor folder has none (only for the repo's own root). OSError if neither."""
    try:
        return Path(path).read_text(encoding="utf-8")
    except OSError:
        if _root(root).resolve() != ROOT.resolve():
            raise
        return (SHIPPED / shipped).read_text(encoding="utf-8")


def project_dir(map_id, root=None):
    base = _root(root) / "assets_editable" / "dce-map-editor"
    return base if map_id == DEFAULT_MAP else base / "maps" / map_id


def file_path(map_id, root=None):
    return project_dir(map_id, root) / FILE


def catalog_path(map_id, root=None):
    return _root(root) / "assets_build" / map_id / CATALOG


def name_key(text):
    """The material's file name: after the last slash, lowercase, a trailing "(material N)" dropped.
    Accepts a shader tag path, a bsp key "<idx>:<shader path>" or a row label."""
    text = str(text)
    m = re.match(r"\d+:(.*)$", text, re.S)
    if m:
        text = m.group(1)
    text = text.replace("/", "\\").rsplit("\\", 1)[-1].lower()
    return _MATERIAL_N.sub("", text).strip()


def global_file_path(root=None):
    return _root(root) / "assets_editable" / "dce-map-editor" / GLOBAL_FILE


def load_global(root=None):
    """{name_key: bool}; {} when the file is missing or unreadable, non-bool values dropped."""
    try:
        raw = json.loads(_read_file(global_file_path(root), "all_maps.json", root))
    except (OSError, ValueError):
        return {}
    names = raw.get("names") if isinstance(raw, dict) else None
    return {k: v for k, v in names.items() if isinstance(v, bool)} if isinstance(names, dict) else {}


def global_override(name, root=None):
    return load_global(root).get(name)


def set_global(name, value, root=None):
    """value True | False sets, None removes the shared rule for that name."""
    if not str(name).strip():
        raise ValueError("a shared reflection rule needs a material name")
    names = load_global(root)
    if value is None:
        names.pop(name, None)
    else:
        names[name] = bool(value)
    _write_text(global_file_path(root), json.dumps({"version": 1, "names": names}, indent=1, sort_keys=True, ensure_ascii=False) + "\n")


def _skeleton():
    return {"version": 1, "models": {}, "bsp": {}}


def _check(scope):
    if scope not in SCOPES:
        raise ValueError(f"reflection scope {scope!r}")


def load(map_id, root=None):
    """The file's data; the empty skeleton when it is missing or unreadable."""
    data = _skeleton()
    try:
        raw = json.loads(_read_file(file_path(map_id, root), f"{map_id}.json", root))
    except (OSError, ValueError):
        return data
    if isinstance(raw, dict):
        for sec in ("models", "bsp"):
            if isinstance(raw.get(sec), dict):
                data[sec] = {k: {s: v for s, v in d.items() if isinstance(v, bool)} for k, d in raw[sec].items() if isinstance(d, dict)}
    return data


def _write_text(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".tmp")
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    os.replace(tmp, path)


def save(map_id, data, root=None):
    _write_text(file_path(map_id, root), json.dumps(data, indent=1, sort_keys=True, ensure_ascii=False) + "\n")


def shader_override(map_id, scope, scope_key, shader_key, root=None):
    """True / False when the file says so, else None."""
    _check(scope)
    return load(map_id, root)[_SECTION[scope]].get(scope_key, {}).get(shader_key)


def set_shader(map_id, scope, scope_key, shader_key, value, root=None):
    """value True | False sets, None removes the entry (empty items are pruned)."""
    _check(scope)
    data = load(map_id, root)
    items = data[_SECTION[scope]]
    if value is None:
        items.get(scope_key, {}).pop(shader_key, None)
        if not items.get(scope_key, True):
            del items[scope_key]
    else:
        items.setdefault(scope_key, {})[shader_key] = bool(value)
    save(map_id, data, root)


def source(map_id, scope, scope_key, shader_key, root=None):
    """Which rule decides: 'map' (per-map entry), 'all_maps' (shared rule for the name), 'default'."""
    if shader_override(map_id, scope, scope_key, shader_key, root) is not None:
        return "map"
    return "all_maps" if global_override(name_key(shader_key), root) is not None else "default"


def enabled(map_id, scope, scope_key, shader_key, default, root=None):
    v = shader_override(map_id, scope, scope_key, shader_key, root)
    if v is None:
        v = global_override(name_key(shader_key), root)
    return bool(default) if v is None else v


def apply_command(map_id, scope, scope_key):
    """argv rebuilding one item (run from the project root). scope_key: model tag INDEX (int or digits) or bsp short."""
    _check(scope)
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import import_3d as i3
    if scope == "bsp":
        return i3.apply_command(map_id, "bsp", scope_key)
    return i3.apply_command(map_id, "model", None, int(scope_key))


def _sidecar(map_id, root):
    try:
        cat = json.loads(catalog_path(map_id, root).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}
    return cat if isinstance(cat, dict) else {}


def affected_items(name, root=None, maps=None):
    """Items of every map whose sidecar lists a shader with name_key == name:
    [dict(map, scope 'model'|'bsp', key = model tag path / bsp short, shader_key)]. Sidecars only."""
    if maps is None:
        build = _root(root) / "assets_build"
        maps = sorted(d.name for d in build.iterdir() if (d / "models.pak").is_file()) if build.is_dir() else []
    out = []
    for m in maps:
        cat = _sidecar(m, root)
        for path, shaders in sorted((cat.get("models") or {}).items()):
            for sk in shaders:
                if name_key(sk) == name:
                    out.append(dict(map=m, scope="model", key=path, shader_key=sk))
        for short, rows in sorted((cat.get("bsp") or {}).items()):
            for r in rows:
                if name_key(r["key"]) == name:
                    out.append(dict(map=m, scope="bsp", key=short, shader_key=r["key"]))
    return out


def apply_commands(items, root=None):
    """(argv list, skipped reasons) for affected_items rows: one argv per distinct (map, scope, key), identical argv dropped.
    A model's tag index comes from assets_build/<map>/models.json; unresolved models are skipped with a reason."""
    cmds, skipped, seen, index = [], [], set(), {}
    for it in items:
        ident = (it["map"], it["scope"], it["key"])
        if ident in seen:
            continue
        seen.add(ident)
        if it["scope"] == "bsp":
            argv = apply_command(it["map"], "bsp", it["key"])
        else:
            if it["map"] not in index:
                try:
                    rows = json.loads((_root(root) / "assets_build" / it["map"] / "models.json").read_text(encoding="utf-8"))
                    index[it["map"]] = {r["name"]: r["tag"] for r in rows}
                except (OSError, ValueError, KeyError, TypeError):
                    index[it["map"]] = None
            tag = (index[it["map"]] or {}).get(it["key"])
            if tag is None:
                why = "no models.json" if index[it["map"]] is None else "model not in models.json"
                skipped.append(f"{it['map']}: {it['key']} ({why})")
                continue
            argv = apply_command(it["map"], "model", tag)
        if argv not in cmds:
            cmds.append(argv)
    return cmds, skipped


# ---- converter side ----

class Session:
    """One converter run: the opt-out lookups for a map and the catalog of qualifying materials."""

    def __init__(self, map_id, root=None, use_file=True):
        self.map_id, self.root = map_id, root
        use = use_file and not IGNORE
        self.data = load(map_id, root) if use else _skeleton()
        self.names = load_global(root) if use else {}
        self.models, self.bsp = {}, {}

    def model_on(self, model_path, shader_path):
        v = self.data["models"].get(model_path, {}).get(shader_path)
        return (self.names.get(name_key(shader_path)) if v is None else v) is not False

    def bsp_on(self, short, key):
        v = self.data["bsp"].get(short, {}).get(key)
        return (self.names.get(name_key(key)) if v is None else v) is not False

    def note_model(self, model_path, shader_path):
        lst = self.models.setdefault(model_path, [])
        if shader_path not in lst:
            lst.append(shader_path)

    def note_bsp(self, short, key, label):
        lst = self.bsp.setdefault(short, [])
        if all(e["key"] != key for e in lst):
            lst.append({"key": key, "label": label})

    def write_catalog(self, models_seen=(), bsp_seen=()):
        """Merge this run into the sidecar per item (an item seen but with no qualifying material is removed); only writes on change."""
        path = catalog_path(self.map_id, self.root)
        try:
            cat = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            cat = {}
        before = json.dumps(cat, sort_keys=True)
        cat.setdefault("models", {})
        cat.setdefault("bsp", {})
        for name in models_seen:
            if self.models.get(name):
                cat["models"][name] = self.models[name]
            else:
                cat["models"].pop(name, None)
        for short in bsp_seen:
            if self.bsp.get(short):
                cat["bsp"][short] = self.bsp[short]
            else:
                cat["bsp"].pop(short, None)
        if json.dumps(cat, sort_keys=True) != before:
            _write_text(path, json.dumps(cat, indent=1, sort_keys=True) + "\n")
