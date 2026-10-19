"""EditorState: everything the map editor decides, with no Qt in it (unit-testable headless).

  scene / tick        a level BSP ('level:a10b') or a cutscene ('cutscene:x10') at a tick (30 Hz)
  selection           ordered set of entity keys ('cs:x10:250', 'pl:scenery:12'; see tools/assets/cutscene_profiles.py)
  profile             the working copy (schema 3: actors + placements overrides), autosaved through ProfileStore
  group operations    convert to Card / Model / Default, model swap and variant for any selection; one undo step each,
                      repeated edits of one field coalesce (a spin box dragged through 20 values is one step)
  shared_fields()     exactly which Details controls are visible for the selection, their value or MIXED, and why
                      anything is disabled; selections that mix cutscene actors and level placements hide the
                      source-specific controls (model swap, variant); model swap and variant also hide unless every
                      selected actor shares one model
  card requirements   which selected models need a bake (Catalog/ProfileContext card_status), bake plans (bake.py)
  versions            save as / load / defaults / pin with the semantics of docs/CUTSCENE_EDITOR.md; dirty = working
                      differs from the pinned build version; modified = working differs from its loaded version

Representation vocabulary (docs/DCE_MAP_EDITOR.md): Default (profile row absent, port policy decides), Model (profile 'mesh'),
Card (profile 'card'). Never a 4th state.
Character LOD (set_lod): Auto (no 'lod' key), High ('high'), Low ('low') on cutscene actors, AI spawns and character placements.

Runtime policy these overrides feed (tools/assets/cutscene_baking.py, src/impostor.c, src/level.c): Default is the model
for every kind, vehicles included (OpenCE; Halo-64 draws vehicles as models too); a Card request that cannot be satisfied
degrades to the model at runtime instead of aborting.
"""
from __future__ import annotations

import copy
import json
import time
from dataclasses import dataclass, field, replace
from pathlib import Path

from . import ensure_asset_tools

ensure_asset_tools()
import cutscene_profiles as cp  # noqa: E402

from .catalog import context_entities  # noqa: E402
from .gameplay import LAYERS, LAYER_TITLE, pickup_kind  # noqa: E402

REP_LABEL = {None: "Default", "mesh": "Model", "card": "Card"}
REP_IDS = {"default": None, "model": "mesh", "card": "card"}
LOD_LABEL = {None: "Auto", "high": "High", "low": "Low"}
LOD_IDS = {"auto": None, "high": "high", "low": "low"}
STATE_TEXT = {cp.READY: "Ready", cp.NEEDS_STATIC_BAKE: "Needs card bake", cp.NEEDS_SCRIPTED_BAKE: "Needs clip bake",
              cp.EXCLUDED: "Cannot be a card", cp.HERO_UNBAKED: "Hero clips not baked"}
BAKEABLE_STATES = (cp.NEEDS_STATIC_BAKE, cp.NEEDS_SCRIPTED_BAKE, cp.HERO_UNBAKED)
TICKS_PER_SECOND = 30
UNDO_LIMIT = 300
COALESCE_SECONDS = 1.5
KIND_ORDER = ("scenery", "biped", "vehicle", "equipment", "weapon", "machine", "control", "light_fixture")


class _Mixed:
    """Value of a field whose selected items disagree."""

    def __repr__(self):
        return "MIXED"


MIXED = _Mixed()


class _Keep:
    """Sentinel: leave this field as the row holds it."""

    def __repr__(self):
        return "KEEP"


KEEP = _Keep()
# The port's default reach (src/level.c MODEL_FAR / CARD_FAR); a placement with a cull_distance replaces it (placement_reach).
DEFAULT_REACH_MODEL = 15.0
DEFAULT_REACH_CARD = 88.0
ALWAYS_DRAWN_MODELS = ("scenery\\halo\\halo",)   # src/level.c model_t.distant: never distance-culled


def short_name(name: str) -> str:
    return str(name).split("\\")[-1] if name else ""


def _row_lod(row) -> "str | None":
    """A profile row's character LOD (None = Auto); a value the validator would reject reads as Auto."""
    try:
        return cp.normalize_lod((row or {}).get("lod"))
    except (TypeError, ValueError):
        return None


def is_character_model(name) -> bool:
    """Models under characters\\ : the ones the runtime character LOD rule applies to (src/level.c model_t.character)."""
    return str(name or "").startswith("characters\\")


# ------------------------------------------------------------------------------------------------------ data classes
@dataclass(frozen=True)
class SceneRef:
    id: str                 # 'level:a10a' | 'cutscene:x10'
    kind: str               # 'level' | 'cutscene'
    name: str               # 'a10a' | 'x10'
    title: str              # 'Level: a10a' | 'Cutscene: x10'
    bsp: "int | None" = None


@dataclass
class OpResult:
    label: str
    changed: list = field(default_factory=list)
    skipped: list = field(default_factory=list)      # [(key, reason)]

    def summary(self) -> str:
        text = f"{self.label}: {len(self.changed)} changed"
        if self.skipped:
            reasons = sorted({r for _, r in self.skipped})
            text += f", {len(self.skipped)} skipped ({'; '.join(reasons[:2])}{'...' if len(reasons) > 2 else ''})"
        return text


@dataclass
class CardRequirement:
    """One distinct model (in one cutscene scene, or level-wide) among the selected items and what its card needs."""
    model_tag: int
    model_name: str
    scene: "str | None"
    status: object                   # cutscene_profiles.CardStatus
    keys: list
    vehicle: bool = False

    @property
    def state(self) -> str:
        return self.status.state

    @property
    def ready(self) -> bool:
        return self.status.state == cp.READY

    @property
    def stale(self) -> bool:
        return bool(getattr(self.status, "stale", False))

    @property
    def excluded(self) -> bool:
        return self.status.state == cp.EXCLUDED

    @property
    def can_bake(self) -> bool:
        return self.status.state in BAKEABLE_STATES or (self.ready and self.stale)

    @property
    def bytes(self) -> int:
        return int(getattr(self.status, "bytes", 0))

    @property
    def title(self) -> str:
        return short_name(self.model_name) or f"tag {self.model_tag}"

    @property
    def state_text(self) -> str:
        if self.ready and self.stale:
            return "Ready (older model)"
        return STATE_TEXT.get(self.state, self.state)

    @property
    def reason(self) -> str:
        return self.status.reason

    @property
    def bake_label(self) -> str:
        if self.state == cp.NEEDS_STATIC_BAKE:
            return "Bake card"
        if self.state == cp.NEEDS_SCRIPTED_BAKE:
            return "Bake clips"
        if self.state == cp.HERO_UNBAKED:
            return "Bake hero clips"
        if self.ready and self.stale:
            return "Rebake card"
        return "Bake card"

    @property
    def disabled_reason(self) -> str:
        return self.status.reason if self.excluded else ""

    @property
    def include_heroes(self) -> bool:
        return self.state == cp.HERO_UNBAKED

    @property
    def clips_text(self) -> str:
        need = getattr(self.status, "clips_need", 0)
        return f"{getattr(self.status, 'clips_have', 0)}/{need} clips" if need else ""


@dataclass
class ConvertPlan:
    """What Convert to Card would do with a selection, before anything is written."""
    keys: list                       # every key that changes
    requirements: list               # CardRequirement not READY and bakeable
    excluded: list                   # CardRequirement that can never be a card
    ready_keys: list                 # keys whose model has a usable card

    @property
    def needs_bake(self) -> bool:
        return bool(self.requirements)

    @property
    def unresolved_keys(self) -> list:
        bad = {k for r in (*self.requirements, *self.excluded) for k in r.keys}
        return [k for k in self.keys if k in bad]


@dataclass
class Field:
    visible: bool = False
    enabled: bool = True
    value: object = None
    reason: str = ""
    choices: tuple = ()              # ((value, label, enabled, reason), ...)


