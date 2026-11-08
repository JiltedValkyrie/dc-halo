#!/usr/bin/env python3
"""Replace retail model geometry with opt-in ``import/prefer`` actor packages.

Layout maps straight to a retail model path::

  import/prefer/characters/cortana/cortana.dcactor

The package donor must be that exact same retail model.  This keeps the retail
model tag, node tree, markers and animation graph; only its DCMD geometry and
base bitmap are replaced.  A missing prefer directory is deliberately a no-op.

One package may also serve a second retail model of byte-identical rig (PREFER_ALSO): b40 and c40 draw Cortana as
characters\\cortana\\halo_enhanced\\halo_enhanced, the same 41 nodes and 4 markers (and bind pose) as the a10 / d40 characters\\cortana\\cortana,
so the Halo 2 Cortana package (donor characters\\cortana\\cortana) is built onto it with its own bitmap tags and no second file.
"""
from __future__ import annotations

import argparse
import hashlib
import io
import json
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import custom_models as cm  # noqa: E402
import jiggle_weights as jw  # noqa: E402
import body_weights as bw  # noqa: E402
import convert_bitmaps as cbm  # noqa: E402   (encode_hero512 / HERO512_DATA_INDEX: the cutscene-only 512 px entry)

ROOT = Path(__file__).resolve().parents[2]
# (target path, material) whose texture also gets the cutscene-only 512 px entry (src/hero512.h, convert_bitmaps.encode_hero512): Cortana's H2 map, 512 px in her
# package. The rain tile and every other package texture stay as they are.
HERO512_PREFERRED = {("characters\\cortana\\cortana", "cortana")}
HERO512_PREFERRED.add(("characters\\cortana\\halo_enhanced\\halo_enhanced", "cortana"))
# (target path, material) -> the gameplay entry's largest side when it is not custom_models.MAX_SIDE (128). Cortana's body map is 256 px in
# gameplay (her ruling 2026-10-27): VQ ARGB4444 23,894 B instead of 7,510 B (+16,384 B VRAM and disc per map that holds her: a10, b40, c40,
# d40). 256 is src/texcap.h TEXCAP_MAX_SIDE, so no 512 in gameplay; the Performance preset's actor cap (TEXCAP_SIDE) still drops it to 128 at
# upload. Her rain and glint tiles stay at MAX_SIDE. The 512 px cutscene twin (HERO512_PREFERRED) is unchanged.
GAMEPLAY_SIDE_PREFERRED = {("characters\\cortana\\cortana", "cortana"): 256,
                           ("characters\\cortana\\halo_enhanced\\halo_enhanced", "cortana"): 256}


def gameplay_side(path: str, material: str) -> int:
    """The largest side of a package texture's gameplay entry (GAMEPLAY_SIDE_PREFERRED, else custom_models.MAX_SIDE)."""
    return GAMEPLAY_SIDE_PREFERRED.get((path, material), cm.MAX_SIDE)
