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
Card (profile 'card'). Never a 4th state. The window shows them in plain words (REP_PLAIN: Automatic / 3D model / Flat picture).
Detail (set_lod): Auto (no 'lod' key), High ('high'), Low ('low') on cutscene actors, AI spawns and placements of every model
kind that has two detail levels; hero models and cutscene movie stars always draw their high version (src/level.c draw_models).
Remove from game (can_delete / delete / restore): the profile 'disabled' flag of placements and AI spawns, with plain refusals
for what the mission scripts or cutscenes need.
Hide in cutscene (set_cutscene_hidden): the profile 'cutscene_hidden' flag of cutscene actors and placements. A cutscene does
not draw it (the object still exists); gameplay still draws a placement. A cutscene's static props are clickable for this.
A placement a cutscene creates by its scenario object name (casket_1 in x10) is that cutscene's actor there: its hide shows and
sets the actor rows too (cutscene_twins), so the Props panel and the cutscene agree.

Runtime policy these overrides feed (tools/assets/cutscene_baking.py, src/impostor.c, src/level.c): Default is the model
for every kind, vehicles included (OpenCE; Halo-64 draws vehicles as models too); a Card request that cannot be satisfied
degrades to the model at runtime instead of aborting.
"""
from __future__ import annotations

import copy
import json
import math
import time
import uuid
from dataclasses import dataclass, field, replace
from pathlib import Path

from . import ensure_asset_tools

ensure_asset_tools()
import cutscene_profiles as cp  # noqa: E402

from . import readout  # noqa: E402
from . import camera_edit as CE  # noqa: E402
from . import charlod  # noqa: E402
from .catalog import context_entities  # noqa: E402
from .gameplay import LAYERS, LAYER_TITLE, pickup_kind  # noqa: E402
from . import mpstarts as MS  # noqa: E402

REP_LABEL = {None: "Default", "mesh": "Model", "card": "Card"}
REP_PLAIN = {None: "Automatic", "mesh": "3D model", "card": "Flat picture (card)"}
REP_IDS = {"default": None, "model": "mesh", "card": "card"}
LOD_LABEL = {None: "Auto", "high": "High", "low": "Low"}
LOD_PLAIN = {None: "Automatic", "high": "Always high", "low": "Always low"}
HERO_PLAIN = {None: "Automatic", "on": "Always a hero", "off": "Never a hero"}
HERO_IDS = {"auto": None, "on": "on", "off": "off"}   # the combo's ids -> the profile value
LIGHT_MASK_NOTE = ("Tick what this light shines on. Untick a kind and the light leaves it alone (characters, vehicles, scenery and machines, weapons and pickups, the level itself). "
                   "Everything ticked is the default: nothing changes. Needs a lights rebake.")
LIGHT_MASK_LABELS = {"characters": "Characters", "vehicles": "Vehicles", "scenery": "Scenery and machines", "pickups": "Weapons and pickups", "level": "The level"}   # = cp.LIGHT_CLASSES
LIGHT_KINDS = ("scenery", "machine", "control", "light_fixture")   # tools/assets/export_dynamic_lights.py LIGHT_KINDS: the placement kinds that can own a light
LIGHTS_PLAIN = {None: "Automatic", "off": "Off"}       # Dynamic lights (#318): Automatic = lit by nearby lights; no default by name, she picks the characters
LIGHTS_IDS = {"auto": None, "off": "off"}
LIGHTS_NOTE = ("Automatic: lit by nearby lights. Off: this one keeps the room's glow only, no moving light on it. Uses less CPU. Select several characters (Ctrl or Shift in the list) "
               "to set them together.")
LOD_IDS = {"auto": None, "high": "high", "low": "low"}
# src/level.c HERO_MODELS: these keep their high version whatever the editor says (tests pin the list against level.c)
HERO_MODELS = ("characters\\cortana\\cortana", "characters\\cortana\\halo_enhanced\\halo_enhanced", "characters\\captain\\captain", "characters\\cyborg\\cyborg",
               "scenery\\halo\\halo")
ACTOR_LOW_DISTANCE = 12.0        # src/level.c ACTOR_LOW_DISTANCE: Automatic lowers a character past this (wu)
WU_METERS = 3.048                # one Halo world unit is 10 feet
HERO_TEXT = "The game always shows heroes in full detail."
SINGLE_LOD_TEXT = "This model has only one detail level."
TIER_NAMES = ("super low", "low", "medium", "high", "super high")   # the model detail tiers the Detail list shows (Catalog.model_tiers)
CUTSCENE_REMOVE_TEXT = "Cutscene people can't be removed - make them a flat picture or change their model."
MARKER_REMOVE_TEXT = "Can't remove: triggers, script events and start points belong to the mission script."
DEVICE_REMOVE_TEXT = {"machine": "Can't remove: doors, lifts and tubes are game devices the scripts rely on. Use 'Draw: off' to hide one.",
                      "control": "Can't remove: the mission script uses this switch."}
NEVER_PLACED_TEXT = "OpenCE never places this object (not automatic, no script creates it): removing it changes nothing in the game"
NOT_IN_CAMPAIGN_TEXT = "no effect in the campaign (the campaign never loads this kind of row)"
OFFSET_DEVICE_TEXT = "Can't move: doors and switches bind to their place and the mission script addresses them by name."
OFFSET_NAMED_TEXT = "Can't move: the mission script finds this object by its name and place."
OFFSET_NOTE = {("gameplay",): "Moves where the AI spawn starts (the game rebuilds with it). Its patrol route and facing stay.",
               ("cutscene", "gameplay"): "Cutscene people move in cutscenes only; an AI spawn moves where it starts in the game.",
               ("gameplay", "placement"): "Level objects move everywhere; an AI spawn moves where it starts (its patrol route stays).",
               ("cutscene", "gameplay", "placement"): "Cutscene people move in cutscenes only; level objects and AI spawns move in the game too.",
               ("cutscene",): "Moves it in cutscenes only. Anything attached to it moves with it.",
               ("placement",): "Moves it everywhere, in the game and in cutscenes. Doors, switches and objects the mission script names can't be moved.",
               ("cutscene", "placement"): "Cutscene people move in cutscenes only; level objects move in the game too."}
HIDDEN_TEXT = {"cutscene": "Hidden in cutscene: it still moves, talks and carries what is attached to it, but is not drawn.",
               "placement": "Hidden in cutscenes: no cutscene draws it (the game still does)."}
_HIDE_SAVES = " If nothing else drawn there uses its model, its textures stay out of video memory."
HERO_NOTE = ("The WORLD SERIES and CALIBUR shadow volumes go to a short list of people: the Chief, Keyes, Johnson and the pilot, engineer or crew who speak. "
             "Always a hero adds this one (an enemy or an extra too), never removes it. Each volume costs the Dreamcast triangles, so a crowd of heroes drops the farthest ones.")
HIDE_NOTE = {("cutscene",): HIDDEN_TEXT["cutscene"] + _HIDE_SAVES,
             ("placement",): HIDDEN_TEXT["placement"] + _HIDE_SAVES,
             ("cutscene", "placement"): "Hidden things are not drawn in cutscenes; the game still draws level objects." + _HIDE_SAVES}
# Outliner categories, in the order they are listed
CATEGORIES = ("People", "Enemies & allies", "Vehicles", "Doors & switches", "Props", "Weapons & pickups", "Lights", "Triggers",
              "Script events", "Start points", "Skull places", "Multiplayer starts")
KIND_CATEGORY = {"biped": "People", "vehicle": "Vehicles", "machine": "Doors & switches", "control": "Doors & switches",
                 "scenery": "Props", "equipment": "Weapons & pickups", "weapon": "Weapons & pickups", "light_fixture": "Lights"}
LAYER_CATEGORY = {"encounters": "Enemies & allies", "triggers": "Triggers", "events": "Script events", "doors": "Doors & switches",
                  "starts": "Start points", "skulls": "Skull places", "mpstarts": "Multiplayer starts"}
FACTION_TITLE = {"covenant": "Enemies (Covenant)", "human": "Allies (humans)", "neutral": "Others"}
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


def _row_hero(row) -> "str | None":
    """A profile row's Hero shadow choice (None = the rules); a value the validator would reject reads as the rules."""
    try:
        return cp.normalize_hero((row or {}).get("hero"))
    except (TypeError, ValueError):
        return None


def _row_lights(row) -> "str | None":
    """A profile row's Dynamic lights choice (None = Automatic); a value the validator would reject reads as Automatic."""
    try:
        return cp.normalize_dynamic_lights((row or {}).get("dynamic_lights"))
    except (TypeError, ValueError):
        return None


def _row_lod(row) -> "str | None":
    """A profile row's character LOD (None = Auto); a value the validator would reject reads as Auto."""
    try:
        return cp.normalize_lod((row or {}).get("lod"))
    except (TypeError, ValueError):
        return None


def is_character_model(name) -> bool:
    """Models under characters\\ : the ones the runtime character LOD rule applies to (src/level.c model_t.character)."""
    return str(name or "").startswith("characters\\")


def is_hero_model(name) -> bool:
    """src/level.c HERO_MODELS: always drawn in their high version (the editor's detail choice does not change them)."""
    return str(name or "") in HERO_MODELS


def wu_to_m(wu) -> float:
    return float(wu) * WU_METERS


def m_to_wu(meters) -> float:
    return float(meters) / WU_METERS


def nice_model(name) -> str:
    """'characters\\crewman\\crewman' -> 'Crewman' (the short name, first letter up, underscores as spaces)."""
    short = short_name(name).replace("_", " ").strip()
    return short[:1].upper() + short[1:] if short else ""


def plain_name(e) -> str:
    """The Outliner / status name of an entity in plain words, the scenario's own name in brackets:
    'Crewman (crew_panic_1)', 'Crate #12', 'Grunt (cryo/grunts) #3'. Triggers, events and start points keep their label."""
    nice = nice_model(e.model_name)
    if e.source == "gameplay":
        mk = e.marker
        if mk is not None and mk.spawn_id is not None:
            return f"{nice or 'Unit'} ({mk.encounter}/{mk.squad}) #{mk.spawn_id}"
        return e.label
    if not nice:
        return e.label
    short = short_name(e.model_name)
    if e.source == "placement" and e.label.startswith(short + " #"):
        return nice + e.label[len(short):]
    return f"{nice} ({e.label})" if e.label and e.label != short else nice