@dataclass
class SharedFields:
    count: int
    header: str
    sources: tuple                   # subset of ('cutscene', 'placement')
    mixed_sources: bool
    info: list                       # [(label, value or MIXED)] read-only rows
    extras: list                     # source-specific read-only rows (hidden for mixed sources)
    representation: Field
    shown_as: object                 # 'model' | 'card' | MIXED (what the port draws)
    model: Field                     # model swap (cutscene actors that share one model)
    variant: Field
    cards: list                      # [CardRequirement]
    bake_all: Field
    notes: list
    cull: Field = field(default_factory=lambda: Field(False))      # placements: draw distance override (wu, None = Default, MIXED)
    enabled: Field = field(default_factory=lambda: Field(False))   # placements: exists on the Dreamcast (True/False/MIXED)
    lod: Field = field(default_factory=lambda: Field(False))       # characters: None Auto / 'high' / 'low' / MIXED

    @property
    def visible_controls(self) -> set:
        names = set()
        if self.representation.visible:
            names.add("representation")
        if self.lod.visible:
            names.add("lod")
        if self.model.visible:
            names.add("model")
        if self.variant.visible:
            names.add("variant")
        if self.cards:
            names.add("cards")
        if self.bake_all.visible:
            names.add("bake_all")
        if self.cull.visible:
            names.add("cull")
        if self.enabled.visible:
            names.add("enabled")
        return names


def span_text(spans, limit=4) -> str:
    """'1866-2175, 2296-2564 (+3 more)': the ticks an actor really exists (a zero-length span is never visible, so it is left out)."""
    shown = [f"{a}-{b}" for a, b in spans if b > a]
    more = len(shown) - limit
    return ", ".join(shown[:limit]) + (f" (+{more} more)" if more > 0 else "") if shown else "never visible"


@dataclass
class OutlinerItem:
    key: str
    label: str
    kind: str
    source: str                      # 'cutscene' | 'placement'
    model_tag: "int | None"
    model_name: str
    bsps: tuple                      # BSP indices the item is in (a cutscene actor can live in several)
    bsp_names: tuple
    override: "str | None"
    shown_as: str                    # 'model' | 'card'
    default_shown_as: str
    card_state: str                  # cp.READY ... ('' when the model is unresolved)
    card_reason: str
    stale_card: bool
    life: "tuple | None"             # cutscene: (first tick, last tick); the actor is NOT alive for all of it, see spans
    in_campaign: bool = True
    script_created: bool = False
    vehicle: bool = False
    spans: tuple = ()                # cutscene: ((create tick, destroy tick), ...), the scene end for a life that is never destroyed
    cull_distance: "float | None" = None   # placements: draw distance override (wu)
    disabled: bool = False           # placements / spawns: left out of the Dreamcast build
    group: tuple = ()                # gameplay: Outliner path (layer title, ...); empty = group by BSP / model as before
    badge: str = ""                  # gameplay: SPAWN / TRIGGER / EVENT / DOOR / START (the 'Shown as' column)

    @property
    def model_short(self) -> str:
        return short_name(self.model_name) or "(no model)"

    @property
    def card_missing(self) -> bool:
        return bool(self.card_state) and self.card_state != cp.READY

    @property
    def tooltip(self) -> str:
        lines = [f"{self.label}  [{self.key}]", f"Model: {self.model_name or '(unresolved)'}",
                 f"Shown as: {self.shown_as} (override: {REP_LABEL[self.override]})"]
        if self.card_state:
            lines.append(f"Card: {STATE_TEXT.get(self.card_state, self.card_state)}" +
                         (f" - {self.card_reason}" if self.card_reason else ""))
        if self.source == "placement" and not self.in_campaign:
            lines.append("Unused in the campaign: the campaign runtime does not load .pl "
                         f"{self.kind} rows (src/level.c load_models), so this placement is never drawn there.")
        if self.script_created:
            lines.append("Created by a script (placement flag 'not automatic'); the override applies once it exists.")
        if self.disabled and self.source == "gameplay":
            lines.append("Disabled: this spawn is left out of the Dreamcast build (a10.dccp); scripts see the squad as never placed.")
        elif self.disabled:
            lines.append("Disabled: left out of the Dreamcast build (.pl). OpenCE creates it; this is your departure.")
        elif self.cull_distance is not None:
            lines.append(f"Draw distance: {self.cull_distance:g} wu (overrides the port's {DEFAULT_REACH_MODEL:g} / "
                         f"{DEFAULT_REACH_CARD:g} wu default reach).")
        if self.spans:
            lines.append(f"Alive in {len(self.spans)} span{'s' if len(self.spans) != 1 else ''}: {span_text(self.spans)}")
        elif self.life:
            lines.append(f"Alive: tick {self.life[0]} - {self.life[1]}")
        return "\n".join(lines)


@dataclass
class OutlinerFilter:
    text: str = ""
    kinds: frozenset = frozenset()           # empty = all
    shown_as: str = ""                       # '' | 'model' | 'card'
    has_override: bool = False
    card_missing: bool = False

    @property
    def active(self) -> bool:
        return bool(self.text.strip() or self.kinds or self.shown_as or self.has_override or self.card_missing)


def filter_items(items, flt: OutlinerFilter):
    """Outliner filter: all words of the search text must appear in the label, model name, kind or key."""
    words = flt.text.lower().split()
    out = []
    for item in items:
        if flt.kinds and item.kind not in flt.kinds:
            continue
        if flt.shown_as and item.shown_as != flt.shown_as:
            continue
        if flt.has_override and item.override is None:
            continue
        if flt.card_missing and not item.card_missing:
            continue
        if words:
            hay = f"{item.label} {item.model_name} {item.kind} {item.key}".lower()
            if not all(w in hay for w in words):
                continue
        out.append(item)
    return out


@dataclass
class VersionInfo:
    id: str
    name: str
    status: str                      # current | legacy | accepted | stale
    reasons: list
    pinned: bool
    working: bool

    @property
    def stale(self) -> bool:
        return self.status == "stale"


class _Command:
    """One undo step: row changes {key: (before row | None, after row | None)} or a whole-profile swap."""
    __slots__ = ("label", "changes", "whole", "coalesce", "stamp")

    def __init__(self, label, changes=None, whole=None, coalesce=None, stamp=0.0):
        self.label, self.changes, self.whole, self.coalesce, self.stamp = label, changes, whole, coalesce, stamp


def profile_content(profile) -> tuple:
    """Canonical comparable content of a profile: its override rows only (not ids, names, fingerprints)."""
    if not profile:
        return ((), ())
    up = cp.upgrade_profile(profile)
    return (tuple(sorted(json.dumps(r, sort_keys=True) for r in up.get("actors", []))),
            tuple(sorted(json.dumps(r, sort_keys=True) for r in up.get("placements", []))))


def scene_list(catalog) -> list:
    """'Level: a10a' ... 'Level: x10hangar' (placements) then 'Cutscene: x10/x20/x30'."""
    out = [SceneRef(f"level:{name}", "level", name, f"Level: {name}", i) for i, name in enumerate(catalog.bsp_names)]
    out += [SceneRef(f"cutscene:{name}", "cutscene", name, f"Cutscene: {name}") for name in catalog.scenes]
    return out