# the targets whose model carries the chest weights in its vertex pad byte (CHEST MOTION, jiggle_weights.py, src/secondary_motion.h): both retail Cortanas
JIGGLE_PREFERRED = {"characters\\cortana\\cortana", "characters\\cortana\\halo_enhanced\\halo_enhanced"}
# package target path -> further retail models built from the same package. Their node and marker tables must be the donor's byte for byte
# (RIG_SHA1, checked by rig_sha1 on the model being replaced): the package's skin.json names H1 node indices and its mesh stands in that bind pose.
PREFER_ALSO = {"characters\\cortana\\cortana": ("characters\\cortana\\halo_enhanced\\halo_enhanced",)}
# sha1 of the DCMD node table + marker table of the retail model a package is made for (a10 / d40 cortana == b40 / c40 halo_enhanced, checked 2026-10-22)
RIG_SHA1 = {"characters\\cortana\\cortana": "4a3a4d42ebc9a1b81b96bcb7254506efa12d5cd4"}
PREFER = ROOT / "import" / "prefer"
# HARD RULE (her rulings 2026-10-26, docs/plans/SH4DER_CORTANA.md): she always has the cortana2 look from now on, and its package (an
# "alpha" material or a "glint" extra) and the engine code ship in the same image, never one without the other. src/level.c spots
# the old look by "Cortana and additive": without its CORTANA2 code an alpha Cortana loses her code rain and her own glow and is shaded
# like any solid character. So apply() refuses a cortana2 package while level.c lacks the CORTANA2 switch, and, once it has it, refuses
# a Cortana package without the cortana2 look (the old additive one). Not under ROOT (tests move ROOT).
ENGINE_LEVEL_C = Path(__file__).resolve().parents[2] / "src" / "level.c"
CORTANA2_ENGINE = re.compile(r"^\s*#define\s+CORTANA2\s+1\b", re.M)   # the engine switch, on
CORTANA_TARGETS = {"characters\\cortana\\cortana", "characters\\cortana\\halo_enhanced\\halo_enhanced"}
# #106 (her bug 2026-11-07; Gouache yes v2): OpenCE draws b40 / c40 Cortana with halo_enhanced's own green shaders (cortana_he_body / cortana_he_hair:
# dark emerald, amber-edged circuit traces; its light 'he light' (0, 1, 1)). The one package (PREFER_ALSO) made her the a10 blue there. Its maps are
# built green for these targets: material -> (hue shift in degrees, value scale, amber trace edge). The glint stays (already teal). level.c
# cortana_hue turns her halos, inner light and SHADE green with it. VRAM, RAM, disc 0 (same sizes, other pixels).
HE_GREEN = {"characters\\cortana\\halo_enhanced\\halo_enhanced": {"cortana": (-141, 0.42, True), "cortana_rain": (-107, 1.0, False)}}
HE_GREEN_VERSION = 1
HE_AMBER = (0.62, 0.40, 0.10)


def he_green(image, spec):
    """#106: one package map turned to halo_enhanced's green (HE_GREEN): hue shifted, value scaled, the edge of its big dark traces amber."""
    import numpy as np
    from PIL import Image, ImageFilter
    shift, value, edge = spec
    alpha = image.getchannel("A")
    hsv = np.asarray(image.convert("RGB").convert("HSV")).astype(np.int32)
    hsv[..., 0] = (hsv[..., 0] + int(round(shift / 360 * 256))) % 256
    hsv[..., 2] = (hsv[..., 2] * value).astype(np.int32)
    rgb = np.asarray(Image.fromarray(hsv.astype(np.uint8), "HSV").convert("RGB")).astype(np.float32) / 255
    if edge:   # the traces (near black), opened so the static speckle gets none, then a 1 px ring round them, softened
        dark = Image.fromarray(((np.asarray(image.convert("L")) < 40) * 255).astype(np.uint8)).filter(ImageFilter.MinFilter(5)).filter(ImageFilter.MaxFilter(5))
        ring = np.clip(np.asarray(dark.filter(ImageFilter.MaxFilter(3))).astype(np.float32) - np.asarray(dark).astype(np.float32), 0, 255)
        ring = np.asarray(Image.fromarray(ring.astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.7))).astype(np.float32)[..., None] / 255
        rgb = np.clip(rgb * (1 - ring) + np.array(HE_AMBER, np.float32) * ring, 0, 1)
    out = Image.fromarray((rgb * 255).astype(np.uint8), "RGB").convert("RGBA")
    out.putalpha(alpha)
    return out


def is_cortana2_package(pkg: dict) -> bool:
    """A package with the cortana2 look: an alpha material or a glint extra (h2_cortana.package with CORTANA2)."""
    meta = pkg["meta"]
    return (any((spec or {}).get("kind") == "alpha" for spec in (meta.get("materials") or {}).values()) or
            any((spec or {}).get("role") == "glint" for spec in (meta.get("extras") or {}).values()))


