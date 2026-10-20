"""Export and import actors (dce-map-editor File > Export actor / Import actor). No Qt in here.

An actor package (`.dcactor`, a zip: actor.json, model.obj, model.mtl, textures/*.png) carries a model plus the settings one
instance of it had. Exporting reads the model from the build the editor shows (so it works on retail and on imported models
alike, and needs no retail map). Importing adds it to the project's actor LIBRARY (tools/assets/custom_models.py), appends it to
the built model / texture / rig / name files and reloads the catalog: from then on it is a model like any other, listed in every
map's and scene's model-swap list, in every saved version. The settings travel with the package but are applied only to the
instances the user chooses (a spawn, a cutscene actor): the library stays instance free.

Rig: a new mesh is skinned by copying bone weights from the nearest vertex of a RIG DONOR (a retail character model such as
the grunt), which also lends its nodes, markers and animation graph. Export a model, edit it in Blender keeping its pose and
scale, import it again: it walks and idles like the model it came from.
"""
from __future__ import annotations

import io
import json
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

from . import ensure_asset_tools

ensure_asset_tools()
import custom_models as custom  # noqa: E402
import cutscene_profiles as cp  # noqa: E402


@dataclass
class ImportResult:
    record: dict
    settings: dict = field(default_factory=dict)
    applied: list = field(default_factory=list)      # OpResult summaries of what was applied to the chosen instances


def donor_choices(catalog) -> list:
    """[(tag, name)] retail models a new mesh can borrow a rig from: those with a rig record in anims.pak (characters)."""
    first = _first_custom(catalog)
    anims = catalog.anims if catalog.paths.file("anims.pak").exists() else {}
    out = []
    for tag, info in catalog.models.items():
        rig = anims.get(tag)
        if tag < first and rig and rig[:4] == b"DCAR":
            out.append((tag, info.name))
    return sorted(out, key=lambda r: (r[1].lower(), r[0]))


def _first_custom(catalog) -> int:
    library = custom.Library()
    return library.data["first_tag"] if library.exists() and library.data["first_tag"] else 1 << 30


def is_imported(catalog, tag: int) -> bool:
    return int(tag) >= _first_custom(catalog)


def settings_of(state, key: str) -> dict:
    """What one instance had: representation, draw distance, variant, character LOD (None / absent = Default)."""
    row = state._row(key) or {}
    out = {}
    if row.get("representation"):
        out["representation"] = row["representation"]
    if row.get("cull_distance") is not None:
        out["cull_distance"] = row["cull_distance"]
    if row.get("variant") is not None:
        out["variant"] = row["variant"]
    if row.get("lod") in ("high", "low"):
        out["lod"] = row["lod"]
    return out


def export_package(catalog, tag: int, dest: Path, settings: dict | None = None, name: str | None = None) -> Path:
    """Write the model `tag` of the shown build as an actor package. The mesh is the near LOD at rest pose (bind pose), in the
    model's own space and scale: keep both when editing it."""
    from PIL import Image
    d = catalog.model(int(tag), 0, 0, False, False)
    model_name = catalog.model_name(int(tag))
    library = custom.Library()
    donor = None
    if library.exists() and library.donor_of(int(tag)) is not None:
        donor = catalog.model_name(library.donor_of(int(tag)))
    elif catalog.paths.file("anims.pak").exists():
        rig = catalog.anims.get(int(tag))
        donor = model_name if rig and rig[:4] == b"DCAR" else None
    lines = ["# dce-map-editor actor export: bind pose, model space. Keep the pose and scale; the importer skins from the donor rig.",
             "mtllib model.mtl"]
    lines += [f"v {x:.6f} {y:.6f} {z:.6f}" for x, y, z in d.positions]
    lines += [f"vt {u:.6f} {1.0 - v:.6f}" for u, v in d.uvs]
    lines += [f"vn {x:.5f} {y:.5f} {z:.5f}" for x, y, z in d.normals]
    materials, textures, mtl = {}, {}, []
    kind_names = {v: k for k, v in custom.KINDS.items()}
    for batch in d.batches:
        mat = d.materials[batch.material]
        key = f"mat{batch.material}"
        if key not in materials:
            rel = None
            img = catalog.texture(mat.bitmap, 0, "auto") if mat.bitmap is not None else None
            if img is not None:
                buf = io.BytesIO()
                Image.fromarray(np.asarray(img, np.uint8), "RGBA").save(buf, "PNG")
                rel = f"textures/{key}.png"
                textures[rel] = buf.getvalue()
            materials[key] = {"texture": rel, "kind": kind_names.get(mat.kind, "opaque"), "two_sided": bool(mat.two_sided)}
            mtl.append(f"newmtl {key}\nKd 0.8 0.8 0.8\n" + (f"map_Kd {rel}\n" if rel else "") + "\n")
        tris = np.asarray(d.indices[batch.index_start:batch.index_start + batch.index_count], np.int64).reshape(-1, 3) + 1
        lines += [f"o {key}", f"usemtl {key}"]
        lines += [f"f {a}/{a}/{a} {b}/{b}/{b} {c}/{c}/{c}" for a, b, c in tris]
    short = model_name.split("\\")[-1] or f"model_{tag}"
    meta = {"name": custom.clean(name or short), "donor": donor, "materials": materials, "settings": settings or {},
            "origin": f"{model_name} (tag {tag})"}
    textures["model.mtl"] = "".join(mtl).encode("utf-8")     # Blender reads the textures through it; the importer ignores it
    return custom.write_package(Path(dest), meta, "\n".join(lines) + "\n", textures)


def peek(path: Path) -> dict:
    """The package's actor.json (validated), for the import dialog."""
    return custom.read_package(Path(path))["meta"]


def import_package(catalog, path: Path, name: str | None = None, donor_tag: int | None = None) -> dict:
    """Library + built files, then the caller reloads the catalog. Raises custom.CustomModelError with a fixable message."""
    from .paths import rebuild_unavailable
    reason = rebuild_unavailable(catalog.paths)
    if reason:
        raise custom.CustomModelError(reason)
    root = Path(catalog.paths.assets)
    library = custom.Library()
    record = custom.import_package(Path(path), library, root, name=name, donor=donor_tag)
    catalog.release_files()               # the pak files are memory mapped; Windows will not overwrite a mapped file
    try:
        custom.apply(root, library)
    except Exception:
        library.remove(record["id"])      # a package that cannot be built leaves nothing behind (its tags stay burnt)
        custom.apply(root, library)
        raise
    return record


def apply_to(state, keys: list, record: dict) -> list:
    """Use the imported model on the chosen instances (cutscene actors, AI spawns) and give them the package's settings.
    Returns OpResult summaries. Every call is an undoable profile edit; the library itself is untouched."""
    summaries = []
    tag = record["tag"]
    swapped = state.set_model(keys, tag)
    summaries.append(swapped.summary())
    changed = list(swapped.changed)
    settings = record.get("settings") or {}
    plain = [k for k in changed if not k.startswith("gp:")]
    if plain and settings.get("representation") in ("mesh", "card"):
        summaries.append(state.set_representation(plain, settings["representation"]).summary())
    cutscene = [k for k in changed if k.startswith("cs:")]
    if cutscene and settings.get("variant") is not None:
        summaries.append(state.set_variant(cutscene, settings["variant"]).summary())
    if changed and settings.get("lod") in ("high", "low"):    # cutscene actors and AI spawns alike
        summaries.append(state.set_lod(changed, settings["lod"]).summary())
    return summaries