# --------------------------------------------------------------------------------------------------------- the state
class EditorState:
    def __init__(self, catalog, store=None, ctx=None, *, autosave=True, project_dir=None, clock=None):
        self.catalog = catalog
        self.assets = Path(catalog.paths.assets)
        self.project_dir = Path(project_dir) if project_dir else Path(catalog.paths.profiles)
        self.store = store or cp.ProfileStore(self.assets, project_dir=self.project_dir)
        self.ctx = ctx or cp.ProfileContext.from_assets(self.assets)
        self.autosave = autosave
        self._clock = clock or time.monotonic
        self._listeners = []
        self.last_error = ""
        self.load_notes = []
        self.revision = 0
        self.ctx_generation = 0
        self._undo, self._redo = [], []
        self._card_cache = {}
        self._issue_cache = None
        self._pinned_cache = None
        self._saved_cache = None
        self.profile = self._load_initial()
        self.scenes = scene_list(catalog)
        self._scene_by_id = {s.id: s for s in self.scenes}
        self.selection = []
        self.tick = 0
        self.scene = None
        self._base, self._order, self._timeline, self._lives = {}, [], None, {}
        self.layers = {key: True for key, _ in LAYERS}     # View > Show: gameplay layers of a level view
        self._world, self._other_scenes = None, {}
        self._context_cache = (None, [])
        first_level = next((s for s in self.scenes if s.kind == "level"), self.scenes[0] if self.scenes else None)
        if first_level is not None:
            self._enter_scene(first_level)

    # ------------------------------------------------------------------------------------------------ plumbing
    def subscribe(self, fn):
        """fn(event, payload): events 'scene' 'tick' 'selection' 'profile' 'versions' 'reload' 'error'."""
        self._listeners.append(fn)
        return fn

    def unsubscribe(self, fn):
        if fn in self._listeners:
            self._listeners.remove(fn)

    def _emit(self, event, payload=None):
        for fn in list(self._listeners):
            fn(event, payload)

    def _load_initial(self) -> dict:
        try:
            profile = self.store.load_working()
        except Exception as error:   # noqa: BLE001 - a damaged working copy must not stop the editor starting
            self.load_notes.append(f"The working copy could not be read ({error}); starting from the defaults.")
            profile = cp.default_profile("", self.store.fingerprint, "Defaults (working copy)")
        return copy.deepcopy(profile)

    def reload(self):
        """After a bake or a rebuild: drop every cache derived from assets_build and re-read the scene."""
        object_models = getattr(self.ctx, "object_models", None) if "object_models" in self.ctx.__dict__ else None
        self.ctx = cp.ProfileContext.from_assets(self.assets, object_models=object_models)
        self.ctx_generation += 1
        self._card_cache.clear()
        self._issue_cache = None
        if hasattr(self.catalog, "reload"):
            self.catalog.reload()
        if self.scene is not None:
            self._enter_scene(self.scene)
        self._emit("reload")

    def _bump(self, keys=()):
        self.revision += 1
        self._issue_cache = None
        if self.autosave:
            self._autosave()
        self._emit("profile", list(keys))

    def _autosave(self):
        try:
            self.store.write_working(self.profile)
            self.last_error = ""
        except Exception as error:   # noqa: BLE001
            self.last_error = f"Autosave failed: {error}"
            self._emit("error", self.last_error)

    # ----------------------------------------------------------------------------------------------- scene / tick
    def set_scene(self, scene_id) -> SceneRef:
        ref = self._scene_by_id[scene_id] if isinstance(scene_id, str) else scene_id
        self._enter_scene(ref)
        self._emit("scene", ref)
        return ref

    def _enter_scene(self, ref: SceneRef):
        self.scene = ref
        self.tick = 0
        self._timeline, self._lives = None, {}
        if ref.kind == "level":
            ents = list(self.catalog.placements(ref.bsp))
            gameplay = getattr(self.catalog, "gameplay", None)
            if gameplay is not None:
                ents += list(gameplay(ref.bsp))
        else:
            self._timeline = self.catalog.timeline(ref.name)
            ents = self._timeline.all_entities()
            self._lives = {a.object_index: a for a in self._timeline.actors}
            # open on the first tick that shows something, not on the empty black before the first CREATE
            self.tick = int(min((a.first_tick for a in self._lives.values()), default=0))
        self._base = {e.key: e for e in ents}
        self._order = [e.key for e in ents]
        self.selection = [k for k in self.selection if k in self._base]
        self._other_scenes.pop(ref.name, None)

    def set_layers(self, **layers) -> None:
        """Switch gameplay layers of the level view on/off (View > Show); hidden layers leave the viewport, Outliner and
        selection. Emits 'layers'."""
        changed = False
        for key, on in layers.items():
            if key in self.layers and self.layers[key] != bool(on):
                self.layers[key] = bool(on)
                changed = True
        if not changed:
            return
        self.selection = [k for k in self.selection if self._layer_on(self._base.get(k))]
        self._emit("layers", dict(self.layers))

    def _layer_on(self, entity) -> bool:
        if entity is None:
            return False
        if entity.source != "gameplay" or entity.marker is None:
            return True
        return self.layers.get(entity.marker.layer, True)

    @property
    def is_cutscene(self) -> bool:
        return self.scene is not None and self.scene.kind == "cutscene"

    @property
    def timeline(self):
        return self._timeline

    @property
    def ticks(self) -> int:
        return int(self._timeline.ticks) if self._timeline is not None else 0

    @property
    def seconds(self) -> float:
        return self.ticks / TICKS_PER_SECOND

    def set_tick(self, tick) -> int:
        tick = max(0, min(int(round(tick)), self.ticks))
        if tick != self.tick:
            self.tick = tick
            self._emit("tick", tick)
        return self.tick

    def bsp_at_tick(self) -> "int | None":
        if self.scene is None:
            return None
        return self._timeline.bsp_at(self.tick) if self._timeline is not None else self.scene.bsp

    def camera_at_tick(self):
        return self._timeline.camera_at(self.tick) if self._timeline is not None else None

    def bsp_markers(self) -> list:
        return [t for t, _ in self._timeline.bsp_events] if self._timeline is not None else []

    def camera_markers(self) -> list:
        return [e.tick for e in self._timeline.camera_events] if self._timeline is not None else []

    # ----------------------------------------------------------------------------------------------- entities
    def resolve(self, entity):
        """A copy of `entity` with the profile applied: .override, and (cutscenes) the swapped model and variant."""
        e = replace(entity)
        row = self._row(e.key)
        e.override = cp.normalize_representation(row.get("representation")) if row else None
        e.lod = _row_lod(row)
        if e.source == "placement":
            try:
                e.cull_distance = cp.normalize_cull_distance(row.get("cull_distance")) if row else None
            except (TypeError, ValueError):
                e.cull_distance = None
            e.disabled = bool(row.get("disabled")) if row else False
        elif e.source == "gameplay":
            e.override = None
            e.disabled = bool(row.get("disabled")) if row else False
            if row and row.get("model_tag") is not None:      # an AI spawn drawn with another model
                e.model_tag = int(row["model_tag"])
                e.model_name = self.catalog.model_name(e.model_tag) or row.get("model_name", "")
        if e.source == "cutscene" and row:
            if row.get("model_tag") is not None:
                e.model_tag = int(row["model_tag"])
                e.model_name = self.catalog.model_name(e.model_tag) or row.get("model_name", "")
            if row.get("variant") is not None:
                e.variant = int(row["variant"])
        e.default_shown_as = "model"
        return e

    def entities(self) -> list:
        """What the viewport shows now: the BSP's placements, or the cutscene's actors alive at the tick plus the BSP's static
        .pl props around them (flagged `context`: drawn, never picked, listed or counted; the Dreamcast draws them too)."""
        if self._timeline is not None:
            actors = [self.resolve(e) for e in self._timeline.entities_at(self.tick)]
            bsp = self.bsp_at_tick()
            if bsp is None:
                return actors
            return actors + context_entities(self._context_placements(bsp), actors)
        return [self.resolve(self._base[k]) for k in self._order if self._layer_on(self._base[k])]

    def _context_placements(self, bsp) -> list:
        """The resolved (profile applied: a placement can be Card or Model) campaign .pl rows of a BSP, cached per profile revision."""
        key = (bsp, self.revision, self.ctx_generation)
        if self._context_cache[0] != key:
            rows = [self.resolve(p) for p in self.catalog.placements(bsp) if p.in_campaign]
            self._context_cache = (key, rows)
        return self._context_cache[1]

    def _entity(self, key):
        """The unresolved entity for any key: this scene first, then (so a selection may mix cutscene actors and level
        placements) the whole level placement list or another cutscene."""
        e = self._base.get(key)
        if e is not None:
            return e
        try:
            head, middle, _ = cp.parse_key(key)
        except ValueError:
            return None
        if head == "pl":
            if self._world is None:
                self._world = {p.key: p for p in self.catalog.placements()}
            return self._world.get(key)
        if middle in cp.SCENES and middle in self.catalog.scenes:
            if middle not in self._other_scenes:
                self._other_scenes[middle] = {a.key: a for a in self.catalog.timeline(middle).all_entities()}
            return self._other_scenes[middle].get(key)
        return None

    def lookup(self, key):
        e = self._entity(key)
        return self.resolve(e) if e is not None else None

    def all_keys(self) -> list:
        return list(self._order)

    # ------------------------------------------------------------------------------------------------ selection
    def _clean(self, keys) -> list:
        seen, out = set(), []
        for k in keys:
            if k not in seen and self._entity(k) is not None:
                seen.add(k)
                out.append(k)
        return out

    def set_selection(self, keys) -> bool:
        keys = self._clean(keys)
        if keys == self.selection:
            return False
        self.selection = keys
        self._emit("selection", list(keys))
        return True

    def add_to_selection(self, keys) -> bool:
        return self.set_selection([*self.selection, *keys])

    def toggle_selection(self, keys) -> bool:
        drop = set(keys)
        kept = [k for k in self.selection if k not in drop]
        added = [k for k in keys if k not in self.selection]
        return self.set_selection([*kept, *added])

    def clear_selection(self) -> bool:
        return self.set_selection([])

    def select_all(self) -> bool:
        return self.set_selection(self._order)

    def select_model(self, tag, keys=None) -> bool:
        """Select every item of a model (within `keys` when given, else the whole scene)."""
        pool = keys if keys is not None else self._order
        return self.set_selection([k for k in pool if k in self._base and self.resolve(self._base[k]).model_tag == tag])

    def select_issue(self, issue) -> bool:
        return self.set_selection(list(getattr(issue, "keys", [])))

    # ------------------------------------------------------------------------------------------------- profile rows
    def _row(self, key) -> dict:
        try:
            head, middle, tail = cp.parse_key(key)
        except ValueError:
            return {}
        if head == "cs":
            return cp.actor_override(self.profile, middle, tail)
        if head == "gp":
            return cp.spawn_override(self.profile, tail) if middle == "spawn" else {}
        return cp.placement_override(self.profile, middle, tail)

    def _row_copy(self, key):
        row = self._row(key)
        return copy.deepcopy(row) if row else None

    def override_of(self, key) -> "str | None":
        return cp.normalize_representation(self._row(key).get("representation")) if self._row(key) else None

    def _put_row(self, key, row):
        head, middle, tail = cp.parse_key(key)
        if head == "cs":
            self.profile["actors"] = [r for r in self.profile["actors"]
                                      if not (r.get("scene") == middle and int(r.get("object_index", -1)) == tail)]
            if row:
                self.profile["actors"].append(copy.deepcopy(row))
            self.profile["actors"].sort(key=lambda r: (cp.SCENES.index(r["scene"]), r["object_index"]))
        elif head == "gp":
            rows = self.profile.setdefault("spawns", [])
            self.profile["spawns"] = [r for r in rows if not (isinstance(r, dict) and r.get("id") == tail)]
            if row:
                self.profile["spawns"].append(copy.deepcopy(row))
            self.profile["spawns"].sort(key=lambda r: r["id"])
        else:
            rows = self.profile.setdefault("placements", [])
            self.profile["placements"] = [r for r in rows if not (r.get("kind") == middle and int(r.get("block_index", -1)) == tail)]
            if row:
                self.profile["placements"].append(copy.deepcopy(row))
            self.profile["placements"].sort(key=lambda r: (cp.PLACEMENT_KINDS[r["kind"]][0], r["block_index"]))

    def _source_model(self, key):
        e = self._entity(key)
        return e.model_tag if e is not None else None

    def _make_row(self, key, rep, model_tag, variant, before, *, cull=KEEP, disabled=KEEP, lod=KEEP):
        """The profile row for `key` with these values (None when everything is Default), built by cutscene_profiles.
        Placement-only fields (`cull`, `disabled`) and `lod` default to what `before` holds (KEEP), so a representation
        edit never drops a draw distance or a LOD choice and the other way round."""
        e = self._entity(key)
        scratch = {"actors": [], "placements": []}
        if lod is KEEP:
            lod = _row_lod(before)
        if e.source == "cutscene":
            name = self.ctx.objects[e.object_index].get("name", e.label) if e.object_index is not None and \
                e.object_index < len(self.ctx.objects) else e.label
            mname = (before or {}).get("model_name") if model_tag is not None else None
            if model_tag is not None and not mname:
                mname = self.catalog.model_name(model_tag)
            cp.set_actor_override(scratch, e.scene, e.object_index, name, model_tag, variant, rep, mname, lod=lod)
            return scratch["actors"][0] if scratch["actors"] else None
        if cull is KEEP:
            cull = (before or {}).get("cull_distance")
        if disabled is KEEP:
            disabled = (before or {}).get("disabled", False)
        cp.set_placement_override(scratch, e.kind, e.block_index, e.model_tag, e.position, rep, e.label,
                                  cull_distance=cull, disabled=disabled, lod=lod)
        return scratch["placements"][0] if scratch["placements"] else None

    def _apply_changes(self, label, changes, coalesce=None):
        """changes {key: (before, after)} already validated; write, push one undo step, notify."""
        changes = {k: (b, a) for k, (b, a) in changes.items() if b != a}
        if not changes:
            return False
        for key, (_, after) in changes.items():
            self._put_row(key, after)
        now = self._clock()
        top = self._undo[-1] if self._undo else None
        if coalesce and top and top.coalesce == coalesce and top.changes is not None and set(top.changes) == set(changes) \
                and now - top.stamp <= COALESCE_SECONDS:
            for key, (_, after) in changes.items():
                top.changes[key] = (top.changes[key][0], after)
            top.stamp = now
            if all(b == a for b, a in top.changes.values()):
                self._undo.pop()
        else:
            self._undo.append(_Command(label, changes=changes, coalesce=coalesce, stamp=now))
            del self._undo[:-UNDO_LIMIT]
        self._redo.clear()
        self._bump(changes)
        return True

    # ---------------------------------------------------------------------------------------------- group operations
    def set_representation(self, keys, rep, *, label=None) -> OpResult:
        """Set Default / Model ('mesh') / Card for every key. Default is the model for every kind, vehicles included."""
        rep = cp.normalize_representation(rep)
        label = label or {None: "Reset to Default", "mesh": "Convert to Model", "card": "Convert to Card"}[rep]
        result = OpResult(label)
        changes = {}
        for key in self._clean(keys):
            e = self.lookup(key)
            if e is not None and e.source == "gameplay":
                result.skipped.append((key, "gameplay markers have no representation"))
                continue
            if e is None or e.model_tag is None:
                result.skipped.append((key, "no model"))
                continue
            if rep == "card" and e.source != "cutscene" and e.kind in cp.NEVER_CARD_KINDS:
                result.skipped.append((key, f"a {e.kind} (door, gate ...) is never a card"))
                continue
            before = self._row_copy(key)
            cur = cp.normalize_representation(before.get("representation")) if before else None
            after = self._make_row(key, rep, (before or {}).get("model_tag"), (before or {}).get("variant"), before) \
                if e.source == "cutscene" else self._make_row(key, rep, None, None, before)
            if after == before:
                if cur == rep:
                    result.skipped.append((key, "already " + REP_LABEL[rep]))
                continue
            changes[key] = (before, after)
            result.changed.append(key)
        self._apply_changes(label, changes)
        return result

    def _spawn_row(self, mk, before, *, disabled=KEEP, model=KEEP, model_name="", lod=KEEP):
        """The profile `spawns` row of an AI spawn marker (None when it neither disables, re-models nor pins the LOD of
        the spawn); fields not named keep what `before` holds."""
        if disabled is KEEP:
            disabled = bool((before or {}).get("disabled"))
        if model is KEEP:
            model = (before or {}).get("model_tag")
            model_name = (before or {}).get("model_name", "")
        if lod is KEEP:
            lod = _row_lod(before)
        if not disabled and model is None and lod is None:
            return None
        row = {"id": int(mk.spawn_id), "encounter": mk.encounter, "squad": mk.squad}
        if model is not None:
            row["model_tag"] = int(model)
            if model_name:
                row["model_name"] = model_name
        if disabled:
            row["disabled"] = True
        if lod is not None:
            row["lod"] = lod
        return row

    def set_model(self, keys, model_tag) -> OpResult:
        """Model swap for cutscene actors and AI spawns. `model_tag` None or the source model clears the swap. A swapped
        spawn keeps the health, shield, size and behaviour of its original actor kind (only the look changes)."""
        result = OpResult("Change model")
        changes = {}
        for key in self._clean(keys):
            e = self._entity(key)
            if e is not None and e.source == "gameplay":
                mk = e.marker
                if mk is None or mk.spawn_id is None:
                    result.skipped.append((key, "only AI spawns have a model to swap"))
                    continue
                tag = None if model_tag is None or int(model_tag) == e.model_tag else int(model_tag)
                if tag is not None and tag not in self.catalog.models:
                    result.skipped.append((key, f"model tag {tag} is not in models.pak"))
                    continue
                before = self._row_copy(key)
                after = self._spawn_row(mk, before, model=tag, model_name=self.catalog.model_name(tag) if tag is not None else "")
                if after != before:
                    changes[key] = (before, after)
                    result.changed.append(key)
                continue
            if e is None or e.source != "cutscene":
                result.skipped.append((key, "model swap is for cutscene actors and AI spawns"))
                continue
            before = self._row_copy(key)
            tag = None if model_tag is None or int(model_tag) == e.model_tag else int(model_tag)
            if tag is not None and tag not in self.catalog.models:
                result.skipped.append((key, f"model tag {tag} is not in models.pak"))
                continue
            rep = cp.normalize_representation((before or {}).get("representation"))
            after = self._make_row(key, rep, tag, (before or {}).get("variant"), before)
            if after != before:
                changes[key] = (before, after)
                result.changed.append(key)
        self._apply_changes("Change model", changes, coalesce="model:" + ",".join(sorted(changes)))
        return result

    def set_variant(self, keys, variant) -> OpResult:
        """Source variant / permutation (cutscene actors only); None goes back to the scenario's value."""
        result = OpResult("Change variant")
        changes = {}
        for key in self._clean(keys):
            e = self._entity(key)
            if e is None or e.source != "cutscene":
                result.skipped.append((key, "variant is for cutscene actors"))
                continue
            if variant is not None and not -32768 <= int(variant) <= 32767:
                result.skipped.append((key, "variant must fit a signed 16-bit value"))
                continue
            before = self._row_copy(key)
            rep = cp.normalize_representation((before or {}).get("representation"))
            after = self._make_row(key, rep, (before or {}).get("model_tag"), None if variant is None else int(variant), before)
            if after != before:
                changes[key] = (before, after)
                result.changed.append(key)
        self._apply_changes("Change variant", changes, coalesce="variant:" + ",".join(sorted(changes)))
        return result

    def set_cull_distance(self, keys, distance) -> OpResult:
        """Draw distance override in world units for level placements; None goes back to the port's default reach.
        Repeated edits of one selection within COALESCE_SECONDS are one undo step (a dragged spin box)."""
        result = OpResult("Reset draw distance" if distance is None else "Set draw distance")
        changes = {}
        try:
            value = cp.normalize_cull_distance(distance)
        except (TypeError, ValueError) as error:
            for key in self._clean(keys):
                result.skipped.append((key, str(error)))
            return result
        for key in self._clean(keys):
            e = self._entity(key)
            if e is None or e.source != "placement":
                result.skipped.append((key, "draw distance is for level placements"))
                continue
            if e.model_tag is None:
                result.skipped.append((key, "no model"))
                continue
            before = self._row_copy(key)
            rep = cp.normalize_representation((before or {}).get("representation"))
            after = self._make_row(key, rep, None, None, before, cull=value)
            if after != before:
                changes[key] = (before, after)
                result.changed.append(key)
            elif value is None:
                result.skipped.append((key, "already Default"))
        self._apply_changes(result.label, changes, coalesce="cull:" + ",".join(sorted(changes)))
        return result

    def set_enabled(self, keys, enabled) -> OpResult:
        """Whether level placements exist on the Dreamcast (profile 'disabled'). Devices (machine/control) cannot be
        disabled: the mission scripts address them by name."""
        on = bool(enabled)
        result = OpResult("Enable on Dreamcast" if on else "Disable on Dreamcast")
        changes = {}
        for key in self._clean(keys):
            e = self._entity(key)
            if e is not None and e.source == "gameplay":
                mk = e.marker
                if mk is None or mk.spawn_id is None:
                    result.skipped.append((key, "only AI spawns can be disabled (not triggers, events, doors or starts)"))
                    continue
                before = self._row_copy(key)
                after = self._spawn_row(mk, before, disabled=not on)
                if after != before:
                    changes[key] = (before, after)
                    result.changed.append(key)
                else:
                    result.skipped.append((key, "already " + ("enabled" if on else "disabled")))
                continue
            if e is None or e.source != "placement":
                result.skipped.append((key, "only level placements and AI spawns can be disabled"))
                continue
            if e.model_tag is None:
                result.skipped.append((key, "no model"))
                continue
            if not on and e.kind in cp.NEVER_DISABLE_KINDS:
                result.skipped.append((key, f"a {e.kind} cannot be disabled (scripts address devices by name)"))
                continue
            before = self._row_copy(key)
            rep = cp.normalize_representation((before or {}).get("representation"))
            after = self._make_row(key, rep, None, None, before, disabled=not on)
            if after != before:
                changes[key] = (before, after)
                result.changed.append(key)
            else:
                result.skipped.append((key, "already " + ("enabled" if on else "disabled")))
        self._apply_changes(result.label, changes)
        return result

    @staticmethod
    def _lod_skip(e) -> "str | None":
        """Why a resolved entity takes no LOD choice (None: it does). The runtime rule only lowers character models
        (src/level.c draw_models, model_t.character); an AI spawn is always an actor."""
        if e is None:
            return "unknown item"
        if e.source == "gameplay":
            return None if e.marker is not None and e.marker.spawn_id is not None else \
                "only AI spawns take a LOD choice (not triggers, events, doors or starts)"
        if e.model_tag is None:
            return "no model"
        if not is_character_model(e.model_name):
            return "LOD is for character models (characters\\...)"
        return None

    def set_lod(self, keys, lod) -> OpResult:
        """Per-instance character LOD: None Auto (the runtime rule: the low version past 9 wu or under triangle pressure),
        'high' (never lowered) or 'low' (always the low version). Cutscene actors, AI spawns and character placements."""
        lod = cp.normalize_lod(lod)
        result = OpResult("LOD " + LOD_LABEL[lod])
        changes = {}
        for key in self._clean(keys):
            e = self.lookup(key)
            why = self._lod_skip(e)
            if why is not None:
                result.skipped.append((key, why))
                continue
            before = self._row_copy(key)
            if e.source == "gameplay":
                after = self._spawn_row(self._entity(key).marker, before, lod=lod)
            elif e.source == "cutscene":
                after = self._make_row(key, cp.normalize_representation((before or {}).get("representation")),
                                       (before or {}).get("model_tag"), (before or {}).get("variant"), before, lod=lod)
            else:
                after = self._make_row(key, cp.normalize_representation((before or {}).get("representation")), None, None,
                                       before, lod=lod)
            if after == before:
                result.skipped.append((key, "already " + LOD_LABEL[lod]))
                continue
            changes[key] = (before, after)
            result.changed.append(key)
        self._apply_changes(result.label, changes)
        return result

    def effective_reach(self, entity) -> str:
        """Human text for how far the Dreamcast draws a placement (DEFAULT_REACH_* unless overridden)."""
        if entity.disabled:
            return "not on the Dreamcast (disabled)"
        if entity.cull_distance is not None:
            return f"{entity.cull_distance:g} wu (override)"
        if entity.model_name in ALWAYS_DRAWN_MODELS:
            return "always (never culled)"
        if entity.shown_as == "card":
            return f"{DEFAULT_REACH_CARD:g} wu (card default)"
        return f"{DEFAULT_REACH_MODEL:g} wu (model default)"

    def convert_to_default(self, keys) -> OpResult:
        return self.set_representation(keys, None)

    def convert_to_model(self, keys) -> OpResult:
        return self.set_representation(keys, "mesh")

    def convert_to_card(self, keys, *, skip_models=()) -> OpResult:
        """Apply Card to every key. `skip_models`: model tags left unchanged ('Keep as Model')."""
        skip = {int(t) for t in skip_models}
        keys = self._clean(keys)
        keep, kept = [], []
        for key in keys:
            e = self.lookup(key)
            (kept if e is not None and e.model_tag in skip else keep).append(key)
        result = self.set_representation(keep, "card")
        result.skipped += [(k, "kept as Model (no usable card)") for k in kept]
        return result

    def reset_model_and_variant(self, keys) -> OpResult:
        a = self.set_model(keys, None)
        b = self.set_variant(keys, None)
        return OpResult("Reset model and variant", sorted(set(a.changed) | set(b.changed)), a.skipped + b.skipped)

    # --------------------------------------------------------------------------------------------- undo / redo
    @property
    def can_undo(self) -> bool:
        return bool(self._undo)

    @property
    def can_redo(self) -> bool:
        return bool(self._redo)

    @property
    def undo_label(self) -> str:
        return self._undo[-1].label if self._undo else ""

    @property
    def redo_label(self) -> str:
        return self._redo[-1].label if self._redo else ""

    def undo(self) -> bool:
        if not self._undo:
            return False
        cmd = self._undo.pop()
        keys = self._swap(cmd, undo=True)
        self._redo.append(cmd)
        self._bump(keys)
        return True

    def redo(self) -> bool:
        if not self._redo:
            return False
        cmd = self._redo.pop()
        keys = self._swap(cmd, undo=False)
        self._undo.append(cmd)
        self._bump(keys)
        return True

    def _swap(self, cmd, undo: bool):
        if cmd.whole is not None:
            self.profile = copy.deepcopy(cmd.whole[0 if undo else 1])
            return []
        for key, (before, after) in cmd.changes.items():
            self._put_row(key, before if undo else after)
        return list(cmd.changes)

    def clear_history(self):
        self._undo.clear()
        self._redo.clear()

    def _replace_profile(self, label, new_profile):
        before = copy.deepcopy(self.profile)
        self.profile = copy.deepcopy(new_profile)
        self._undo.append(_Command(label, whole=(before, copy.deepcopy(self.profile)), stamp=self._clock()))
        del self._undo[:-UNDO_LIMIT]
        self._redo.clear()
        self.revision += 1
        self._issue_cache = None
        self._saved_cache = None
        self._emit("profile", [])
        self._emit("versions")

    # -------------------------------------------------------------------------------------- card status / bake needs
    def card_status(self, tag, scene=None):
        key = (int(tag), scene)
        if key not in self._card_cache:
            self._card_cache[key] = self.ctx.card_status(int(tag), scene)
        return self._card_cache[key]

    def card_requirements(self, keys) -> list:
        """Distinct (model, scene) among `keys` with their card status. Scene is the cutscene for actors (the clip set
        differs per scene) and None for level placements."""
        groups = {}
        for key in self._clean(keys):
            e = self.lookup(key)
            if e is None or e.model_tag is None or e.source == "gameplay":
                continue
            scene = e.scene if e.source == "cutscene" else None
            groups.setdefault((e.model_tag, scene), []).append(key)
        out = []
        for (tag, scene), ks in groups.items():
            name = self.catalog.model_name(tag) or self.ctx.model_name(tag)
            out.append(CardRequirement(tag, name, scene, self.card_status(tag, scene), ks, cp.is_vehicle_model(name)))
        out.sort(key=lambda r: (r.ready, r.title.lower(), r.scene or ""))
        return out

    def plan_convert_to_card(self, keys) -> ConvertPlan:
        keys = self._clean(keys)
        move = [k for k in keys if (e := self.lookup(k)) is not None and e.model_tag is not None]
        reqs = self.card_requirements(move)
        need = [r for r in reqs if not r.ready and r.can_bake]
        excl = [r for r in reqs if r.excluded]
        bad = {k for r in (*need, *excl) for k in r.keys}
        return ConvertPlan(move, need, excl, [k for k in move if k not in bad])

    def bake_plan(self, requirements):
        """BakePlanSet (bake.py) for the bakeable requirements, from this working profile."""
        from . import bake
        return bake.plan_bakes(self.ctx, [r for r in requirements if r.can_bake], self.profile, assets=self.assets,
                               working_is_pinned=not self.dirty_vs_pinned)

    # --------------------------------------------------------------------------------------------- shared fields
    def swap_candidates(self, tag, kind=None, show_all=False) -> list:
        """[(tag, name)] models a cutscene actor may be swapped to: the families the actor's kind normally uses
        (advisory, the validator only warns), or every model with show_all."""
        current = self.catalog.model_name(tag)
        families = cp.MODEL_FAMILIES.get(kind) or {cp.model_family(current)}
        rows = []
        for t, info in self.catalog.models.items():
            name = getattr(info, "name", None) or self.catalog.model_name(t)
            if show_all or t == tag or cp.model_family(name) in families:
                rows.append((t, name))
        rows.sort(key=lambda r: (short_name(r[1]).lower(), r[0]))
        return rows

    def shared_fields(self, keys=None) -> SharedFields:
        keys = self._clean(self.selection if keys is None else keys)
        ents = [e for e in (self.lookup(k) for k in keys) if e is not None]
        n = len(ents)
        header = "Nothing selected" if n == 0 else f"{n} actor{'s' if n != 1 else ''} selected"
        sources = tuple(sorted({e.source for e in ents}))
        mixed_sources = len(sources) > 1
        none_field = Field(False)
        if n == 0:
            return SharedFields(0, header, (), False, [], [], Field(False), MIXED, none_field, Field(False), [], Field(False), [])

        def common(values):
            values = list(values)
            return values[0] if all(v == values[0] for v in values) else MIXED

        unresolved = [e for e in ents if e.model_tag is None]
        overrides = common(e.override for e in ents)
        shown = common(e.shown_as for e in ents)
        notes = []

        # -- character LOD: cutscene actors, AI spawns and placements drawn with a character model
        eligible = [e for e in ents if self._lod_skip(e) is None]
        lod_f = Field(False)
        if eligible:
            lod_choices = tuple((i, LOD_LABEL[v], True, "") for i, v in LOD_IDS.items())
            lod_f = Field(True, True, common(e.lod for e in eligible),
                          "" if len(eligible) == n else "Only characters take a LOD choice; the other selected items are skipped.",
                          lod_choices)
        if "gameplay" in sources:
            # Gameplay markers: read-only rows from the package, plus 'exists on the Dreamcast' for AI spawns.
            header = f"{n} gameplay item{'s' if n != 1 else ''} selected" if sources == ("gameplay",) else header
            info = [("Name", common(e.label for e in ents)), ("Layer", common(e.marker.layer if e.marker else "-" for e in ents)),
                    ("BSP", common(e.bsp_name or "-" for e in ents))]
            if sources == ("gameplay",):
                labels = [lab for lab, _ in ents[0].marker.details] if ents[0].marker else []
                for lab in labels:
                    vals = [dict(e.marker.details).get(lab, "-") if e.marker else "-" for e in ents]
                    if lab == "Unit":     # show the model the actor is drawn with, and what it was
                        vals = [(e.model_name + f"   (was {v})") if e.marker and e.marker.spawn_id is not None and e.model_name
                                and self._entity(e.key) is not None and e.model_tag != self._entity(e.key).model_tag else v
                                for e, v in zip(ents, vals)]
                    info.append((lab, common(vals)))
            else:
                notes.append("The selection mixes gameplay markers with placements or actors: only the shared rows are shown.")
            spawns = [e for e in ents if e.marker is not None and e.marker.spawn_id is not None]
            enabled_f, model_f = Field(False), Field(False)
            if spawns and len(spawns) == n:
                enabled_f = Field(True, True, common(not e.disabled for e in ents), "")
                tags = {e.model_tag for e in ents}
                if len(tags) == 1 and None not in tags:
                    tag = next(iter(tags))
                    source_tags = {self._entity(e.key).model_tag for e in ents}
                    model_f = Field(True, True, tag, "", tuple((t, short_name(nm), True, nm) for t, nm in
                                                               self.swap_candidates(tag, "biped")))
                    model_f.reason = ("Replaces the actor's look only: health, shield, size and behaviour stay those of the "
                                      "original actor (user departure from OpenCE).")
                    if len(source_tags) > 1:
                        model_f.reason += " Source models differ; swapping sets them all to one model."
                    rigs = getattr(self.catalog, "anims", None)
                    rig = rigs.get(tag) if rigs else None
                    if rigs and not (rig and rig[:4] == b"DCAR"):
                        model_f.reason += " This model has no animation rig: the actor stands in its bind pose."
                else:
                    notes.append("Model swap is hidden: the selected spawns use different models.")
            elif spawns:
                enabled_f = Field(True, False, MIXED, "Only AI spawns can be disabled; the selection has other markers too.")
            if sources == ("gameplay",):
                notes.append("Gameplay data is what the Dreamcast package holds (campaign/a10.dccp); it is not edited here. "
                             "Disabling a spawn is a user departure from OpenCE.")
            return SharedFields(n, header, sources, mixed_sources, info, [], Field(False), shown, model_f, Field(False),
                                [], Field(False), notes, Field(False), enabled_f, lod_f)
        info = [("Name", common(e.label for e in ents)), ("Kind", common(e.kind for e in ents)),
                ("Model", common(short_name(e.model_name) or "(no model)" for e in ents))]
        if all(e.source == "cutscene" for e in ents):
            info.append(("Scene", common(e.scene for e in ents)))
        else:
            info.append(("BSP", common(e.bsp_name or "-" for e in ents)))

        # -- representation
        reason_model = reason_card = ""
        if unresolved:
            reason_model = reason_card = "Some selected items have no model."
        if any(e.source != "cutscene" and e.kind in cp.NEVER_CARD_KINDS for e in ents):
            reason_card = reason_card or "Doors, gates and other machines are never cards: only characters, vehicles and props are."
        rep_choices = (("default", "Default", True, ""),
                       ("model", "Model", not reason_model, reason_model),
                       ("card", "Card", not reason_card, reason_card))
        representation = Field(True, True, overrides, "", rep_choices)

        # -- model swap and variant: cutscene actors that all share one model
        model_f, variant_f = Field(False), Field(False)
        tags = {e.model_tag for e in ents}
        if sources == ("cutscene",) and len(tags) == 1 and None not in tags:
            tag = next(iter(tags))
            source_tags = {self._entity(e.key).model_tag for e in ents}
            kind = common(e.kind for e in ents)
            kind = None if kind is MIXED else kind
            model_f = Field(True, True, tag, "", tuple((t, short_name(nm), True, nm) for t, nm in
                                                       self.swap_candidates(tag, kind)))
            model_f.reason = "" if len(source_tags) == 1 else "Source models differ; swapping sets them all to one model."
            vals = {e.variant for e in ents}
            row_vals = {self._row(e.key).get("variant") if self._row(e.key) else None for e in ents}
            variant_f = Field(True, True, None if row_vals == {None} else (next(iter(row_vals)) if len(row_vals) == 1 else MIXED),
                              "", ())
            variant_f.choices = (("effective", common(vals), True, ""),)
        elif mixed_sources:
            notes.append("Model swap and variant are hidden: the selection mixes cutscene actors and level placements.")
        elif sources == ("cutscene",) and len(tags) > 1:
            notes.append("Model swap and variant are hidden: the selected actors use different models.")
        elif sources == ("placement",):
            notes.append("Level placements can be Model or Card; model swap and variant are cutscene-only.")

        # -- extras (source specific, hidden for mixed sources)
        extras = []
        if sources == ("cutscene",):
            lives = [self._lives.get(e.object_index) for e in ents]
            if all(lives):
                extras.append(("Alive", self._alive_text(keys, lives)))
        elif sources == ("placement",):
            flags = common(e.in_campaign for e in ents)
            extras.append(("In campaign", "yes" if flags is True else "no" if flags is False else MIXED))
            if any(e.script_created for e in ents):
                extras.append(("Script created", "yes (placement flag 'not automatic')"))
            extras.append(("Draws out to", common(self.effective_reach(e) for e in ents)))
            if all(e.kind in ("equipment", "weapon") for e in ents):
                extras.append(("Pickup at runtime", common(pickup_kind(e.model_name) or "no (src/level.c populate_pickups ignores it)" for e in ents)))

        # -- draw distance and enabled: level placements only (cutscenes draw everything, as OpenCE's movie stars)
        cull_f, enabled_f = Field(False), Field(False)
        if sources == ("placement",):
            reason = "Some selected items have no model." if unresolved else ""
            cull_f = Field(True, not reason, common(e.cull_distance for e in ents), reason)
            cull_f.choices = (("model_default", DEFAULT_REACH_MODEL, True, ""), ("card_default", DEFAULT_REACH_CARD, True, ""),
                              ("max", cp.CULL_MAX, True, ""))
            devices = [e.kind in cp.NEVER_DISABLE_KINDS for e in ents]
            reason_off = "Devices (machines, controls) cannot be disabled: the mission scripts address them by name." \
                if any(devices) else reason
            enabled_f = Field(True, not reason_off, common(not e.disabled for e in ents), reason_off)

        # -- cards
        cards = self.card_requirements(keys)
        bakeable = [r for r in cards if r.can_bake]
        bake_all = Field(bool(bakeable), True, len(bakeable))
        if not bakeable:
            blocked = [r for r in cards if r.excluded]
            if blocked:
                bake_all = Field(True, False, 0, blocked[0].reason)
        return SharedFields(n, header, sources, mixed_sources, info, extras, representation, shown, model_f, variant_f,
                            cards, bake_all, notes, cull_f, enabled_f, lod_f)

    # ------------------------------------------------------------------------------------------------ outliner
    def outliner_items(self) -> list:
        items = []
        scene = self.scene.name if self.is_cutscene else None
        for key in self._order:
            if not self._layer_on(self._base[key]):
                continue
            e = self.resolve(self._base[key])
            if e.source == "gameplay":
                mk = e.marker
                items.append(OutlinerItem(
                    key=key, label=e.label, kind=e.kind, source="gameplay", model_tag=e.model_tag, model_name=e.model_name,
                    bsps=(e.bsp,) if e.bsp is not None else (), bsp_names=(e.bsp_name,) if e.bsp_name else (),
                    override=None, shown_as="model", default_shown_as="model", card_state="", card_reason="", stale_card=False,
                    life=None, in_campaign=True, disabled=e.disabled,
                    group=(LAYER_TITLE.get(mk.layer, mk.layer), *mk.group) if mk else ("Gameplay",), badge=mk.text if mk else ""))
                continue
            status = self.card_status(e.model_tag, scene) if e.model_tag is not None else None
            life = self._lives.get(e.object_index) if e.source == "cutscene" else None
            if life is not None:
                bsps = tuple(life.bsps) or ((e.bsp,) if e.bsp is not None else ())
                span = (life.first_tick, life.last_tick if life.last_tick is not None else self.ticks)
                spans = self._spans(life)
            else:
                bsps = (e.bsp,) if e.bsp is not None else ((self.scene.bsp,) if self.scene.bsp is not None else ())
                span = None
                spans = ()
            names = self.catalog.bsp_names
            items.append(OutlinerItem(
                key=key, label=e.label, kind=e.kind, source=e.source, model_tag=e.model_tag, model_name=e.model_name,
                bsps=bsps, bsp_names=tuple(names[b] if 0 <= b < len(names) else str(b) for b in bsps),
                override=e.override, shown_as=e.shown_as, default_shown_as=e.default_shown_as,
                card_state=status.state if status else "", card_reason=status.reason if status else "",
                stale_card=bool(getattr(status, "stale", False)) if status else False, life=span,
                in_campaign=bool(getattr(e, "in_campaign", True)), script_created=bool(getattr(e, "script_created", False)),
                vehicle=cp.is_vehicle_model(e.model_name), spans=spans, cull_distance=e.cull_distance, disabled=e.disabled))
        return items

    def alive_keys(self) -> set:
        """Cutscene: keys alive at the playhead; level: every key."""
        if self._timeline is None:
            return set(self._order)
        return {k for k in self._order if self._alive_at(self._base[k].object_index)}

    def _alive_at(self, object_index, tick=None) -> bool:
        life = self._lives.get(object_index)
        if life is None:
            return False
        tick = self.tick if tick is None else tick
        return any(start <= tick and (end is None or tick < end) for start, end in life.spans)

    def _spans(self, life) -> tuple:
        """The real lives of an actor as (start, end), the scene end for a life that is never destroyed."""
        return tuple((a, self.ticks if b is None else b) for a, b in life.spans)

    def alive_plan(self, keys=None) -> dict:
        """Where the playhead stands against the cutscene actors in `keys` (default: the selection):
        alive = how many exist now, total = how many actors, next = earliest visible span start after the playhead (None if none),
        best = the span start where most of them exist together (ties: closest to the playhead; None if never visible),
        last_end = the last tick any of them exists."""
        keys = list(self.selection if keys is None else keys)
        lives = []
        for k in keys:
            e = self._base.get(k)
            life = self._lives.get(e.object_index) if e is not None and e.source == "cutscene" else None
            if life is not None:
                lives.append(life)
        out = {"alive": 0, "total": len(lives), "next": None, "best": None, "last_end": None}
        if not lives:
            return out
        tick = self.tick
        out["alive"] = sum(1 for lf in lives if self._alive_at(lf.object_index))
        spans = [sp for lf in lives for sp in self._spans(lf) if sp[1] > sp[0]]       # a zero-length span is never visible
        starts = [a for a, _ in spans if a > tick]
        out["next"] = min(starts) if starts else None
        out["last_end"] = max((b for _, b in spans), default=None)
        best = None
        for t in sorted({a for a, _ in spans}):
            n = sum(1 for lf in lives if self._alive_at(lf.object_index, t))
            rank = (-n, abs(t - tick), t)
            if best is None or rank < best[0]:
                best = (rank, t)
        out["best"] = best[1] if best else None
        return out

    def nearest_alive_tick(self, keys=None):
        """The tick to jump to so the selected actors can be seen. None when one of them exists already (the playhead stays), when
        nothing cutscene-like is selected, or when none of them is ever visible."""
        plan = self.alive_plan(keys)
        if not plan["total"] or plan["alive"]:
            return None
        return plan["best"]

    def alive_message(self, keys=None) -> str:
        """Why the selection is not drawn at the playhead, for the status bar ('' when it is, or when there is nothing to say)."""
        plan = self.alive_plan(keys)
        if not plan["total"] or plan["alive"]:
            return ""
        if plan["next"] is not None:
            return f"Not alive at tick {self.tick}; next at tick {plan['next']}"
        if plan["best"] is not None:
            return f"Not alive at tick {self.tick}; gone after tick {plan['last_end']}"
        return "Never visible in this cutscene"

    def _alive_text(self, keys, lives) -> str:
        """Details 'Alive' line: now / next / gone, then the real spans (an actor is rarely alive for all of first..last)."""
        plan = self.alive_plan(keys)
        if len(lives) == 1:
            if plan["alive"]:
                head = f"now (tick {self.tick})"
            elif plan["next"] is not None:
                head = f"not now, next at tick {plan['next']}"
            else:
                head = "not now, gone"
            return f"{head}; spans {span_text(self._spans(lives[0]))}"
        head = f"{plan['alive']} of {plan['total']} now"
        if not plan["alive"] and plan["next"] is not None:
            head += f", next at tick {plan['next']}"
        if plan["best"] is not None and plan["alive"] < plan["total"]:
            head += f"; most together at tick {plan['best']}"
        return head

    # ----------------------------------------------------------------------------------- issues and budget
    def issues(self) -> list:
        if self._issue_cache is None or self._issue_cache[0] != (self.revision, self.ctx_generation):
            try:
                found = cp.check_profile(self.profile, self.ctx)
            except Exception as error:   # noqa: BLE001 - e.g. an asset file vanished while the editor was open
                found = [cp.Issue(cp.ERROR, "check_failed", f"The profile check could not run: {error}", [])]
            self._issue_cache = ((self.revision, self.ctx_generation), found, None)
        return self._issue_cache[1]

    def budget(self) -> dict:
        self.issues()
        if self._issue_cache[2] is None:
            try:
                result = cp.estimate_budget(self.profile, ctx=self.ctx)
            except Exception as error:   # noqa: BLE001
                result = {"caps": {}, "scenes": [], "gameplay": [], "notes": [f"Budget estimate failed: {error}"]}
            self._issue_cache = (self._issue_cache[0], self._issue_cache[1], result)
        return self._issue_cache[2]

    def error_count(self) -> int:
        return sum(1 for i in self.issues() if i.severity == cp.ERROR)

    # ----------------------------------------------------------------------------------------------- versions
    @property
    def pinned_id(self):
        return self.store.project.get("build_version_id")

    @property
    def working_version_id(self):
        return self.store.project.get("working_version_id")

    def _pinned(self):
        if self._pinned_cache is None:
            try:
                self._pinned_cache = (self.store.build_profile(), "")
            except Exception as error:   # noqa: BLE001 - stale / unreadable pin
                self._pinned_cache = (None, str(error))
        return self._pinned_cache

    @property
    def pinned_profile(self):
        return self._pinned()[0]

    @property
    def pinned_problem(self) -> str:
        return self._pinned()[1]

    @property
    def dirty_vs_pinned(self) -> bool:
        """Working copy differs from the version the next build uses."""
        pinned = self.pinned_profile
        return profile_content(self.profile) != profile_content(pinned)

    def _saved_profile(self):
        pid = self.working_version_id
        if self._saved_cache is None or self._saved_cache[0] != pid:
            try:
                self._saved_cache = (pid, self.store.load_version(pid) if pid else None)
            except Exception:   # noqa: BLE001
                self._saved_cache = (pid, None)
        return self._saved_cache[1]

    @property
    def modified_since_saved(self) -> bool:
        """Working copy differs from the saved version it was loaded from."""
        saved = self._saved_profile()
        return profile_content(self.profile) != profile_content(saved)

    def profile_status(self):
        """('current'|'legacy'|'accepted'|'stale', reasons) of the working copy against the scenario."""
        return self.store.status(self.profile)

    def versions(self) -> list:
        out = []
        for v in self.store.versions():
            out.append(VersionInfo(v["id"], v["name"], v["status"], v["reasons"], v["id"] == self.pinned_id,
                                   v["id"] == self.working_version_id))
        return out

    def working_name(self) -> str:
        for v in self.store.project.get("versions", []):
            if v["id"] == self.working_version_id:
                return v["name"]
        return self.profile.get("name") or "Working copy"

    def save_version(self, name: str) -> VersionInfo:
        saved = self.store.save_as_version(name, self.profile)
        self.profile = copy.deepcopy(saved)
        self._saved_cache = None
        self._pinned_cache = None
        self._emit("versions")
        return next(v for v in self.versions() if v.id == saved["id"])

    def load_version(self, profile_id: str):
        loaded = self.store.activate_version(profile_id)
        self._replace_profile(f"Load version {self.working_name()}", loaded)

    def reset_defaults(self):
        fresh = self.store.reset_defaults()
        self._replace_profile("Reset to source defaults", fresh)

    def pin_version(self, profile_id: str):
        self.store.mark_build_version(profile_id)
        self._pinned_cache = None
        self._emit("versions")

    def save_and_pin(self, name: str) -> VersionInfo:
        info = self.save_version(name)
        self.pin_version(info.id)
        return self.versions_by_id()[info.id]

    def versions_by_id(self) -> dict:
        return {v.id: v for v in self.versions()}

    def restamp_working(self):
        """Review step for an 'accepted'/legacy profile: stamp the current fingerprint when every key still matches."""
        new, problems = self.store.restamp(self.profile)
        if not problems:
            self.profile = new
            self._bump([])
        return problems