def require_cortana2_engine(package: Path, pkg: dict, target: str, level_c: Path | None = None) -> None:
    """The HARD RULE above: the package's look and src/level.c's CORTANA2 switch (CORTANA2_ENGINE) go together, both ways."""
    path = level_c or ENGINE_LEVEL_C
    text = path.read_text(encoding="utf-8", errors="replace") if path.is_file() else ""
    engine = bool(CORTANA2_ENGINE.search(text))
    if is_cortana2_package(pkg) and not engine:
        raise cm.CustomModelError(
            f"{package}: the cortana2 look (alpha material / glint) needs the engine switch '#define CORTANA2 1' in {path}. "
            "The package and the level.c CORTANA2 change ship in the same image (docs/plans/SH4DER_CORTANA.md): land level.c first.")
    if target in CORTANA_TARGETS and engine and not is_cortana2_package(pkg):
        raise cm.CustomModelError(
            f"{package}: level.c draws the cortana2 look, but this Cortana package has the old additive one. She always has the "
            "cortana2 look: rebuild it with tools/assets/h2_cortana.py (CORTANA2 = True).")


def textures_current(bitmap_infos: list, existing: dict, path: str) -> bool:
    """Whether every bitmap an earlier apply made for this target ({clean material: tag}) has the gameplay side gameplay_side wants now.
    The package hash (signature) does not change with GAMEPLAY_SIDE_PREFERRED, so without this a map built before a side change would
    keep its old texture; a False sends the target through the full build, which encodes its bitmaps again under the same tags."""
    by_tag = {b.get("tag"): b for b in bitmap_infos}
    for material, tag in existing.items():
        data = (by_tag.get(tag) or {}).get("data") or []
        if not data or "w" not in data[0] or "side" not in data[0]:
            return False
        if data[0]["side"] != cbm.side_for(data[0]["w"], data[0]["h"], gameplay_side(path, material)):
            return False
    return True


def target_path(package: Path) -> str:
    """``import/prefer/a/b.dcactor`` -> retail tag path ``a\\b``."""
    return "\\".join(package.relative_to(PREFER).with_suffix("").parts)


def targets(package: Path) -> list[str]:
    """The retail model paths a package is built onto: its own path, then PREFER_ALSO's."""
    path = target_path(package)
    return [path, *PREFER_ALSO.get(path, ())]


def rig_sha1(blob: bytes) -> str:
    """sha1 of a DCMD model's node table (parent, bind translation, rotation) and marker table: the rig a package skins onto."""
    parts = cm.donor_parts(blob)
    return hashlib.sha1(parts["nodes"] + parts["markers"]).hexdigest()


def packages() -> list[Path]:
    return sorted(PREFER.rglob("*.dcactor")) if PREFER.is_dir() else []


def signature(package: Path, skin, jiggle: bool = False) -> str:
    """The package bytes, the skinning rule and the chest weights a model was built from: a different one rebuilds the geometry."""
    rule = "explicit:" if skin == "explicit" else "limbs:" if skin else "nearest:"
    return rule + hashlib.sha1(package.read_bytes()).hexdigest()[:12] + (f"+jig{jw.VERSION}+body{bw.VERSION}" if jiggle else "")


def texture_signature(pkg: dict, path: str = "") -> str:
    """sha1 of the package's texture and material files (everything except the OBJ and the skin tables): a changed texture rebuilds the bitmaps
    too. Without it a package whose only change was a texture (the face opacity feather) took the geometry-only path over the OLD bitmaps.
    A HE_GREEN target adds its colour rule (#106), so a change of it rebuilds that target's bitmaps."""
    h = hashlib.sha1()
    for name in sorted(pkg["files"]):
        if name.endswith((".obj", ".json")) and name != "actor.json":
            continue
        h.update(name.encode()); h.update(pkg["files"][name])
    h.update(json.dumps(pkg["meta"].get("materials") or {}, sort_keys=True).encode())
    if path in HE_GREEN:
        h.update(json.dumps([HE_GREEN_VERSION, HE_GREEN[path], HE_AMBER], sort_keys=True).encode())
    return h.hexdigest()[:12]


def skin_rule(pkg: dict, path: str):
    """A package's skin.json (its own bones per vertex, h2_cortana.py) wins; "skin": "nearest" keeps the donor-vertex copy; else the
    LIMB_SKIN row of the target, if any."""
    if "skin.json" in pkg["files"]:
        return "explicit"
    return None if pkg["meta"].get("skin") == "nearest" else cm.LIMB_SKIN.get(path)