def category_of(e) -> str:
    """The plain Outliner category of an entity (CATEGORIES)."""
    if e.source == "gameplay":
        return LAYER_CATEGORY.get(e.marker.layer, "Script events") if e.marker is not None else "Script events"
    return KIND_CATEGORY.get(e.kind, "Props")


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
    notes: list
    cull: Field = field(default_factory=lambda: Field(False))      # placements: draw distance override (wu, None = Default, MIXED)
    enabled: Field = field(default_factory=lambda: Field(False))   # placements / spawns: in the game (True/False/MIXED)
    lod: Field = field(default_factory=lambda: Field(False))       # detail: None Auto / 'high' / 'low' / MIXED (disabled: why not)
    hidden: Field = field(default_factory=lambda: Field(False))    # actors / placements: hidden in cutscenes (True/False/MIXED)
    offset: Field = field(default_factory=lambda: Field(False))    # actors / placements: ((dx, dy, dz, yaw) per axis or MIXED) in wu / degrees
    hero: Field = field(default_factory=lambda: Field(False))      # cutscene actors: Hero shadow None rules / 'on' / 'off' / MIXED (disabled: why not)
    halo: Field = field(default_factory=lambda: Field(False))      # placements: glow disc dict (see cp.normalize_halo) or None, or MIXED
    nodraw: Field = field(default_factory=lambda: Field(False))    # placements: 'Draw: off (still in game)' (True/False/MIXED)
    lights: Field = field(default_factory=lambda: Field(False))    # cutscene actors: Dynamic lights None Automatic / 'off' / MIXED (disabled: why not)
    lightmask: Field = field(default_factory=lambda: Field(False)) # placements that own a light (#299): {class: True (shines on it) / False / MIXED} over cp.LIGHT_CLASSES
    lod_tiers: tuple = ()            # ((tier name, 'all' | 'some' | 'none'), ...) for TIER_NAMES over the selection's models; () unknown

    @property
    def visible_controls(self) -> set:
        names = set()
        if self.offset.visible:
            names.add("offset")
        if self.hidden.visible:
            names.add("hidden")
        if self.nodraw.visible:
            names.add("nodraw")
        if self.hero.visible:
            names.add("hero")
        if self.lights.visible:
            names.add("lights")
        if self.lightmask.visible:
            names.add("lightmask")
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
    disabled: bool = False           # placements / spawns: removed from the game (left out of the Dreamcast build)
    group: tuple = ()                # Outliner path: (category, ...) - see EditorState.outliner_items
    badge: str = ""                  # gameplay: SPAWN / TRIGGER / EVENT / DOOR / START (the 'Shown as' column)
    display: str = ""                # plain name ('Crewman (crew_a)'); label stays the scenario's own name
    category: str = ""               # CATEGORIES
    script_use: str = ""             # why a mission script or cutscene needs it ('' = nothing known)
    lod: "str | None" = None         # the detail choice (None Automatic)
    cutscene_hidden: bool = False    # actors / placements: 'Hide in cutscene' (a cutscene does not draw it)
    draw_off: bool = False           # placements: 'Draw: off (still in game)'
    light_mask: tuple = ()           # placements that own a light (#299): the classes its light does NOT affect (cp.LIGHT_CLASSES names), () = every class
    hero: "str | None" = None        # cutscene actors: the Hero shadow choice (None the rules, 'on', 'off')
    lights: "str | None" = None      # cutscene actors: Dynamic lights (None Automatic, 'off')

    @property
    def model_short(self) -> str:
        return short_name(self.model_name) or "(no model)"

    @property
    def card_missing(self) -> bool:
        return bool(self.card_state) and self.card_state != cp.READY

    @property
    def badges(self) -> list:
        """Plain badges for the Outliner: Removed, Script uses it, Not in campaign."""
        out = []
        if self.disabled:
            out.append("Removed")
        if self.cutscene_hidden:
            out.append("Hidden in cutscene")
        if self.draw_off:
            out.append("Not drawn")
        if self.script_use:
            out.append("Script uses it")
        if self.source == "placement" and not self.in_campaign:
            out.append("Not in campaign")
        return out

    @property
    def tooltip(self) -> str:
        lines = [f"{self.display or self.label}  -  {self.category or self.kind}", f"Scenario name: {self.label}  [{self.key}]",
                 f"Model: {self.model_name or '(none)'}"]
        if self.source != "gameplay":
            lines.append(f"Shown as: {'a flat picture (card)' if self.shown_as == 'card' else 'a 3D model'}"
                         f" ({REP_PLAIN[self.override]})")
        if self.card_state and self.card_state != cp.READY and self.override == "card":
            lines.append(f"Card: {STATE_TEXT.get(self.card_state, self.card_state)}" +
                         (f" - {self.card_reason}" if self.card_reason else ""))
        if self.source == "placement" and not self.in_campaign:
            lines.append("Not in the campaign: the campaign never loads level rows of this kind "
                         f"({self.kind}, src/level.c load_models), so it is never drawn there.")
        if self.script_use:
            lines.append(f"Script uses it: {self.script_use}.")
        if self.disabled and self.source == "gameplay":
            lines.append("Removed from the game: this squad member is left out (scripts see it as never placed). Edit > Put back.")
        elif self.disabled:
            lines.append("Removed from the game: it is left out of the Dreamcast build. Edit > Put back.")
        if self.draw_off:
            lines.append("NOT DRAWN: still in the game (collision, doors, scripts), but the game never draws it. A cutscene still does.")
        if self.cutscene_hidden:
            lines.append(HIDDEN_TEXT[self.source])
        elif self.cull_distance is not None:
            lines.append(f"Visible up to {wu_to_m(self.cull_distance):.0f} m ({self.cull_distance:g} world units).")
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
    categories: frozenset = frozenset()      # empty = all (the category chips)
    removed: bool = False                    # only what was removed from the game

    @property
    def active(self) -> bool:
        return bool(self.text.strip() or self.kinds or self.shown_as or self.has_override or self.card_missing or
                    self.categories or self.removed)


def filter_items(items, flt: OutlinerFilter):
    """Outliner filter: all words of the search text must appear in the plain name, label, category, model name, kind or key."""
    words = flt.text.lower().split()
    out = []
    for item in items:
        if flt.kinds and item.kind not in flt.kinds:
            continue
        if flt.categories and item.category not in flt.categories:
            continue
        if flt.removed and not item.disabled:
            continue
        if flt.shown_as and item.shown_as != flt.shown_as:
            continue
        if flt.has_override and item.override is None:
            continue
        if flt.card_missing and not item.card_missing:
            continue
        if words:
            hay = f"{item.display} {item.label} {item.category} {item.model_name} {item.kind} {item.key}".lower()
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


CONTENT_PARTS = ("actors", "placements", "spawns", "cameras", "camera_inserts", "mp_starts")   # a camera edit is an edit like any other (#319): it must show as unsaved


def profile_content(profile) -> tuple:
    """Canonical comparable content of a profile: its override rows only (not ids, names, fingerprints). Spawn rows count too
    (a disabled or re-modelled AI spawn is an edit like any other)."""
    if not profile:
        return tuple(() for _ in range(len(CONTENT_PARTS) + 1))
    up = cp.upgrade_profile(profile)
    return tuple(tuple(sorted(json.dumps(r, sort_keys=True) for r in up.get(part, []) if isinstance(r, dict)))
                 for part in CONTENT_PARTS) + (((json.dumps(up["character_lod_distance"]),) if "character_lod_distance" in up else ()),)   # #321: the one universal LOD distance counts too


@dataclass
class RemovePlan:
    """What 'Remove from game' would do with a selection, before anything is written (EditorState.can_delete)."""
    keys: list = field(default_factory=list)         # removable straight away
    ask: list = field(default_factory=list)          # [(key, why)] removable after 'A mission script uses this - remove anyway?'
    refused: list = field(default_factory=list)      # [(key, plain reason)]
    notes: list = field(default_factory=list)        # [(key, remark)] removable, with a remark ('no effect in the campaign')
    already: list = field(default_factory=list)      # already removed

    @property
    def removable(self) -> list:
        return [*self.keys, *(k for k, _ in self.ask)]

    @property
    def refusal_text(self) -> str:
        return " ".join(dict.fromkeys(r for _, r in self.refused))


def scene_list(catalog) -> list:
    """'Level: a10a' ... 'Level: x10hangar' (placements) then 'Cutscene: x10/x20/x30'."""
    out = [SceneRef(f"level:{name}", "level", name, f"Level: {name}", i) for i, name in enumerate(catalog.bsp_names)]
    out += [SceneRef(f"cutscene:{name}", "cutscene", name, f"Cutscene: {name}") for name in catalog.scenes]
    return out


