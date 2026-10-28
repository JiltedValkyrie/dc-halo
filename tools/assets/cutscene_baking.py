#!/usr/bin/env python3
"""Bake plans for the map editor ('Bake card') and the explicit profile bake.

  python tools/assets/cutscene_baking.py plan --model 208 [--scene x10] [--include-heroes] [--profile working.json]
  python tools/assets/cutscene_baking.py check [--profile frozen.json]     validate + card/budget report of the pin
  python tools/assets/cutscene_baking.py prereq                            what a bake needs, and what is missing

bake_card_plan(model_tag, scene, include_heroes) -> [argv, ...] runs, in order:
  1. static atlas   bake_impostors.py --only-model TAG --preview --json-progress          (only when missing/stale)
  2. cinematics     build_cinematics.py --profile <frozen working profile>               (only when the profile swaps models,
                    because clip graphs follow model overrides; representation-only edits keep the built graphs)
  3. scripted clips bake_scripted_impostors.py --only-model TAG [--scene S] [--include-heroes]   (animated models, per scene)
  4. stage          build_map.py --map a10 --stage-only                                            (copies .pl/impostors.pak/...)
Every command prints one JSON object per line on stdout with --json-progress (stage, model, clip, done, total, status).

Prerequisites are real, not hidden: the retail map (config/config.local HALO_XISO) for the model textures, converted
models.pak/anims.pak/bitmaps.pak, and numpy/Pillow in the Python that runs the bake (the Windows one; MSYS python has neither)."""
from __future__ import annotations

import argparse
from dataclasses import dataclass, field
import importlib.util
import json
import os
from pathlib import Path
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import cutscene_profiles as cp  # noqa: E402

A10 = ROOT / "assets_build" / "a10"


class BakeError(RuntimeError):
    """A bake that cannot run; the message says what to do."""


class Progress:
    """--json-progress output: one JSON object per line on stdout. Human text goes to stderr in that mode."""

    def __init__(self, enabled: bool = False, stream=None, log_stream=None):
        self.enabled = enabled
        self.stream = stream or sys.stdout
        self.log_stream = log_stream or (sys.stderr if enabled else sys.stdout)

    def emit(self, stage: str, model=None, clip=None, done: int = 0, total: int = 0, **extra) -> None:
        if self.enabled:
            print(json.dumps({"stage": stage, "model": model, "clip": clip, "done": done, "total": total, **extra}),
                  file=self.stream, flush=True)

    def log(self, text: str) -> None:
        print(text, file=self.log_stream, flush=True)


def config_value(name: str, root: Path = ROOT) -> str | None:
    if os.environ.get(name):
        return os.environ[name]
    path = root / "config" / "config.local"
    if path.is_file():
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            if "=" in line and not line.lstrip().startswith("#"):
                key, value = line.split("=", 1)
                if key.strip() == name:
                    return value.strip()
    return None


def missing_modules(names=("numpy", "PIL")) -> list[str]:
    return [n for n in names if importlib.util.find_spec(n) is None]


def check_prerequisites(assets: Path = A10, *, static: bool = True, scripted: bool = True, root: Path = ROOT) -> list[str]:
    """Actionable problems (empty list = the bake can run). Never raises."""
    problems = []
    absent = missing_modules()
    if absent:
        problems.append(f"Python {sys.version.split()[0]} at {sys.executable} lacks {', '.join(absent)}: run the bake with the "
                        "Windows Python (python -m pip install numpy pillow), not the MSYS2 one")
    for name in ("models.pak", "anims.pak") if static else ():
        if not (assets / name).is_file():
            problems.append(f"{assets / name} missing: run python tools/assets/build_map.py --map a10 --only models,tags,anims")
    if scripted:
        for rel in ("bitmaps.pak", "campaign/cinematic_anims.pak"):
            if not (assets / rel).is_file():
                problems.append(f"{assets / rel} missing: run python tools/assets/build_map.py --map a10 --only bitmaps,cinematics")
    iso = config_value("HALO_XISO", root)
    if static and not iso:
        problems.append("HALO_XISO is not set in config/config.local: the model textures come from your retail map")
    elif static and not Path(iso).exists():
        problems.append(f"HALO_XISO points at {iso}, which does not exist: mount or fix the path in config/config.local")
    return problems