def package_tiers(pkg: dict, donor_blob: bytes):
    """actor.json "tiers": {"performance" | "balanced": {"obj": path, "skin": path}} -> build_blob's tiers, or None. Both or neither."""
    spec = pkg["meta"].get("tiers")
    if not spec:
        return None
    if set(spec) != {"performance", "balanced"}:
        raise cm.CustomModelError(f"package tiers must be performance and balanced, not {sorted(spec)}")
    out = {}
    for tier, files in spec.items():
        for key in ("obj", "skin"):
            if files.get(key) not in pkg["files"]:
                raise cm.CustomModelError(f"package tier {tier}: {key} {files.get(key)!r} is not in the package")
        out[tier] = (cm.parse_obj_materials(pkg["files"][files["obj"]].decode("utf-8", "replace")),
                     cm.read_skin(pkg["files"][files["skin"]].decode("utf-8"), donor_blob))
    return out


def package_extras(pkg: dict, bitmap_of: dict) -> list:
    """actor.json "extras": {name: {texture, kind, role}} -> [(bitmap tag, kind, role)]: part-less textures the runtime uses (Cortana's code
    rain tile, role "rain", the default; her glint tile, role "glint": custom_models.EXTRA_ROLES)."""
    return [(bitmap_of[name], (spec or {}).get("kind", "additive"), (spec or {}).get("role", "rain"))
            for name, spec in sorted((pkg["meta"].get("extras") or {}).items())]


def package_hair(pkg: dict, donor_blob: bytes):
    """actor.json "hair": the package's hair loop file (h2_cortana.py hair.json) -> custom_models.hair_section bytes, or None."""
    name = pkg["meta"].get("hair")
    if not name:
        return None
    if name not in pkg["files"]:
        raise cm.CustomModelError(f"package hair {name!r} is not in the package")
    return cm.hair_section(pkg["files"][name].decode("utf-8"), struct.unpack_from("<H", donor_blob, 4)[0])


def build(donor_blob: bytes, pkg: dict, groups: dict, materials: dict, bitmap_of: dict, skin, jiggle: bool = False) -> tuple:
    extras = package_extras(pkg, bitmap_of)
    hair = package_hair(pkg, donor_blob)
    if skin == "explicit":
        rows = cm.read_skin(pkg["files"]["skin.json"].decode("utf-8"), donor_blob)
        tiers = package_tiers(pkg, donor_blob)
        for tier_groups, _rows in (tiers or {}).values():
            missing = sorted(set(tier_groups) - set(bitmap_of))
            if missing:
                raise cm.CustomModelError(f"package tier materials {missing} are not materials of model.obj")
        return cm.build_blob(donor_blob, groups, materials, bitmap_of, skin=rows, tiers=tiers, extras=extras, jiggle=jiggle, body_motion=jiggle, hair=hair)
    return cm.build_blob(donor_blob, groups, materials, bitmap_of, skin, extras=extras, jiggle=jiggle, body_motion=jiggle, hair=hair)