# --------------------------------------------------------------------------------------------------------- the state
class EditorState:
    def __init__(self, catalog, store=None, ctx=None, *, autosave=True, project_dir=None, clock=None, recommended=True):
        self.catalog = catalog
        self.assets = Path(catalog.paths.assets)
        self.project_dir = Path(project_dir) if project_dir else Path(catalog.paths.profiles)
        self.store = store or cp.ProfileStore(self.assets, project_dir=self.project_dir, use_recommended=recommended)   # recommended: a NEW profile starts from Recommended Settings
        self.ctx = ctx or self._profile_context()
        self.autosave = autosave
        self._clock = clock or time.monotonic
        self._listeners = []
        self.last_error = ""
        self.load_notes = []
        self.revision = 0
        self.ctx_generation = 0
        self._undo, self._redo = [], []
        self._card_cache = {}
        self._rebake_cache = None
        self.move_checks = {}            # key -> (offset, [(code, text)]): what Move actor here found at the spot (#320)
        self._cam_cache = None
        self._issue_cache = None
        self._pinned_cache = None
        self._saved_cache = None
        self._movie_cache = {}           # scene -> object indices a cutscene makes a movie star (object_beautify)
        self._script_names = None        # object name -> why a mission script / cutscene needs it
        self._twin_names = None          # scenario object name -> the cutscene actor keys a cutscene creates under it
        self._lod_levels = {}            # model tag -> 1 | 2 detail levels
        self._model_tiers = {}           # model tag -> frozenset of TIER_NAMES
        self._halo_clipboard = None      # copy_halo's glow (dict or None = no glow); in memory only, never saved or undone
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
        self._mp_source_cache = None     # the map's unedited multiplayer starts (mpstarts.source_starts)
        self._mp_signature = None        # the mp_starts rows the scene's start entities were built from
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

    def _profile_context(self, object_models=None):
        """The profile context of this map.

        A Halo 2 map has no models.json or inventory.json: its prop models are passed in."""
        if not getattr(self.catalog, "is_h2", False):
            return cp.ProfileContext.from_assets(self.assets, object_models=object_models)
        return cp.ProfileContext(assets=self.assets, object_models=object_models, inventory={},
                                 model_rows=self.catalog.model_rows_json())

    def reload(self):
        """After a bake or a rebuild: drop every cache derived from assets_build and re-read the scene."""
        object_models = getattr(self.ctx, "object_models", None) if "object_models" in self.ctx.__dict__ else None
        self.ctx = self._profile_context(object_models)
        self.ctx_generation += 1
        self._card_cache.clear()
        self._issue_cache = None
        self._movie_cache.clear()
        self._script_names = None
        self._twin_names = None
        self._lod_levels.clear()
        self._model_tiers.clear()
        if hasattr(self.catalog, "reload"):
            self.catalog.reload()
        if self.scene is not None:
            self._enter_scene(self.scene)
        self._emit("reload")

    def refresh_gameplay(self):
        """Re-read the gameplay layers (the skull places changed on disk) without reopening the catalog files."""
        if hasattr(self.catalog, "_gameplay"):
            self.catalog._gameplay = None
        if self.scene is not None:
            self._enter_scene(self.scene)
        self._emit("reload")

    # ---------------------------------------------------------------------------------- multiplayer start points
    def mp_source(self) -> list:
        """The map's unedited multiplayer starts, read once."""
        if self._mp_source_cache is None:
            paths = self.catalog.paths
            self._mp_source_cache = MS.source_starts(paths.root, paths.map_id)
        return self._mp_source_cache

    def mp_rows(self) -> list:
        """The valid `mp_starts` rows of the working profile."""
        return MS.ms.rows_of(self.profile)

    def mp_views(self) -> list:
        """Every multiplayer start as the editor shows it (edits applied, removed ones flagged)."""
        return MS.view(self.mp_source(), self.mp_rows())

    def mp_start(self, key):
        """The StartView of an entity key, or None."""
        return next((v for v in self.mp_views() if v.key == key), None)

    def _mp_scene_entities(self, ref) -> list:
        """Start entities that belong to a level scene (a start with no valid BSP shows in every BSP)."""
        names = list(self.catalog.bsp_names)
        self._mp_signature = json.dumps(self.mp_rows(), sort_keys=True)
        out = []
        for e in MS.entities(self.mp_views(), names):
            if e.bsp is None or e.bsp == ref.bsp or len(names) == 1:
                out.append(e)
        return out

    def _sync_mp_entities(self):
        """Rebuild the start entities of the open level scene when the profile's start rows changed."""
        if self.scene is None or self.scene.kind != "level":
            return
        if json.dumps(self.mp_rows(), sort_keys=True) == self._mp_signature:
            return
        for key in [k for k in self._order if k.startswith(MS.KEY_PREFIX)]:
            self._base.pop(key, None)
        self._order = [k for k in self._order if not k.startswith(MS.KEY_PREFIX)]
        for e in self._mp_scene_entities(self.scene):
            self._base[e.key] = e
            self._order.append(e.key)
        self.selection = [k for k in self.selection if k in self._base]

    def _set_mp_rows(self, label, rows) -> bool:
        """Replace the profile's start rows as one undo step; False when nothing changed."""
        before = copy.deepcopy(self.profile)
        if rows:
            self.profile[MS.ms.PROFILE_KEY] = rows
        else:
            self.profile.pop(MS.ms.PROFILE_KEY, None)
        after = copy.deepcopy(self.profile)
        if before == after:
            return False
        self._undo.append(_Command(label, whole=(before, after), stamp=self._clock()))
        del self._undo[:-UNDO_LIMIT]
        self._redo.clear()
        self._bump([MS.KEY_PREFIX])
        return True

    def set_mp_start(self, key, **fields) -> bool:
        """Change fields (pos, facing, team, bsp, types) of one start."""
        if MS.parse_key(key) is None or self.mp_start(key) is None:
            return False
        rows = MS.with_fields(self.mp_rows(), self.mp_source(), key, **fields)
        return self._set_mp_rows("Edit multiplayer start", rows)

    def remove_mp_start(self, key) -> bool:
        """Take a start out of the game (an added start is deleted)."""
        if MS.parse_key(key) is None or self.mp_start(key) is None:
            return False
        return self._set_mp_rows("Remove multiplayer start", MS.with_removed(self.mp_rows(), self.mp_source(), key))

    def reset_mp_start(self, key) -> bool:
        """Forget every edit of a source start (puts a removed one back)."""
        if MS.parse_key(key) is None:
            return False
        return self._set_mp_rows("Reset multiplayer start", MS.with_reset(self.mp_rows(), key))

    def add_mp_start(self, pos, bsp=0, facing=0.0):
        """Add a start at `pos`; returns its key."""
        rows = MS.with_added(self.mp_rows(), pos, facing=facing, bsp=bsp)
        if not self._set_mp_rows("Add multiplayer start", rows):
            return None
        added = sum(1 for r in rows if "index" not in r)
        return f"{MS.KEY_PREFIX}{MS.NEW_PREFIX}{added - 1}"

    def _bump(self, keys=()):
        self.revision += 1
        self._issue_cache = None
        self._sync_mp_entities()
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
        self._cam_cache = None
        if ref.kind == "level":
            ents = list(self.catalog.placements(ref.bsp))
            gameplay = getattr(self.catalog, "gameplay", None)
            if gameplay is not None:
                ents += list(gameplay(ref.bsp))
            ents += self._mp_scene_entities(ref)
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

    # ------------------------------------------------------------------------------------------------- camera keyframes (#319 B)
    def _scene_camera_rows(self):
        name = self.scene.name if self.scene is not None else None
        return ([r for r in self.profile.get("cameras", []) if r.get("scene") == name], [r for r in self.profile.get("camera_inserts", []) if r.get("scene") == name])

    def source_camera_keys(self) -> list:
        """The scene's unedited camera keys (radians): the report the last bake wrote (source_cameras), else the bin's own cameras (originals_known False)."""
        if self._timeline is None or self.scene is None:
            return []
        got = self.catalog.source_cameras(self.scene.name) if hasattr(self.catalog, "source_cameras") else None
        return got if got is not None else CE.source_from_events(self._timeline.raw_events)

    @property
    def camera_originals_known(self) -> bool:
        return bool(self._timeline is not None and self.scene is not None and hasattr(self.catalog, "source_cameras") and self.catalog.source_cameras(self.scene.name) is not None)

    def _effective_timeline(self):
        tl = self._timeline
        if tl is None:
            return None
        rows, inserts = self._scene_camera_rows()
        if not rows and not inserts:
            return tl
        sig = (self.scene.name, json.dumps([rows, inserts], sort_keys=True))
        hit = self._cam_cache
        if hit is not None and hit[0] == sig and hit[2] is tl:
            return hit[1]
        cameras, _report = CE.effective(self.source_camera_keys(), self.profile, self.scene.name, tl.ticks)
        eff = tl.with_cameras(cameras)
        self._cam_cache = (sig, eff, tl)
        return eff

    def camera_views(self) -> list:
        """camera_edit.KeyView rows of the scene: the source keys with their edits, deleted keys, new keys."""
        if self._timeline is None:
            return []
        return CE.key_views(self.source_camera_keys(), self.profile, self.scene.name)

    def camera_subjects(self, tick):
        """[(label, world point)]: the actors alive at `tick` a shot frames (people and vehicles, not scenery); a mid-body point."""
        if self._timeline is None:
            return []
        out = []
        for e in self._timeline.entities_at(min(max(0.0, float(tick)), float(self._timeline.ticks))):
            if e.source == "cutscene" and not e.context and e.kind in ("biped", "vehicle", "unit") and e.model_tag is not None:
                out.append((e.label or e.key, (e.position[0], e.position[1], e.position[2] + 0.3)))
        return out

    def camera_map_id(self):
        return getattr(getattr(self.catalog, "paths", None), "map_id", None)

    def _camera_check(self, source, edited, *, is_new=False, deleted=False):
        arrive = edited["tick"] + max(0.0, edited["duration"])
        return CE.shot_check(source, edited, self.camera_subjects(arrive), critical=CE.is_critical(self.camera_map_id(), self.scene.name), is_new=is_new, deleted=deleted)

    def edit_camera_key(self, index, fields=None, *, deleted=None, label="Edit camera key") -> "CE.Check | None":
        """Change one SOURCE camera key (profile `cameras` row): `fields` = the fields to set (degrees / wu / ticks; those equal to the source are dropped), `deleted` True / False,
        both None = no change. Runs Scholar's 'not the same shot' check on the result and stores needs_lead on the row (an earlier Lead approval is cleared by any further edit).
        Returns the Check, or None when nothing changed or the key is not editable (relative camera)."""
        views = {v.index: v for v in self.camera_views() if v.index is not None}
        view = views.get(int(index))
        if view is None or view.relative:
            return None
        row = dict(view.row or {})
        keep = {k: row[k] for k in cp.CAMERA_FIELDS if k in row}
        keep.update(fields or {})
        src = view.source
        norm = cp.normalize_camera_fields(keep)
        rounded = cp.normalize_camera_fields({k: src[k] for k in cp.CAMERA_FIELDS})     # the source as the form shows it (0.01 wu / degree, 0.1 fov): a form value equal to it is no edit (#324)
        norm = {k: v for k, v in norm.items() if (tuple(v) if k == "eye" else v) not in ((tuple(src[k]) if k == "eye" else src[k]), (tuple(rounded[k]) if k == "eye" else rounded[k]))}
        is_deleted = bool(row.get("deleted")) if deleted is None else bool(deleted)
        if row and norm == {k: row[k] for k in cp.CAMERA_FIELDS if k in row} and is_deleted == bool(row.get("deleted")):
            return None     # #324: the same numbers again (Apply values after Set from this view): no edit, so Lead's approval and the undo stack stay as they are
        edited = {k: (list(src[k]) if k == "eye" else src[k]) for k in cp.CAMERA_FIELDS}
        edited.update(norm)
        check = self._camera_check(src, edited, deleted=is_deleted)
        new = copy.deepcopy(self.profile)
        cp.set_camera_override(new, self.scene.name, int(index), src["tick"], norm, deleted=is_deleted, needs_lead=not check.same_shot, lead_ok=False)
        return check if self._commit_cameras(label, new) else None

    def camera_key_state(self, index=None, row_id=None):
        """The CameraState a key stands for (its own eye / look / fov at its tick, radians), edits included: what 'look through this key' shows (#324). The timeline sampled at the key's
        arrive tick is not that pose when the next key cuts the sweep short or the sweep has not finished. None for a deleted or relative key, or when it is not found."""
        from .timeline import CameraState
        for v in self.camera_views():
            if (index is not None and v.index == int(index)) or (row_id is not None and (v.row or {}).get("id") == row_id and v.index is None):
                if v.deleted or v.relative:
                    return None
                return CameraState(tuple(float(x) for x in v.eye), math.radians(v.yaw), math.radians(v.pitch), math.radians(v.roll), math.radians(v.fov), int(v.bsp), float(v.tick))
        return None

    def camera_key_frames(self, index):
        """#325: the first and last frame of a camera key, a namespace(start, end, start_tick, end_tick, cut_short_by) or None (deleted, relative, unknown key). start = the shot camera at the key's
        tick (a move begins from the PREVIOUS pose, a cut is the key itself); end = the key's own pose at tick + move length (clamped to the scene's end). cut_short_by = the tick of the next
        key when it starts before the move arrives (the move never reaches its pose in the game), else None. Edits included."""
        from types import SimpleNamespace
        view = next((v for v in self.camera_views() if v.index is not None and v.index == int(index)), None)
        end = self.camera_key_state(index)
        if view is None or end is None:
            return None
        tl = self.timeline
        end_tick = int(min(float(view.arrive), float(self.ticks)))
        later = [c.tick for c in tl.camera_events if c.tick > view.tick]
        cut = min(later) if later and min(later) < view.arrive else None
        return SimpleNamespace(start=tl.camera_at(int(view.tick)), end=end, start_tick=int(view.tick), end_tick=end_tick, cut_short_by=cut)

    def reset_camera_key(self, index) -> bool:
        new = copy.deepcopy(self.profile)
        cp.clear_camera_override(new, self.scene.name, int(index))
        return self._commit_cameras("Reset camera key", new)

    def reset_scene_cameras(self) -> bool:
        new = copy.deepcopy(self.profile)
        new["cameras"] = [r for r in new.get("cameras", []) if r.get("scene") != self.scene.name]
        new["camera_inserts"] = [r for r in new.get("camera_inserts", []) if r.get("scene") != self.scene.name]
        for name in ("cameras", "camera_inserts"):
            if not new[name]:
                new.pop(name)
        return self._commit_cameras("Reset the scene's cameras", new)

    def insert_camera_key(self, tick, bsp, fields) -> "CE.Check":
        """A new camera key (all of eye / yaw / pitch / roll / fov / duration). Judged by Scholar's rule: a new cut is 'not the same shot' and waits for Lead."""
        values = cp.normalize_camera_fields({**fields, "tick": tick})
        check = self._camera_check(None, {k: values[k] for k in cp.CAMERA_FIELDS}, is_new=True)
        new = copy.deepcopy(self.profile)
        row = cp.add_camera_insert(new, self.scene.name, int(tick), int(bsp), fields, needs_lead=not check.same_shot)
        row["id"] = uuid.uuid4().hex[:8]
        self._commit_cameras("Insert camera key", new)
        return check

    def edit_inserted_camera(self, row_id, fields) -> "CE.Check | None":
        new = copy.deepcopy(self.profile)
        row = next((r for r in new.get("camera_inserts", []) if r.get("id") == row_id), None)
        if row is None:
            return None
        values = cp.normalize_camera_fields({**{k: row[k] for k in cp.CAMERA_FIELDS if k in row}, **fields})
        row.update(values)
        check = self._camera_check(None, {k: row[k] for k in cp.CAMERA_FIELDS}, is_new=True)
        row.pop("lead_ok", None)
        if check.same_shot:
            row.pop("needs_lead", None)
        else:
            row["needs_lead"] = True
        return check if self._commit_cameras("Edit new camera key", new) else None

    def remove_inserted_camera(self, row_id) -> bool:
        new = copy.deepcopy(self.profile)
        rows = [r for r in new.get("camera_inserts", []) if r.get("id") != row_id]
        if len(rows) == len(new.get("camera_inserts", [])):
            return False
        if rows:
            new["camera_inserts"] = rows
        else:
            new.pop("camera_inserts", None)
        return self._commit_cameras("Remove new camera key", new)

    def approve_camera_key(self, index=None, row_id=None, on=True) -> bool:
        """Lead's clearance of a 'not the same shot' key (profile `lead_ok`): the bake applies it from then on. Any later edit of the key clears it again."""
        new = copy.deepcopy(self.profile)
        scene = self.scene.name
        rows = [r for r in new.get("cameras", []) if r.get("scene") == scene and index is not None and int(r.get("index", -1)) == int(index)]
        rows += [r for r in new.get("camera_inserts", []) if row_id is not None and r.get("id") == row_id]
        if not rows or not rows[0].get("needs_lead"):
            return False
        if on:
            rows[0]["lead_ok"] = True
        else:
            rows[0].pop("lead_ok", None)
        return self._commit_cameras("Lead approves a camera key" if on else "Withdraw Lead's approval", new)

    def _commit_cameras(self, label, new_profile) -> bool:
        if (new_profile.get("cameras"), new_profile.get("camera_inserts")) == (self.profile.get("cameras"), self.profile.get("camera_inserts")):
            return False
        self._replace_profile(label, new_profile)
        self._cam_cache = None
        if self.autosave:
            self._autosave()
        return True

    def character_lod_distance(self) -> float:
        """The universal character LOD distance in wu (profile `character_lod_distance`; the game's 12 when absent): the Automatic detail preview and the bake use it (#321)."""
        try:
            return cp.normalize_character_lod_distance(self.profile.get("character_lod_distance")) or charlod.DEFAULT_DISTANCE
        except ValueError:
            return charlod.DEFAULT_DISTANCE

    def set_character_lod_distance(self, value) -> bool:
        """Set the ONE character LOD distance (wu; None / 0 = back to the default). ValueError for a bad value. One whole-profile undo step; False when nothing changed."""
        v = cp.normalize_character_lod_distance(value)
        if (self.profile.get("character_lod_distance") or None) == v:
            return False
        new = copy.deepcopy(self.profile)
        if v is None:
            new.pop("character_lod_distance", None)
        else:
            new["character_lod_distance"] = v
        self._replace_profile("Character LOD distance" if v is not None else "Reset the character LOD distance", new)
        if self.autosave:
            self._autosave()
        return True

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
        """The scene's timeline WITH the profile's camera edits (#319); the actors and everything else are the source timeline's."""
        return self._effective_timeline()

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
        return self.timeline.bsp_at(self.tick) if self._timeline is not None else self.scene.bsp

    def camera_at_tick(self):
        return self.timeline.camera_at(self.tick) if self._timeline is not None else None

    def bsp_markers(self) -> list:
        return [t for t, _ in self.timeline.bsp_events] if self._timeline is not None else []

    def camera_markers(self) -> list:
        return [e.tick for e in self._timeline.camera_events] if self._timeline is not None else []

    # ----------------------------------------------------------------------------------------------- entities
    def resolve(self, entity):
        """A copy of `entity` with the profile applied: .override, and (cutscenes) the swapped model and variant."""
        e = replace(entity)
        row = self._row(e.key)
        e.override = cp.normalize_representation(row.get("representation")) if row else None
        e.lod = _row_lod(row)
        e.hero = _row_hero(row) if e.source == "cutscene" else None
        e.lights = _row_lights(row) if e.source == "cutscene" else None
        e.cutscene_hidden = bool(row.get("cutscene_hidden")) if row and e.source != "gameplay" else False
        e.draw_off = bool(row.get("draw_off")) if row and e.source == "placement" else False
        e.light_mask = tuple(cp.row_light_mask(row) or ()) if row and e.source == "placement" else ()
        if e.source == "placement" and not e.cutscene_hidden:
            e.cutscene_hidden = any(self._row(k).get("cutscene_hidden") for k in self.cutscene_twins(e))
        if row and e.source == "gameplay" and e.marker is not None and e.marker.spawn_id is not None:
            e.offset = cp.row_offset(row)[0]
            if any(e.offset):     # an AI spawn: the start moves, its patrol points and facing stay (convert_campaign.apply_spawn_offsets)
                e.position = tuple(float(p) + d for p, d in zip(e.position, e.offset))
        if row and e.source != "gameplay":
            e.offset, e.yaw_offset = cp.row_offset(row)
            if any(e.offset) or e.yaw_offset:     # the drawn pose, as src/level.c adds it; the unresolved entity keeps the scenario pose
                e.position = tuple(float(p) + d for p, d in zip(e.position, e.offset))
                e.rotation = (float(e.rotation[0]) + math.radians(e.yaw_offset), *e.rotation[1:])
        e.halo = cp.row_halo(row) if row and e.source == "placement" else None
        if e.source == "placement":
            try:
                e.cull_distance = cp.normalize_cull_distance(row.get("cull_distance")) if row else None
            except (TypeError, ValueError):
                e.cull_distance = None
            e.disabled = bool(row.get("disabled")) if row else False
        elif e.source == "gameplay":
            e.override = None
            if e.kind != "mpstart":      # a start's removal is its own profile row (mp_starts)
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
        e.full_detail = is_hero_model(e.model_name) or (e.source == "cutscene" and e.object_index in self._movie_stars(e.scene))
        return e

    def _movie_stars(self, scene) -> frozenset:
        """Object indices a cutscene makes a movie star (OP_BEAUTIFY, OpenCE object_beautify): src/level.c draws them in their
        high version in that cutscene whatever the detail choice (render_objects.c:456-471)."""
        if scene not in self._movie_cache:
            stars = set()
            try:
                tl = self.catalog.timeline(scene) if scene in getattr(self.catalog, "scenes", ()) else None
            except Exception:   # noqa: BLE001 - no cinematics.bin: nobody is a movie star
                tl = None
            known = getattr(tl, "movie_star_objects", None)
            if known is not None:
                stars = {int(i) for i in known}
            else:
                from .formats import OP_BEAUTIFY
                for ev in getattr(tl, "_ev", None) or ():
                    if ev[1] == OP_BEAUTIFY and ev[3]:
                        stars.add(int(ev[2]))
            self._movie_cache[scene] = frozenset(stars)
        return self._movie_cache[scene]

    def model_tiers(self, tag) -> frozenset:
        """The detail tiers a model holds (Catalog.model_tiers); empty when the catalog cannot say."""
        if tag is None:
            return frozenset()
        tag = int(tag)
        if tag not in self._model_tiers:
            fn = getattr(self.catalog, "model_tiers", None)
            try:
                self._model_tiers[tag] = frozenset(fn(tag)) if fn is not None else frozenset()
            except Exception:   # noqa: BLE001 - unreadable model: show no tiers
                self._model_tiers[tag] = frozenset()
        return self._model_tiers[tag]

    def _tier_rows(self, ents) -> tuple:
        """((tier, 'all' | 'some' | 'none'), ...) over the distinct models of `ents`; () when no model's tiers are known."""
        sets = [self.model_tiers(t) for t in dict.fromkeys(e.model_tag for e in ents if e is not None and e.model_tag is not None)]
        sets = [t for t in sets if t]
        if not sets:
            return ()
        return tuple((name, "all" if all(name in t for t in sets) else "some" if any(name in t for t in sets) else "none")
                     for name in TIER_NAMES)

    def lod_levels(self, tag) -> int:
        """How many different detail levels (near / far geometry) a model has: 2, or 1 when its far version is missing or the
        same geometry (Catalog.lod_levels; a catalog without it is taken to have both)."""
        if tag is None:
            return 0
        tag = int(tag)
        if tag not in self._lod_levels:
            fn = getattr(self.catalog, "lod_levels", None)
            try:
                self._lod_levels[tag] = int(fn(tag)) if fn is not None else 2
            except Exception:   # noqa: BLE001 - unreadable model: offer the choice, the game reads the same blob
                self._lod_levels[tag] = 2
        return self._lod_levels[tag]

    def script_names(self) -> dict:
        """{scenario object name: why it matters} for the objects a mission script creates or destroys (the campaign package's
        'object' events, Catalog.script_objects) and the ones a cutscene creates (its actors)."""
        if self._script_names is None:
            out = {}
            fn = getattr(self.catalog, "script_objects", None)
            try:
                for name, what in (fn() if fn is not None else {}).items():
                    out[name] = "a mission script " + ("creates and removes it" if len(what) > 1 else
                                                       "removes it" if "destroy" in what else "creates it")
            except Exception:   # noqa: BLE001 - no package: nothing known
                pass
            for scene in getattr(self.catalog, "scenes", ()):
                try:
                    actors = self.catalog.timeline(scene).actors
                except Exception:   # noqa: BLE001
                    continue
                for a in actors:
                    name = getattr(a, "name", None)
                    if name and name not in out:
                        out[name] = f"cutscene {scene} uses it"
            self._script_names = out
        return self._script_names

    def cutscene_twins(self, e) -> list:
        """The cutscene actor keys that are this placement: a cutscene that creates the scenario object by name (casket_1 in
        x10) draws it as its actor, so the actor row's 'Hide in cutscene' is what hides it there."""
        if e is None or e.source != "placement" or not e.label:
            return []
        if self._twin_names is None:
            out = {}
            for scene in getattr(self.catalog, "scenes", ()):
                try:
                    actors = self.catalog.timeline(scene).actors
                except Exception:   # noqa: BLE001
                    continue
                for a in actors:
                    name = getattr(a, "name", None)
                    if name:
                        out.setdefault(name, []).append(cp.actor_key(scene, a.object_index))
            self._twin_names = out
        return self._twin_names.get(e.label, [])

    def script_use(self, e) -> str:
        """Why a mission script or cutscene needs this placement ('' when nothing is known). A placement whose label is its
        scenario object name is looked up by name; 'not automatic' rows are created by a script."""
        if e is None or e.source != "placement":
            return ""
        named = self.script_names().get(e.label, "")
        made = [c for c in (self.create_sources(e) or []) if ": object_create" in c]   # the scripts.json calls (readout.creators_from_scripts)
        if made and "creates" not in named:
            named = "; ".join(w for w in (named, "a mission script creates it") if w)
        tracks = sorted({r.split(":")[0] for r in self.script_refs(e)} | {c.split(":")[0] for c in made})
        return f"{named} ({', '.join(tracks)})" if named and tracks else named   # real references only: the 'not automatic' flag alone is no script

    def create_sources(self, e):
        """What creates this not-automatic placement: [] when nothing does, None when that is unknown (campaign/scripts.json not built). The
        compiled events (object create), every object_create / object_create_anew / *_containing call of scripts.json, and a cutscene that
        uses the object by name; only a named object can be created (an unnamed row never is)."""
        if e is None or e.source != "placement":
            return []
        if getattr(e, "name_index", None) is None:
            return []
        fn = getattr(self.catalog, "script_creators", None)
        scan = fn() if fn is not None else None
        named = self.script_names().get(e.label, "")
        out = []
        if "creates" in named:
            out.append("campaign package: object create")
        if named.startswith("cutscene"):
            out.append(named.replace(" uses it", ": uses it"))
        if scan is None:
            return out or None
        return out + list(scan.get(e.name_index, []))

    def script_refs(self, e) -> list:
        """The compiled mission events that name this placement's scenario object ('mission_bsp: door bsp5_door -> 3'), at most 8."""
        if e is None or e.source != "placement" or not e.label or getattr(e, "name_index", None) is None:
            return []
        out = []
        for g in self._base.values():
            if g.source != "gameplay" or g.kind not in ("event", "door") or g.marker is None:
                continue
            d = dict(g.marker.details)
            target = str(d.get("Target", ""))
            if g.kind == "event" and target.split(" ")[:1] == [e.label]:
                out.append(f"{d.get('Track', '?')}: {g.label.split('  (')[0]}")
        return out[:8]

    def entities(self) -> list:
        """What the viewport shows now: the BSP's placements, or the cutscene's actors alive at the tick plus the BSP's static
        .pl props around them (flagged `context`: drawn, never picked, listed or counted; the Dreamcast draws them too)."""
        if self._timeline is not None:
            raw = list(self._timeline.entities_at(self.tick))
            actors = [self.resolve(e) for e in raw]
            bsp = self.bsp_at_tick()
            if bsp is None:
                return actors
            # src/level.c hides a static prop that sits where the actor is BEFORE the actor's offset is added
            unmoved = [replace(a, position=e.position) for a, e in zip(actors, raw)]
            return actors + context_entities(self._context_placements(bsp), unmoved)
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

    def _make_row(self, key, rep, model_tag, variant, before, *, cull=KEEP, disabled=KEEP, lod=KEEP, hidden=KEEP,
                  offset=KEEP, yaw_offset=KEEP, hero=KEEP, halo=KEEP, draw_off=KEEP, lights=KEEP, light_mask=KEEP):
        """The profile row for `key` with these values (None when everything is Default), built by cutscene_profiles.
        Placement-only fields (`cull`, `disabled`), `lod`, `hidden`, `offset`, `yaw_offset` and `halo` default to what `before`
        holds (KEEP), so a representation edit never drops a draw distance, a LOD choice, an offset or a glow and the other way round."""
        e = self._entity(key)
        scratch = {"actors": [], "placements": []}
        if halo is KEEP:
            halo = cp.row_halo(before)
        if lod is KEEP:
            lod = _row_lod(before)
        if hidden is KEEP:
            hidden = bool((before or {}).get("cutscene_hidden"))
        if offset is KEEP:
            offset = (before or {}).get("offset")
        if yaw_offset is KEEP:
            yaw_offset = (before or {}).get("yaw_offset")
        if hero is KEEP:
            hero = _row_hero(before)
        if lights is KEEP:
            lights = _row_lights(before)
        if e.source == "cutscene":
            name = self.ctx.objects[e.object_index].get("name", e.label) if e.object_index is not None and \
                e.object_index < len(self.ctx.objects) else e.label
            mname = (before or {}).get("model_name") if model_tag is not None else None
            if model_tag is not None and not mname:
                mname = self.catalog.model_name(model_tag)
            cp.set_actor_override(scratch, e.scene, e.object_index, name, model_tag, variant, rep, mname, lod=lod, hidden=hidden,
                                  offset=offset, yaw_offset=yaw_offset, hero=hero, dynamic_lights=lights)
            return scratch["actors"][0] if scratch["actors"] else None
        if cull is KEEP:
            cull = (before or {}).get("cull_distance")
        if disabled is KEEP:
            disabled = (before or {}).get("disabled", False)
        if draw_off is KEEP:
            draw_off = bool((before or {}).get("draw_off"))
        if light_mask is KEEP:
            light_mask = cp.row_light_mask(before)
        cp.set_placement_override(scratch, e.kind, e.block_index, e.model_tag, e.position, rep, e.label,
                                  cull_distance=cull, disabled=disabled, lod=lod, hidden=hidden,
                                  offset=offset, yaw_offset=yaw_offset, halo=halo, draw_off=draw_off, light_mask=light_mask)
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
            if rep == "card" and getattr(self.catalog, "is_h2", False):
                result.skipped.append((key, "a Halo 2 prop has no flat picture yet"))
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

    def _spawn_row(self, mk, before, *, disabled=KEEP, model=KEEP, model_name="", lod=KEEP, offset=KEEP):
        """The profile `spawns` row of an AI spawn marker (None when it neither disables, re-models, pins the LOD of nor moves
        the spawn); fields not named keep what `before` holds."""
        if offset is KEEP:
            offset = (before or {}).get("offset")
        offset = cp.normalize_offset(offset)
        if disabled is KEEP:
            disabled = bool((before or {}).get("disabled"))
        if model is KEEP:
            model = (before or {}).get("model_tag")
            model_name = (before or {}).get("model_name", "")
        if lod is KEEP:
            lod = _row_lod(before)
        if not disabled and model is None and lod is None and offset is None:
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
        if offset is not None:
            row["offset"] = offset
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

    def set_enabled(self, keys, enabled, *, label=None) -> OpResult:
        """Whether level placements and AI spawns are in the game (profile 'disabled'). Devices (machine/control) cannot be
        removed: the mission scripts address them by name. Prefer delete() / restore(), which also explain refusals."""
        on = bool(enabled)
        result = OpResult(label or ("Put back" if on else "Remove from game"))
        changes = {}
        for key in self._clean(keys):
            e = self._entity(key)
            if e is not None and e.source == "gameplay":
                mk = e.marker
                if mk is None or mk.spawn_id is None:
                    result.skipped.append((key, MARKER_REMOVE_TEXT if mk is None or mk.layer != "doors" else DEVICE_REMOVE_TEXT["machine"]))
                    continue
                before = self._row_copy(key)
                after = self._spawn_row(mk, before, disabled=not on)
                if after != before:
                    changes[key] = (before, after)
                    result.changed.append(key)
                else:
                    result.skipped.append((key, "already " + ("in the game" if on else "removed")))
                continue
            if e is not None and e.source == "cutscene":
                result.skipped.append((key, CUTSCENE_REMOVE_TEXT))
                continue
            if e is None or e.source != "placement":
                result.skipped.append((key, "only level objects and AI spawns can be removed"))
                continue
            if e.model_tag is None:
                result.skipped.append((key, "Can't remove: it has no model."))
                continue
            if not on and e.kind in cp.NEVER_DISABLE_KINDS:
                result.skipped.append((key, DEVICE_REMOVE_TEXT.get(e.kind, DEVICE_REMOVE_TEXT["machine"])))
                continue
            before = self._row_copy(key)
            rep = cp.normalize_representation((before or {}).get("representation"))
            after = self._make_row(key, rep, None, None, before, disabled=not on)
            if after != before:
                changes[key] = (before, after)
                result.changed.append(key)
            else:
                result.skipped.append((key, "already " + ("in the game" if on else "removed")))
        self._apply_changes(result.label, changes)
        return result

    # ------------------------------------------------------------------------------------- remove from game / put back
    def can_delete(self, keys) -> RemovePlan:
        """What Delete ('Remove from game') would do: removable keys, keys that need a 'remove anyway?' (a mission script or
        cutscene uses the object), plain refusals (doors and switches, gameplay markers, cutscene actors) and remarks
        (a .pl biped / vehicle row has no effect in the campaign)."""
        plan = RemovePlan()
        for key in self._clean(keys):
            e = self.lookup(key)
            if e is None:
                continue
            if e.source == "cutscene":
                plan.refused.append((key, CUTSCENE_REMOVE_TEXT))
                continue
            if e.source == "gameplay":
                mk = e.marker
                if mk is None or mk.spawn_id is None:
                    plan.refused.append((key, DEVICE_REMOVE_TEXT["machine"] if mk is not None and mk.layer == "doors"
                                         else MARKER_REMOVE_TEXT))
                elif e.disabled:
                    plan.already.append(key)
                else:
                    plan.keys.append(key)
                continue
            if e.model_tag is None:
                plan.refused.append((key, "Can't remove: it has no model."))
                continue
            if e.kind in cp.NEVER_DISABLE_KINDS:
                plan.refused.append((key, DEVICE_REMOVE_TEXT.get(e.kind, DEVICE_REMOVE_TEXT["machine"])))
                continue
            if e.disabled:
                plan.already.append(key)
                continue
            why = self.script_use(e)
            if why:
                plan.ask.append((key, why))
            else:
                plan.keys.append(key)
            if not e.in_campaign:
                plan.notes.append((key, NOT_IN_CAMPAIGN_TEXT))
            if e.script_created and not why and self.create_sources(e) == []:
                plan.notes.append((key, NEVER_PLACED_TEXT))
        return plan

    def delete(self, keys, *, include_asked=True) -> OpResult:
        """Remove from game (one undo step): the plan's removable keys; those a script uses only with `include_asked`.
        The refused keys come back in result.skipped with their plain reason."""
        plan = self.can_delete(keys)
        targets = plan.keys + ([k for k, _ in plan.ask] if include_asked else [])
        result = self.set_enabled(targets, False, label="Remove from game") if targets else OpResult("Remove from game")
        result.skipped += plan.refused + [(k, "kept: a script uses it") for k, _ in plan.ask if not include_asked]
        result.skipped += [(k, "already removed") for k in plan.already]
        return result

    def restore(self, keys) -> OpResult:
        """Put back what was removed from the game (one undo step)."""
        return self.set_enabled([k for k in self._clean(keys) if (e := self.lookup(k)) is not None and e.disabled],
                                True, label="Put back")

    def _lod_state(self, e) -> "tuple[str, str]":
        """('ok', '') when a resolved entity takes a detail choice, else ('hero' | 'single' | 'none', plain reason). Every model
        kind with two detail levels takes one (src/level.c draw_models, the per-instance LOD rule); hero models and cutscene
        movie stars always draw their high version; an AI spawn is an actor drawn with its unit's model."""
        if e is None:
            return "none", "unknown item"
        if e.source == "gameplay" and (e.marker is None or e.marker.spawn_id is None):
            return "none", "only AI spawns have a detail level (not triggers, events, doors or starts)"
        if e.model_tag is None:
            return "none", "no model"
        if getattr(e, "full_detail", False):
            return "hero", HERO_TEXT
        if self.lod_levels(e.model_tag) < 2:
            return "single", SINGLE_LOD_TEXT
        return "ok", ""

    def _lod_skip(self, e) -> "str | None":
        """Why a resolved entity takes no detail choice (None: it does)."""
        state, why = self._lod_state(e)
        return None if state == "ok" else why

    def set_lod(self, keys, lod) -> OpResult:
        """Per-instance detail: None Automatic (the runtime's own rules: a character's low version past ACTOR_LOW_DISTANCE wu or
        under triangle pressure, every model's size and budget rules), 'high' (never lowered by those rules while the object
        list has room) or 'low' (always the low version). Every model kind with two detail levels; heroes and movie stars
        excepted. Automatic may always be set (it clears a stale choice)."""
        lod = cp.normalize_lod(lod)
        result = OpResult("Detail " + LOD_PLAIN[lod])
        changes = {}
        for key in self._clean(keys):
            e = self.lookup(key)
            state, why = self._lod_state(e)
            if state != "ok" and not (lod is None and state in ("hero", "single")):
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
                result.skipped.append((key, "already " + LOD_PLAIN[lod]))
                continue
            changes[key] = (before, after)
            result.changed.append(key)
        self._apply_changes(result.label, changes)
        return result

    def _hero_skip(self, e) -> "str | None":
        """Why the Hero shadow does not apply to a resolved entity (None: it does)."""
        if e is None:
            return "unknown item"
        if e.source != "cutscene":
            return "Only people in a cutscene have a shadow list to join: the game's other shadows follow the object, not a list."
        if e.model_tag is None:
            return "It has no model, so it casts no shadow."
        return None

    def set_hero(self, keys, hero) -> OpResult:
        """Hero shadow (profile hero) for cutscene actors: None Automatic (src/shadow.c: the Chief, Keyes, Johnson and the speaking pilot, engineer and
        crew are heroes, enemies and extras are not), 'on' always joins the list that gets the full shadow volume on the WORLD SERIES / CALIBUR
        values, 'off' never does (Cortana never has one). A Dreamcast budget choice: the volumes cost modifier triangles. Automatic may always be set."""
        hero = cp.normalize_hero(hero)
        result = OpResult("Hero shadow " + HERO_PLAIN[hero].lower())
        changes = {}
        for key in self._clean(keys):
            e = self.lookup(key)
            why = self._hero_skip(e)
            if why:
                result.skipped.append((key, why))
                continue
            before = self._row_copy(key)
            after = self._make_row(key, cp.normalize_representation((before or {}).get("representation")),
                                   (before or {}).get("model_tag"), (before or {}).get("variant"), before, hero=hero)
            if after == before:
                result.skipped.append((key, "already " + HERO_PLAIN[hero].lower()))
                continue
            changes[key] = (before, after)
            result.changed.append(key)
        self._apply_changes(result.label, changes)
        return result

    def _lights_skip(self, e) -> "str | None":
        """Why Dynamic lights does not apply to a resolved entity (None: it does)."""
        if e is None:
            return "unknown item"
        if e.source != "cutscene":
            return "Only people and things in a cutscene have this switch: gameplay lighting follows the LIGHTING option."
        if e.model_tag is None:
            return "It has no model, so nothing is lit."
        return None

    def set_dynamic_lights(self, keys, lights) -> OpResult:
        """Dynamic lights (profile dynamic_lights, #318) for cutscene actors: None Automatic (lit by nearby lights), 'off' = it keeps the baked room glow only (src/level.c: OP_LIGHTS, the
        bake is build_cinematics). A Dreamcast frame-time choice (OpenCE lights every object). There is no default by name: she picks the characters, one or a multi-selection.
        Automatic may always be set (it is the reset)."""
        lights = cp.normalize_dynamic_lights(lights)
        result = OpResult("Dynamic lights " + LIGHTS_PLAIN[lights].lower())
        changes = {}
        for key in self._clean(keys):
            e = self.lookup(key)
            why = self._lights_skip(e)
            if why:
                result.skipped.append((key, why))
                continue
            before = self._row_copy(key)
            after = self._make_row(key, cp.normalize_representation((before or {}).get("representation")),
                                   (before or {}).get("model_tag"), (before or {}).get("variant"), before, lights=lights)
            if after == before:
                result.skipped.append((key, "already " + LIGHTS_PLAIN[lights].lower()))
                continue
            changes[key] = (before, after)
            result.changed.append(key)
        self._apply_changes(result.label, changes)
        return result

    def _hide_skip(self, e) -> "str | None":
        """Why 'Hide in cutscene' does not apply to a resolved entity (None: it does)."""
        if e is None:
            return "unknown item"
        if e.source == "gameplay":
            return "gameplay markers are never in a cutscene"
        if e.source == "placement" and e.disabled:
            return "removed from the game: nothing to hide"
        if e.source == "placement" and not e.in_campaign:
            return NOT_IN_CAMPAIGN_TEXT
        return None

    def set_cutscene_hidden(self, keys, hidden) -> OpResult:
        """'Hide in cutscene' (profile cutscene_hidden) for cutscene actors and level placements: a cutscene does not draw it
        and a model nothing visible uses loads no texture there (src/level.c cinema_invisible). The actor still lives, moves,
        speaks and carries what is attached to it; gameplay still draws a placement. User departure: OpenCE draws every object."""
        on = bool(hidden)
        result = OpResult("Hide in cutscene" if on else "Show in cutscene")
        changes = {}
        for key in self._clean(keys):
            e = self.lookup(key)
            why = self._hide_skip(e)
            if why:
                result.skipped.append((key, why))
                continue
            changed = False
            for k in [key] + self.cutscene_twins(e):   # a placement's cutscene actors hide with it
                if k in changes:
                    continue
                before = self._row_copy(k)
                rep = cp.normalize_representation((before or {}).get("representation"))
                if k != key and self._entity(k) is None:
                    continue
                if self._entity(k).source == "cutscene":
                    after = self._make_row(k, rep, (before or {}).get("model_tag"), (before or {}).get("variant"), before, hidden=on)
                else:
                    after = self._make_row(k, rep, None, None, before, hidden=on)
                if after != before:
                    changes[k] = (before, after)
                    changed = True
            if not changed:
                result.skipped.append((key, "already " + ("hidden" if on else "shown") + " in cutscenes"))
                continue
            result.changed.append(key)
        self._apply_changes(result.label, changes)
        return result

    DRAW_OFF_DOOR_TEXT = "Can't turn drawing off for a door: a door that is not drawn leaves a see-through gap in the wall. Doors stay drawn."
    DRAW_OFF_NOTE = "Still in the game: collision, doors and scripts work as ever; it is just not drawn. A cutscene still draws it."

    def _draw_skip(self, e) -> "str | None":
        """Why 'Draw: off' does not apply to a resolved entity (None: it does). Level placements the campaign loads, of any kind."""
        if e is None:
            return "unknown item"
        if e.source != "placement":
            return "Draw: off is for level objects only"
        if e.disabled:
            return "removed from the game: nothing to draw"
        if not e.in_campaign:
            return NOT_IN_CAMPAIGN_TEXT
        if cp.is_door_machine(e.kind, e.model_name):
            return self.DRAW_OFF_DOOR_TEXT   # src/level.c door_gates_portal: an undrawn door still gates its portal and leaves a hole
        return None

    def set_draw_off(self, keys, off) -> OpResult:
        """'Draw: off (still in game)' (profile draw_off) for level placements: the game still loads the object (collision, device and script state) but never
        draws it in gameplay; cutscenes ignore it. .pl byte 29 bit 6 (src/level.c PL_NO_DRAW). User departure: OpenCE draws every object."""
        on = bool(off)
        result = OpResult("Draw: off" if on else "Draw: on")
        changes = {}
        for key in self._clean(keys):
            e = self.lookup(key)
            why = self._draw_skip(e)
            if why:
                result.skipped.append((key, why))
                continue
            before = self._row_copy(key)
            rep = cp.normalize_representation((before or {}).get("representation"))
            after = self._make_row(key, rep, None, None, before, draw_off=on)
            if after == before:
                result.skipped.append((key, "already " + ("not drawn" if on else "drawn")))
                continue
            changes[key] = (before, after)
            result.changed.append(key)
        self._apply_changes(result.label, changes)
        return result

    def _light_mask_skip(self, e) -> "str | None":
        """Why 'This light affects' does not apply to a resolved entity (None: it does). The placement must be a kind that can own a light and, once the bake has said which
        placements do (assets_build/<map>/lights.json, Catalog.light_owners), own one."""
        if e is None:
            return "unknown item"
        if e.source != "placement":
            return "Only a placed light (a lamp, a display, a fixture) has this: what it shines on."
        if e.disabled:
            return "removed from the game: its light is gone"
        if not e.in_campaign:
            return NOT_IN_CAMPAIGN_TEXT
        if e.kind not in LIGHT_KINDS:
            return f"A {e.kind.replace('_', ' ')} owns no light."
        owners = getattr(self.catalog, "light_owners", None)
        owners = owners() if callable(owners) else None
        if owners is not None and f"{e.kind}:{e.block_index}" not in owners:
            return "It owns no light the Dreamcast build uses."
        return None

    def set_light_mask(self, keys, affects) -> OpResult:
        """'This light affects' (profile light_mask, #299; Halo: DCE DEPARTURE) for placements that own a light. `affects` = the classes the light SHINES ON (a subset of
        cp.LIGHT_CLASSES); the row stores the classes it leaves out, nothing when all five are ticked (the default: the placement keeps its Default row). All five unticked is
        refused: a light that shines on nothing is a removed placement. Needs a lights rebake (build_map.py --only placements,dynamic-lights)."""
        ticked = {str(a).strip().lower() for a in (affects or ())}
        unknown = ticked - set(cp.LIGHT_CLASSES)
        if unknown:
            raise ValueError(f"unknown light class {sorted(unknown)!r}")
        if not ticked:
            result = OpResult("Light affects nothing")
            result.skipped.extend((k, "A light that shines on nothing is a removed placement: use 'In the game' off.") for k in self._clean(keys))
            return result
        left_out = [c for c in cp.LIGHT_CLASSES if c not in ticked] or None
        result = OpResult("Light affects " + (", ".join(LIGHT_MASK_LABELS[c].lower() for c in cp.LIGHT_CLASSES if c in ticked) if left_out else "everything"))
        changes = {}
        for key in self._clean(keys):
            e = self.lookup(key)
            why = self._light_mask_skip(e)
            if why:
                result.skipped.append((key, why))
                continue
            before = self._row_copy(key)
            rep = cp.normalize_representation((before or {}).get("representation"))
            after = self._make_row(key, rep, None, None, before, light_mask=left_out)
            if after == before:
                result.skipped.append((key, "already so"))
                continue
            changes[key] = (before, after)
            result.changed.append(key)
        self._apply_changes(result.label, changes)
        return result

    def _offset_skip(self, e) -> "str | None":
        """Why an offset does not apply to a resolved entity (None: it does)."""
        if e is None:
            return "unknown item"
        if e.source == "gameplay":
            if e.marker is None or e.marker.spawn_id is None:
                return "only AI spawns move here (not triggers, events, doors or starts)"
            return "removed from the game: nothing to move" if e.disabled else None
        if e.source == "cutscene":
            return None
        if e.disabled:
            return "removed from the game: nothing to move"
        if not e.in_campaign:
            return NOT_IN_CAMPAIGN_TEXT
        if e.kind in cp.NEVER_DISABLE_KINDS:
            return OFFSET_DEVICE_TEXT
        table = self.ctx.placement_table(e.kind)
        if e.block_index is not None and 0 <= e.block_index < len(table) and table[e.block_index].get("name", -1) >= 0:
            return OFFSET_NAMED_TEXT
        return None

    def _halo_skip(self, e) -> "str | None":
        """Why a glow disc does not apply to a resolved entity (None: it does). Level placements only (any kind): unlike
        offset, a halo has no collision or script-name interaction, so machines, controls and named placements are all
        eligible."""
        if e is None:
            return "unknown item"
        if e.source != "placement":
            return "glow is for level placements only"
        if e.disabled:
            return "removed from the game: nothing to glow"
        if not e.in_campaign:
            return NOT_IN_CAMPAIGN_TEXT
        return None

    def set_offset(self, keys, dx=KEEP, dy=KEEP, dz=KEEP, yaw=KEEP) -> OpResult:
        """Nudge cutscene actors and level placements (profile `offset` in wu, `yaw_offset` in degrees). Each argument sets that
        axis for every key (0 clears it); KEEP leaves what each key holds, so one spin box edit never touches the others of a
        mixed selection. An actor is moved in cutscenes only; a placement is moved in gameplay too (it is baked into the .pl
        row). Repeated edits of one selection within COALESCE_SECONDS are one undo step. User departure: OpenCE has no offset."""
        result = OpResult("Move")
        changes = {}
        try:
            wanted = [v if v is KEEP else float(v) for v in (dx, dy, dz)]
            turn = KEEP if yaw is KEEP else cp.normalize_yaw_offset(yaw)
            for v in wanted:
                if v is not KEEP:
                    cp.normalize_offset([v, 0, 0])
        except (TypeError, ValueError) as error:
            for key in self._clean(keys):
                result.skipped.append((key, str(error)))
            return result
        for key in self._clean(keys):
            e = self.lookup(key)
            why = self._offset_skip(e)
            if why:
                result.skipped.append((key, why))
                continue
            before = self._row_copy(key)
            held = list(cp.row_offset(before)[0])
            move = [h if w is KEEP else w for h, w in zip(held, wanted)]
            rep = cp.normalize_representation((before or {}).get("representation"))
            kwargs = dict(offset=move, yaw_offset=cp.row_offset(before)[1] if turn is KEEP else turn)
            if e.source == "gameplay":
                if turn is not KEEP and turn:
                    result.skipped.append((key, "an AI spawn keeps its facing: it cannot be turned here"))
                    continue
                after = self._spawn_row(e.marker, before, offset=move)
            elif e.source == "cutscene":
                after = self._make_row(key, rep, (before or {}).get("model_tag"), (before or {}).get("variant"), before, **kwargs)
            else:
                after = self._make_row(key, rep, None, None, before, **kwargs)
            if after == before:
                result.skipped.append((key, "already there"))
                continue
            changes[key] = (before, after)
            result.changed.append(key)
        self._apply_changes(result.label, changes, coalesce="offset:" + ",".join(sorted(changes)))
        return result

    def move_actor_to(self, key, point, checks=()) -> OpResult:
        """#320 Move actor here: put one actor / placement at the world `point` (its origin) by changing its profile offset to old offset + the shift (the cap is cp.OFFSET_MAX per axis:
        past it the move is refused with the reason). `checks` = [(code, text)] problems found at the spot (movehere.check_spot); they show as warnings in Budget & Issues
        while the offset stays what this move made it. Facing is not touched. One undo step."""
        result = OpResult("Move")
        e = self.lookup(key)
        why = self._offset_skip(e)
        if why:
            result.skipped.append((key, why))
            return result
        held = cp.row_offset(self._row_copy(key))[0]
        want = [round(h + float(point[i]) - float(e.position[i]), 1) for i, h in enumerate(held)]
        inner = self.set_offset([key], *want)
        result.changed, result.skipped = inner.changed, inner.skipped
        if inner.changed or (inner.skipped and inner.skipped[0][1] == "already there"):
            self.move_checks[key] = (tuple(want), list(checks))
        return result

    def rebake_warnings(self) -> list:
        """#320 D2: an AI spawn whose profile offset is not the one the package was baked with (runtime_audit.json `offset`, none = 0): the editor draws the new start, the package still holds
        the old one (a profile change without a rebake, or a bake older than the offset field), so the game would start it elsewhere until the map is rebaked."""
        token = (self.revision, self.ctx_generation)
        if self._rebake_cache is not None and self._rebake_cache[0] == token:
            return self._rebake_cache[1]
        out = []
        wanted = {r["id"] for r in self.profile.get("spawns", []) if isinstance(r, dict) and isinstance(r.get("id"), int) and r.get("offset")}
        for e in self.entities():
            mk = e.marker if e.source == "gameplay" else None
            if mk is None or mk.spawn_id is None or not (e.key in {f"gp:spawn:{i}" for i in wanted} or any(mk.baked_offset)):
                continue
            now = tuple(round(v, 1) for v in cp.row_offset(self._row(e.key))[0])
            baked = tuple(round(v, 1) for v in mk.baked_offset)
            if now != baked:
                out.append(cp.Issue(cp.WARNING, "spawn_rebake_needed", f"{self.describe(e.key)}: rebake needed. The editor shows the start moved by {now[0]:g}, {now[1]:g}, {now[2]:g} wu, "
                                    f"the built package holds {baked[0]:g}, {baked[1]:g}, {baked[2]:g}: the game starts it elsewhere until the map is rebaked.", [e.key]))
        self._rebake_cache = (token, out)
        return out

    def move_warnings(self) -> list:
        """The warnings of the last Move actor here for every actor still at the offset that move made (an undo, a Reset or a nudge drops them)."""
        out = []
        for key, (offset, checks) in list(self.move_checks.items()):
            e = self.lookup(key)
            now = cp.row_offset(self._row_copy(key))[0] if e is not None else None
            if now is None or tuple(round(v, 1) for v in now) != tuple(offset):
                self.move_checks.pop(key, None)
                continue
            out.extend(cp.Issue(cp.WARNING, code, f"{self.describe(key)}: {text}", [key]) for code, text in checks)
        return out

    def set_halo(self, keys, brightness=KEEP, size=KEEP, feather=KEEP, depth=KEEP, hue=KEEP, x=KEEP, y=KEEP, z=KEEP,
                 top=KEEP) -> OpResult:
        """Set a level placement's glow disc (profile `halo`: brightness, size, feather, depth in wu, hue in degrees, x/y/z
        offset in wu, top = drawn over the scene). Each argument sets that field for every key; KEEP leaves what each key
        holds, so a mixed selection keeps its own values. A field a key has no glow for yet starts at the normalize_halo
        default. Brightness 0 clears the glow. Repeated edits of one selection within COALESCE_SECONDS are one undo step.
        User departure: OpenCE has no per-object sprite glow."""
        result = OpResult("Glow")
        changes = {}
        wanted = {"brightness": brightness, "size": size, "feather": feather, "depth": depth, "hue": hue,
                  "x": x, "y": y, "z": z, "top": top}
        defaults = {"brightness": 0.0, "size": 1.0, "feather": 0.5, "depth": 0.0, "hue": 0.0, "x": 0.0, "y": 0.0, "z": 0.0,
                    "top": False}
        for key in self._clean(keys):
            e = self.lookup(key)
            why = self._halo_skip(e)
            if why:
                result.skipped.append((key, why))
                continue
            before = self._row_copy(key)
            held = cp.row_halo(before) or {}
            merged = {f: (held.get(f, defaults[f]) if v is KEEP else v) for f, v in wanted.items()}
            try:
                # normalize_halo returns None at brightness 0 before it checks the other fields, so check with a live brightness
                check = cp.normalize_halo({**merged, "brightness": merged["brightness"] or cp.HALO_BRIGHT_MAX})
            except ValueError as error:
                result.skipped.append((key, str(error)))
                continue
            rep = cp.normalize_representation((before or {}).get("representation"))
            after = self._make_row(key, rep, None, None, before, halo=check if merged["brightness"] else None)
            if after == before:
                result.skipped.append((key, "already there"))
                continue
            changes[key] = (before, after)
            result.changed.append(key)
        self._apply_changes(result.label, changes, coalesce="halo:" + ",".join(sorted(changes)))
        return result

    def clear_halo(self, keys) -> OpResult:
        """Remove the glow from each level placement that has one. Same skip rule as set_halo."""
        result = OpResult("Glow")
        changes = {}
        for key in self._clean(keys):
            why = self._halo_skip(self.lookup(key))
            if why:
                result.skipped.append((key, why))
                continue
            before = self._row_copy(key)
            rep = cp.normalize_representation((before or {}).get("representation"))
            after = self._make_row(key, rep, None, None, before, halo=None)
            if after == before:
                result.skipped.append((key, "already there"))
                continue
            changes[key] = (before, after)
            result.changed.append(key)
        self._apply_changes(result.label, changes, coalesce="halo_clear:" + ",".join(sorted(changes)))
        return result

    def copy_halo(self, key) -> "dict | None":
        """Copy one item's glow to the in-memory clipboard (None = no glow, which paste_halo then clears). A plain read for
        the caller: nothing is written to the profile and nothing goes on the undo stack."""
        self._halo_clipboard = cp.row_halo(self._row_copy(key))
        return self._halo_clipboard

    def paste_halo(self, keys) -> OpResult:
        """Give each level placement the glow copy_halo last stored (a full overwrite, no KEEP merge). With nothing copied, or
        a copy of no glow, glows are cleared. Same skip rule as set_halo."""
        result = OpResult("Glow")
        changes = {}
        halo = self._halo_clipboard
        for key in self._clean(keys):
            why = self._halo_skip(self.lookup(key))
            if why:
                result.skipped.append((key, why))
                continue
            before = self._row_copy(key)
            rep = cp.normalize_representation((before or {}).get("representation"))
            after = self._make_row(key, rep, None, None, before, halo=halo)
            if after == before:
                result.skipped.append((key, "already there"))
                continue
            changes[key] = (before, after)
            result.changed.append(key)
        self._apply_changes(result.label, changes, coalesce="halo_paste:" + ",".join(sorted(changes)))
        return result

    def effective_reach(self, entity) -> str:
        """Human text for how far the Dreamcast draws a placement (DEFAULT_REACH_* unless overridden)."""
        if entity.disabled:
            return "not in the game (removed)"
        if entity.cull_distance is not None:
            return f"{wu_to_m(entity.cull_distance):.0f} m ({entity.cull_distance:g} wu, your choice)"
        if entity.model_name in ALWAYS_DRAWN_MODELS:
            return "always (never hidden by distance)"
        if entity.shown_as == "card":
            return f"{wu_to_m(DEFAULT_REACH_CARD):.0f} m ({DEFAULT_REACH_CARD:g} wu, picture default)"
        return f"{wu_to_m(DEFAULT_REACH_MODEL):.0f} m ({DEFAULT_REACH_MODEL:g} wu, model default)"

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
        header = "Nothing selected" if n == 0 else f"{n} thing{'s' if n != 1 else ''} selected"
        sources = tuple(sorted({e.source for e in ents}))
        mixed_sources = len(sources) > 1
        none_field = Field(False)
        if n == 0:
            return SharedFields(0, header, (), False, [], [], Field(False), MIXED, none_field, Field(False), [], [])

        def common(values):
            values = list(values)
            return values[0] if all(v == values[0] for v in values) else MIXED

        unresolved = [e for e in ents if e.model_tag is None]
        overrides = common(e.override for e in ents)
        shown = common(e.shown_as for e in ents)
        notes = []

        # -- detail (LOD): every model kind with two detail levels; heroes and movie stars always draw the high one
        states = [(e, *self._lod_state(e)) for e in ents]
        eligible = [e for e, st, _ in states if st == "ok"]
        locked = [why for _, st, why in states if st in ("hero", "single")]
        lod_f = Field(False)
        lod_choices = tuple((i, LOD_PLAIN[v], True, "") for i, v in LOD_IDS.items())
        if eligible:
            skipped = n - len(eligible)
            note = ""
            if skipped:
                note = " ".join(dict.fromkeys(locked)) + " The other selected things are skipped." if locked else \
                    "Only things drawn with a model have a detail level; the others are skipped."
            lod_f = Field(True, True, common(e.lod for e in eligible), note.strip(), lod_choices)
        elif locked:
            lod_f = Field(True, False, None, " ".join(dict.fromkeys(locked)),
                          tuple((i, label, False, " ".join(dict.fromkeys(locked))) for i, label, _, _ in lod_choices))
        if "gameplay" in sources:
            # Gameplay markers: read-only rows from the package, plus 'In the game' for AI spawns.
            info = [("What", common(category_of(e) for e in ents)), ("Name", common(e.label for e in ents)),
                    ("Layer", common(e.marker.layer if e.marker else "-" for e in ents)),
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
                enabled_f = Field(True, False, MIXED, "Only AI spawns can be removed; the selection has other markers too.")
            if sources == ("gameplay",):
                notes.append("Gameplay markers are what the Dreamcast package holds (campaign/<map>.dccp); they are read only here. "
                             "Removing a spawn is your choice, not OpenCE's (scripts see the squad member as never placed).")
            return SharedFields(n, header, sources, mixed_sources, info, [], Field(False), shown, model_f, Field(False),
                                [], notes, Field(False), enabled_f, lod_f,
                                lod_tiers=self._tier_rows(ents) if lod_f.visible else ())
        info = [("What", common(category_of(e) for e in ents)), ("Name", common(e.label for e in ents)),
                ("Kind", common(e.kind for e in ents)), ("Model", common(short_name(e.model_name) or "(no model)" for e in ents))]
        if all(e.source == "cutscene" for e in ents):
            info.append(("Scene", common(e.scene for e in ents)))
        else:
            info.append(("BSP", common(e.bsp_name or "-" for e in ents)))

        # -- representation
        reason_model = reason_card = ""
        if unresolved:
            reason_model = reason_card = "Some selected items have no model."
        if any(e.source != "cutscene" and e.kind in cp.NEVER_CARD_KINDS for e in ents):
            reason_card = reason_card or "Doors, gates and other machines are never flat pictures: only people, vehicles and props are."
        rep_choices = (("default", REP_PLAIN[None], True, ""),
                       ("model", REP_PLAIN["mesh"], not reason_model, reason_model),
                       ("card", REP_PLAIN["card"], not reason_card, reason_card))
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
            notes.append("Level objects can be a 3D model or a flat picture; changing the model or the look variant is for "
                         "cutscene people only.")

        # -- extras (source specific, hidden for mixed sources)
        extras = []
        if sources == ("cutscene",):
            lives = [self._lives.get(e.object_index) for e in ents]
            if all(lives):
                extras.append(("Alive", self._alive_text(keys, lives)))
        elif sources == ("placement",):
            flags = common(e.in_campaign for e in ents)
            extras.append(("In campaign", "yes" if flags is True else "no" if flags is False else MIXED))
            if len(ents) > 1 and any(e.script_created for e in ents):
                extras.append(("Not automatic", common("yes" if e.script_created else "no" for e in ents)))
            uses = [self.script_use(e) for e in ents]
            if any(uses):
                extras.append(("Script uses it", common(u or "no" for u in uses)))
            if len(ents) == 1:
                refs = self.script_refs(ents[0])
                extras.extend(readout.object_rows(ents[0], refs, self.create_sources(ents[0])))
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
            devices = [e.kind for e in ents if e.kind in cp.NEVER_DISABLE_KINDS]
            reason_off = " ".join(dict.fromkeys(DEVICE_REMOVE_TEXT.get(k, DEVICE_REMOVE_TEXT["machine"]) for k in devices)) \
                if devices else reason
            enabled_f = Field(True, not reason_off, common(not e.disabled for e in ents), reason_off)
        elif sources == ("cutscene",):
            enabled_f = Field(True, False, True, CUTSCENE_REMOVE_TEXT)

        # -- hide in cutscene: actors and placements (a placement keeps being drawn in gameplay)
        skips = [self._hide_skip(e) for e in ents]
        takers = [e for e, why in zip(ents, skips) if why is None]
        if takers:
            note = " The other selected things are skipped." if len(takers) < n else ""
            hidden_f = Field(True, True, common(e.cutscene_hidden for e in takers), HIDE_NOTE[tuple(sorted({e.source for e in takers}))] + note)
        else:
            hidden_f = Field(True, False, False, " ".join(dict.fromkeys(skips)))

        # -- draw: off (still in game): level placements
        draw_skips = [self._draw_skip(e) for e in ents]
        drawers = [e for e, why in zip(ents, draw_skips) if why is None]
        if drawers and all(e.source == "placement" for e in ents):
            note = self.DRAW_OFF_NOTE + (" The other selected things are skipped." if len(drawers) < n else "")
            nodraw_f = Field(True, True, common(e.draw_off for e in drawers), note)
        else:
            nodraw_f = Field(False)

        # -- hero shadow: cutscene actors
        hero_skips = [self._hero_skip(e) for e in ents]
        heroes = [e for e, why in zip(ents, hero_skips) if why is None]
        hero_choices = tuple((i, HERO_PLAIN[v], True, "") for i, v in HERO_IDS.items())
        if heroes:
            note = HERO_NOTE + (" The other selected things are skipped." if len(heroes) < n else "")
            hero_f = Field(True, True, common(e.hero for e in heroes), note, hero_choices)
        else:
            why = " ".join(dict.fromkeys(hero_skips))
            hero_f = Field(True, False, None, why, tuple((i, label, False, why) for i, label, _, _ in hero_choices))

        # -- dynamic lights: cutscene actors
        lights_skips = [self._lights_skip(e) for e in ents]
        lit = [e for e, why in zip(ents, lights_skips) if why is None]
        lights_choices = tuple((i, LIGHTS_PLAIN[v], True, "") for i, v in LIGHTS_IDS.items())
        if lit:
            note = LIGHTS_NOTE + (" The other selected things are skipped." if len(lit) < n else "")
            lights_f = Field(True, True, common(e.lights for e in lit), note, lights_choices)
        else:
            why = " ".join(dict.fromkeys(lights_skips))
            lights_f = Field(True, False, None, why, tuple((i, label, False, why) for i, label, _, _ in lights_choices))

        # -- light mask (#299): level placements that own a light
        mask_skips = [self._light_mask_skip(e) for e in ents]
        owners = [e for e, why in zip(ents, mask_skips) if why is None]
        if owners and all(e.source == "placement" for e in ents):
            note = LIGHT_MASK_NOTE + (" The other selected things are skipped." if len(owners) < n else "")
            lightmask_f = Field(True, True, {c: common(c not in e.light_mask for e in owners) for c in cp.LIGHT_CLASSES}, note)
        else:
            lightmask_f = Field(False)

        # -- offset: actors and placements. value = [dx, dy, dz, yaw], each an axis value or MIXED
        move_skips = [self._offset_skip(e) for e in ents]
        movers = [e for e, why in zip(ents, move_skips) if why is None]
        if movers:
            note = " The other selected things are skipped." if len(movers) < n else ""
            axes = [common(v) for v in zip(*[(*e.offset, e.yaw_offset) for e in movers])]
            offset_f = Field(True, True, axes, OFFSET_NOTE[tuple(sorted({e.source for e in movers}))] + note)
        else:
            offset_f = Field(True, False, None, " ".join(dict.fromkeys(move_skips)))

        # -- halo (FX > Glow): placements only. value = the glow dict, None (no glow) or MIXED
        glow_skips = [self._halo_skip(e) for e in ents]
        glowers = [e for e, why in zip(ents, glow_skips) if why is None]
        if glowers:
            note = " The other selected things are skipped." if len(glowers) < n else ""
            halo_f = Field(True, True, common(e.halo for e in glowers), note.strip())
        else:
            halo_f = Field(True, False, None, " ".join(dict.fromkeys(glow_skips)))

        # -- cards
        cards = self.card_requirements(keys)
        return SharedFields(n, header, sources, mixed_sources, info, extras, representation, shown, model_f, variant_f,
                            cards, notes, cull_f, enabled_f, lod_f, hidden_f, offset_f, hero_f, halo_f,
                            nodraw=nodraw_f, lights=lights_f, lightmask=lightmask_f, lod_tiers=self._tier_rows(ents) if lod_f.visible else ())

    # ------------------------------------------------------------------------------------------------ outliner
    def outliner_items(self) -> list:
        items = []
        scene = self.scene.name if self.is_cutscene else None
        for key in self._order:
            if not self._layer_on(self._base[key]):
                continue
            e = self.resolve(self._base[key])
            category = category_of(e)
            if e.source == "gameplay":
                mk = e.marker
                items.append(OutlinerItem(
                    key=key, label=e.label, kind=e.kind, source="gameplay", model_tag=e.model_tag, model_name=e.model_name,
                    bsps=(e.bsp,) if e.bsp is not None else (), bsp_names=(e.bsp_name,) if e.bsp_name else (),
                    override=None, shown_as="model", default_shown_as="model", card_state="", card_reason="", stale_card=False,
                    life=None, in_campaign=True, disabled=e.disabled, group=self._marker_group(category, mk, e),
                    badge=mk.text if mk else "", display=plain_name(e), category=category, lod=e.lod))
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
                vehicle=cp.is_vehicle_model(e.model_name), spans=spans, cull_distance=e.cull_distance, disabled=e.disabled,
                group=(category, nice_model(e.model_name) or "(no model)"), display=plain_name(e), category=category,
                script_use=self.script_use(e), lod=e.lod, cutscene_hidden=e.cutscene_hidden, draw_off=e.draw_off))
        # Doors & switches: a door's machine placement and its gameplay door marker share the scenario object name; list
        # them together under that name
        doors = [i for i in items if i.category == "Doors & switches"]
        pairs = {}
        for i in doors:
            pairs.setdefault(i.label, set()).add(i.source)
        for i in doors:
            if len(pairs[i.label]) > 1:
                i.group = ("Doors & switches", i.label)
        return items

    @staticmethod
    def _marker_group(category, mk, e) -> tuple:
        """Outliner path of a gameplay marker under its category (spawns by faction then encounter)."""
        if mk is None:
            return (category,)
        if mk.spawn_id is not None:
            faction = dict(mk.details).get("Faction", "neutral")
            return (category, FACTION_TITLE.get(faction, str(faction).capitalize()), mk.encounter or "?")
        if mk.layer == "triggers":
            return (category, "Level switches") if mk.switch else (category,)
        if mk.layer == "events":
            return (category, *mk.group)
        if mk.layer == "starts":
            return (category, *mk.group)
        if mk.layer == "doors":
            return (category, "Door markers")
        return (category, *mk.group)

    def describe(self, key) -> str:
        """One plain line for the status bar and the viewport hover, e.g.
        'Marine #12 - Props - a10b - 3D model, low detail - in cutscene x10 - a script creates it'."""
        e = self.lookup(key)
        if e is None:
            return ""
        parts = [plain_name(e), category_of(e)]
        where = e.scene if e.source == "cutscene" else e.bsp_name
        if where:
            parts.append(where)
        if e.kind == "mpstart":
            parts.append("removed from the game" if e.disabled else "multiplayer start")
        elif e.source == "gameplay" and (e.marker is None or e.marker.spawn_id is None):
            parts.append("mission marker (read only)")
        elif e.model_tag is not None:
            look = "flat picture (card)" if e.shown_as == "card" else "3D model"
            state, _ = self._lod_state(e)
            detail = {"hero": "always full detail", "single": "one detail level"}.get(state) or \
                {None: "automatic detail", "high": "high detail", "low": "low detail"}[e.lod]
            parts.append(f"{look}, {detail}")
        if e.source == "cutscene":
            parts.append(f"in cutscene {e.scene}")
        if e.disabled:
            parts.append("REMOVED from the game")
        if e.cutscene_hidden:
            parts.append("HIDDEN in cutscenes")
        if e.draw_off:
            parts.append("NOT DRAWN (still in the game)")
        if e.source == "placement" and not e.in_campaign:
            parts.append("not in the campaign")
        why = self.script_use(e)
        if why:
            parts.append(why)
        return " - ".join(parts)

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
        extra = self.move_warnings() + self.rebake_warnings()
        return self._issue_cache[1] + extra if extra else self._issue_cache[1]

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

    @property
    def has_recommended(self) -> bool:
        """True when this map ships Recommended Settings (tools/mapeditor/recommended)."""
        return bool(getattr(self.store, "recommended_map", None))

    def load_recommended(self):
        """Recommended Settings into the working copy (the version is saved into this profile first if it is not there; the build pin stays where it is)."""
        rid = self.store.ensure_recommended()
        if rid is None:
            raise ValueError("this map has no Recommended Settings")
        self._saved_cache = None
        self._emit("versions")
        self.load_version(rid)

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

    @property
    def saved_for_build(self) -> bool:
        """True when the next game build uses exactly the working copy (it is saved and pinned)."""
        return not self.pinned_problem and self.pinned_profile is not None and not self.dirty_vs_pinned

    def unique_version_name(self, base: str) -> str:
        names = {v.name for v in self.versions()}
        if base not in names:
            return base
        n = 2
        while f"{base} ({n})" in names:
            n += 1
        return f"{base} ({n})"

    def quick_save(self, base_name: str) -> VersionInfo:
        """Save (Ctrl+S): the working copy becomes a new saved version with an automatic name and the version the next game
        build uses. Raises ValueError (with the reasons) when the working copy no longer matches the scenario."""
        status, reasons = self.profile_status()
        if status == "stale":
            raise ValueError("Some changes no longer match the level data:\n" + "\n".join(reasons[:6]))
        return self.save_and_pin(self.unique_version_name(base_name))

    def restamp_working(self):
        """Review step for an 'accepted'/legacy profile: stamp the current fingerprint when every key still matches."""
        new, problems = self.store.restamp(self.profile)
        if not problems:
            self.profile = new
            self._bump([])
        return problems