def freeze_profile(profile: dict, path: Path | None = None) -> Path:
    """Write a working profile to a stand-alone file for build_cinematics --profile (never the project dir)."""
    target = Path(path) if path else Path(tempfile.mkdtemp(prefix="halo-bake-")) / "profile.json"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(json.dumps(cp.upgrade_profile(profile), indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return target


@dataclass
class BakeStep:
    label: str
    stage: str          # static | cinematics | scripted | stage
    argv: list


@dataclass
class BakePlan:
    steps: list = field(default_factory=list)
    notes: list = field(default_factory=list)          # why a step was skipped
    frozen_profile: Path | None = None

    @property
    def argv(self) -> list:
        return [s.argv for s in self.steps]


def _scenes_with_clips(ctx: cp.ProfileContext, model_tag: int) -> list[int]:
    return sorted({r["scene"] for r in ctx.anim_rows if r.get("model") == model_tag and r.get("clips")})


def build_bake_plan(model_tag: int, scene=None, include_heroes: bool = False, *, assets: Path = A10,
                    working_profile: dict | None = None, freeze_path: Path | None = None,
                    rebuild_cinematics: bool | None = None, stage: bool = True, preview: bool = True,
                    force_static: bool = False, python: str | None = None,
                    ctx: cp.ProfileContext | None = None) -> BakePlan:
    """Plan the commands that make `model_tag` a usable card (in `scene`, for cutscene actors). Raises BakeError with a
    human message when it can never be a card (excluded) or the model is unknown."""
    assets = Path(assets)
    ctx = ctx or cp.ProfileContext.from_assets(assets)
    py = python or sys.executable
    tools = HERE
    plan = BakePlan()
    status = ctx.card_status(model_tag, scene)
    name = ctx.model_name(model_tag) or f"tag {model_tag}"
    if model_tag not in ctx.models:
        raise BakeError(f"model tag {model_tag} is not in models.pak; nothing to bake")
    if status.state == cp.EXCLUDED:
        raise BakeError(f"{name} cannot be baked as a card: {status.reason}")

    if status.state == cp.NEEDS_STATIC_BAKE or force_static or status.stale:
        plan.steps.append(BakeStep(f"Bake static card for {name}", "static",
                                   [py, str(tools / "bake_impostors.py"), "--assets", str(assets), "--only-model", str(model_tag),
                                    *(["--preview"] if preview else []), "--json-progress"]))
    else:
        plan.notes.append(f"static card for {name} already baked")

    scenes = [cp.resolve_scene(scene)] if scene is not None else _scenes_with_clips(ctx, model_tag)
    scenes = [s for s in scenes if ctx.clip_need(s, model_tag)]
    swaps_models = bool(working_profile) and any(r.get("model_tag") is not None for r in working_profile.get("actors", []))
    if rebuild_cinematics is None:
        rebuild_cinematics = swaps_models and bool(scenes)
    if rebuild_cinematics:
        if not working_profile:
            raise BakeError("rebuild_cinematics needs the working profile to freeze")
        plan.frozen_profile = freeze_profile(working_profile, freeze_path)
        plan.steps.append(BakeStep("Rebuild cinematics from the working profile", "cinematics",
                                   [py, str(tools / "build_cinematics.py"), "--assets", str(assets),
                                    "--profile", str(plan.frozen_profile)]))
    elif swaps_models:
        plan.notes.append("profile swaps models: pass rebuild_cinematics=True if clip graphs changed")

    hero = cp.is_hero_model(ctx.model_name(model_tag))
    if scenes and hero and not include_heroes:
        plan.notes.append(f"{name} is a hero model: cutscene clip atlases need include_heroes (they stay unbaked)")
    elif scenes:
        plan.steps.append(BakeStep(f"Bake cutscene clips for {name}", "scripted",
                                   [py, str(tools / "bake_scripted_impostors.py"), "--assets", str(assets),
                                    "--only-model", str(model_tag), "--scene", ",".join(cp.SCENES[s] for s in scenes),
                                    *(["--include-heroes"] if include_heroes else []),
                                    *(["--preview"] if preview else []), "--json-progress"]))
    else:
        plan.notes.append(f"{name} has no cutscene clips{'' if scene is None else ' in ' + str(scene)}: the static card is enough")
    if stage and plan.steps:
        plan.steps.append(BakeStep("Stage disc assets", "stage", [py, str(tools / "build_map.py"), "--map", "a10", "--stage-only"]))
    return plan


def bake_card_plan(model_tag: int, scene=None, include_heroes: bool = False, **kwargs) -> list:
    """Ordered argv list (see module docstring). kwargs as build_bake_plan; use that for notes and the frozen profile path."""
    return build_bake_plan(model_tag, scene, include_heroes, **kwargs).argv


def missing_static_cards(profile: dict, ctx: cp.ProfileContext) -> list[int]:
    """Distinct card models of the profile that have no static atlas yet (bakeable ones only)."""
    tags = set()
    for row in profile.get("actors", []):
        if cp.normalize_representation(row.get("representation")) == "card":
            tag = row.get("model_tag")
            if tag is None and ctx.object_models is not None and 0 <= row.get("object_index", -1) < len(ctx.objects):
                tag = ctx.actor_source_model(row["object_index"])
            if tag is not None:
                tags.add(int(tag))
    for row in profile.get("placements", []):
        if cp.normalize_representation(row.get("representation")) == "card" and row.get("model_tag") is not None \
                and row.get("kind") not in cp.NEVER_CARD_KINDS:
            tags.add(int(row["model_tag"]))
    return sorted(t for t in tags if ctx.card_status(t).state == cp.NEEDS_STATIC_BAKE)


# ---------------------------------------------------------------- CLI
def _load_profile(path: Path | None, assets: Path) -> dict:
    if path:
        return cp.upgrade_profile(json.loads(Path(path).read_text(encoding="utf-8")))
    return cp.load_selected_build_profile(assets) or cp.default_profile()


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="cmd", required=True)
    for name in ("plan", "check", "prereq"):
        p = sub.add_parser(name)
        p.add_argument("--assets", type=Path, default=A10)
        p.add_argument("--profile", type=Path)
    sub.choices["plan"].add_argument("--model", type=int, required=True)
    sub.choices["plan"].add_argument("--scene")
    sub.choices["plan"].add_argument("--include-heroes", action="store_true")
    sub.choices["check"].add_argument("--json", action="store_true")
    sub.choices["check"].add_argument("--strict", action="store_true", help="exit 2 when there are warnings")
    args = parser.parse_args(argv)
    if args.cmd == "prereq":
        problems = check_prerequisites(args.assets)
        print("\n".join(problems) if problems else "bake prerequisites ok")
        return 1 if problems else 0
    if args.cmd == "plan":
        profile = _load_profile(args.profile, args.assets) if args.profile else None
        try:
            plan = build_bake_plan(args.model, args.scene, args.include_heroes, assets=args.assets, working_profile=profile)
        except BakeError as error:
            print(f"cannot bake: {error}")
            return 1
        for step in plan.steps:
            print(f"[{step.stage}] {step.label}\n    " + " ".join(f'"{a}"' if " " in a else a for a in step.argv))
        for note in plan.notes:
            print(f"note: {note}")
        return 0
    profile = _load_profile(args.profile, args.assets)
    ctx = cp.ProfileContext.from_assets(args.assets)
    issues = cp.check_profile(profile, ctx)
    if args.json:
        print(json.dumps({"issues": [i.as_dict() for i in issues], "budget": cp.estimate_budget(profile, ctx=ctx)}, indent=1))
    else:
        print(f"profile {profile.get('name') or '(defaults)'} ({profile.get('id') or 'no id'}): "
              f"{len(profile.get('actors', []))} actor and {len(profile.get('placements', []))} placement overrides")
        for issue in issues:
            print(f"  {issue}")
        for entry in cp.estimate_budget(profile, ctx=ctx)["scenes"]:
            if entry["card_bytes"]:
                print(f"  cards {entry['scene']}/{entry['bsp_name']}: {entry['card_bytes'] // 1024} KB of {entry['cap_bytes'] // 1024} KB")
    if any(i.severity == cp.ERROR for i in issues):
        return 1
    return 2 if args.strict and any(i.severity == cp.WARNING for i in issues) else 0


if __name__ == "__main__":
    sys.exit(main())