def apply(root: Path) -> dict:
    """Apply every preferred actor package to one built map, safely and repeatably."""
    root = Path(root)
    found = packages()
    if not found:
        return {"models": 0, "note": "no import/prefer packages"}
    model_rows = dict(cm.read_models((root / "models.pak").read_bytes()))
    bitmap_rows = cm.read_bitmaps((root / "bitmaps.pak").read_bytes())
    tagindex = cm.read_tagindex((root / "tagindex.bin").read_bytes())
    infos = json.loads((root / "models.json").read_text(encoding="utf-8"))
    bitmap_infos = json.loads((root / "bitmaps.json").read_text(encoding="utf-8"))
    by_name = {row["name"]: row["tag"] for row in infos if "error" not in row}
    info_by_tag = {row["tag"]: row for row in infos if "error" not in row}
    updated = []
    for package, path in [(package, path) for package in found for path in targets(package)]:
        tag = by_name.get(path)
        if tag is None or tag not in model_rows:
            continue  # A map need not contain every preferred retail model.
        own = target_path(package)
        if path != own and rig_sha1(model_rows[tag]) != RIG_SHA1[own]:
            raise cm.CustomModelError(f"{root.name}: {path!r} has not the rig of {own!r}; its package cannot skin onto it")
        previous = info_by_tag[tag].get("preferred")
        here = str(package.relative_to(ROOT))
        if previous:
            if previous != here:
                raise cm.CustomModelError(f"{root.name}: {path!r} already has preferred mesh {previous}; rebuild models first")
            existing = {name.rsplit("\\", 1)[1]: i for i, (_cls, name, _used) in enumerate(tagindex) if name.startswith("preferred\\" + path + "\\")}
            if existing and textures_current(bitmap_infos, existing, path):   # else (a gameplay side changed): the full build below
                pkg = cm.read_package(package)
                require_cortana2_engine(package, pkg, path)   # HARD RULE: her look and the engine code ship together
                skin = skin_rule(pkg, path)
                if info_by_tag[tag].get("preferred_skin") == signature(package, skin, path in JIGGLE_PREFERRED) and info_by_tag[tag].get("preferred_tex") == texture_signature(pkg, path):
                    updated.append(path)
                    continue
                # the skinning rule changed since this model was built: build the geometry again over the same bitmaps
                groups = cm.parse_obj_materials(pkg["obj"])
                materials = {name: (pkg["meta"].get("materials") or {}).get(name) or {} for name in groups}
                textured = {**materials, **(pkg["meta"].get("extras") or {})}   # the extras have bitmaps too
                bitmap_of = {material: existing[cm.clean(material)] for material in textured if cm.clean(material) in existing}
                if len(bitmap_of) == len(textured) and info_by_tag[tag].get("preferred_tex") == texture_signature(pkg, path):   # a changed texture takes the full build below
                    blob, stats = build(model_rows[tag], pkg, groups, materials, bitmap_of, skin, path in JIGGLE_PREFERRED)
                    model_rows[tag] = blob
                    for i, row in enumerate(infos):
                        if row.get("tag") == tag:
                            infos[i] = dict(stats, tag=tag, name=path, shaders=[], preferred=here, preferred_skin=signature(package, skin, path in JIGGLE_PREFERRED), preferred_tex=texture_signature(pkg, path))
                            break
                    updated.append(path)
                    continue
            # custom_models.apply drops every bitmap and tagindex row from its first custom tag up, so when it runs again after an earlier
            # apply the model still names a preferred bitmap that is gone (the actor drew with no texture and, additive, vanished). The
            # model keeps its node tree and markers, so it is its own donor: build it again with fresh bitmaps.
        pkg = cm.read_package(package)
        require_cortana2_engine(package, pkg, path)   # HARD RULE: her look and the engine code ship together
        donor = pkg["meta"].get("donor")
        if donor != own:
            raise cm.CustomModelError(f"{package}: donor {donor!r} must equal replacement target {own!r}")
        groups = cm.parse_obj_materials(pkg["obj"])
        materials = {name: (pkg["meta"].get("materials") or {}).get(name) or {} for name in groups}
        if not materials:
            raise cm.CustomModelError(f"{package}: no materials")
        bitmap_of, entries = {}, []
        prefix = f"preferred\\{path}\\"
        extras = pkg["meta"].get("extras") or {}
        textured = {**materials, **{name: dict(spec or {}) for name, spec in extras.items()}}   # materials with triangles, then the extras
        wanted = {f"{prefix}{cm.clean(material)}" for material in textured}
        # bitmaps an earlier package made for this target under material names this one does not have: their tags go to the new
        # materials, the rest become unused rows, so swapping the package leaves no orphan texture behind
        stale = [i for i, (_c, n, _u) in enumerate(tagindex) if n.startswith(prefix) and n not in wanted]
        for i in stale:
            bitmap_rows = [r for r in bitmap_rows if r[0] != i]
            bitmap_infos = [b for b in bitmap_infos if b.get("tag") != i]
            tagindex[i] = (b"\0\0\0\0", "custom\\unused", 0)
        for material in sorted(textured):
            spec = textured[material]
            texture = spec.get("texture")
            if texture and texture not in pkg["files"]:
                raise cm.CustomModelError(f"{package}: missing texture {texture!r}")
            from PIL import Image
            image = Image.open(io.BytesIO(pkg["files"][texture])).convert("RGBA") if texture else cm.flat_image()
            if texture and material in HE_GREEN.get(path, {}):   # #106 b40 / c40: halo_enhanced's green
                image = he_green(image, HE_GREEN[path][material])
            name = f"{prefix}{cm.clean(material)}"
            old = [i for i, (_c, n, _u) in enumerate(tagindex) if n == name]
            if old:   # an earlier build of this map (the retail models were converted again, custom_models did not run): keep its tag
                bitmap_tag = old[0]
                bitmap_rows = [r for r in bitmap_rows if r[0] != bitmap_tag]
                bitmap_infos = [b for b in bitmap_infos if b.get("tag") != bitmap_tag]
            elif stale:
                bitmap_tag = stale.pop(0)
                tagindex[bitmap_tag] = (b"mtib", name, 1)
            else:
                bitmap_tag = len(tagindex)
                tagindex.append((b"mtib", name, 1))
            encoded = cm.encode_image(image, gameplay_side(path, material))
            hero = cbm.encode_hero512(image) if (path, material) in HERO512_PREFERRED else None
            bitmap_of[material] = bitmap_tag
            entries.append((bitmap_tag, material, encoded, hero))
        skin = skin_rule(pkg, path)
        blob, stats = build(model_rows[tag], pkg, groups, materials, bitmap_of, skin, path in JIGGLE_PREFERRED)
        model_rows[tag] = blob
        for bitmap_tag, material, encoded, hero in entries:
            bitmap_rows.append((bitmap_tag, 0, encoded["ow"], encoded["oh"], encoded["side"], encoded["fmt"], encoded["flags"],
                                encoded["mips"], encoded["blob"]))
            if hero:   # the cutscene-only 512 px map, a second entry of the same bitmap tag
                bitmap_rows.append((bitmap_tag, cbm.HERO512_DATA_INDEX, hero["ow"], hero["oh"], hero["side"], hero["fmt"], hero["flags"],
                                    hero["mips"], hero["blob"]))
            bitmap_infos.append({"tag": bitmap_tag, "name": f"preferred\\{path}\\{cm.clean(material)}", "type": "2d textures",
                                 "usage": "default", "sequences": [], "preferred": True,
                                 "data": [{"w": encoded["ow"], "h": encoded["oh"], "format": "a8r8g8b8", "side": encoded["side"],
                                           "fmt": encoded["fmt"], "flags": encoded["flags"], "mips": encoded["mips"],
                                           "bytes": len(encoded["blob"]), "cat": "default"}],
                                 **({"hero512": {"data index": cbm.HERO512_DATA_INDEX, "side": hero["side"], "bytes": len(hero["blob"])}} if hero else {})})
        for i, row in enumerate(infos):
            if row.get("tag") == tag:
                infos[i] = dict(stats, tag=tag, name=path, shaders=[], preferred=here, preferred_skin=signature(package, skin, path in JIGGLE_PREFERRED), preferred_tex=texture_signature(pkg, path))
                break
        updated.append(path)
    (root / "models.pak").write_bytes(cm.write_models(sorted(model_rows.items())))
    (root / "bitmaps.pak").write_bytes(cm.write_bitmaps(bitmap_rows))
    (root / "tagindex.bin").write_bytes(cm.write_tagindex(tagindex))
    (root / "models.json").write_text(json.dumps(infos, indent=1), encoding="utf-8")
    (root / "bitmaps.json").write_text(json.dumps(bitmap_infos, indent=1), encoding="utf-8")
    return {"models": len(updated), "paths": updated,
            "note": "no preferred targets in this map" if not updated else ""}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--map", default="a10")
    ns = ap.parse_args(argv)
    report = apply(ROOT / "assets_build" / ns.map)
    if report["models"]:
        print(f"preferred-models: {report['models']} replaced in {ns.map}: " + ", ".join(report["paths"]))
    else:
        print("preferred-models: " + report["note"])


if __name__ == "__main__":
    main()
