#!/usr/bin/env python3
"""OpenCE object functions on disk: one 64 byte record per object function (src/objfunc.h objfunc_def_read), packed from a halotags
ObjectFunction node, plus a Python oracle of objects.c object_compute_function_values for the tests.

Shared by tools/assets/export_dynamic_lights.py (phase B2) and the attachments exporter (phase B1). The tag's own runtime reciprocals
(Invader "inverse period / step / sawtooth / bounds") are packed as stored: OpenCE reads the cached values (object_definitions.h :110-113)."""
import struct

WAVES = ["one", "zero", "cosine", "cosine variable period", "diagonal wave", "diagonal wave variable period", "slide",
         "slide variable period", "noise", "jitter", "wander", "spark"]
TRANSITIONS = ["linear", "early", "very early", "late", "very late", "cosine"]
BOUNDS = ["clip", "clip and normalize", "scale to fit"]
# OBJECT_INCOMING_FUNCTION_GET_VALUE (objects.c :87-92): 0 none, 1..4 a..d in, 5..8 a..d out
REFS = ["none", "a in", "b in", "c in", "d in", "a out", "b out", "c out", "d out"]
RECORD = struct.Struct("<If4b3fhbbff4b4f8x")
assert RECORD.size == 64
MAX_FUNCTIONS = 4   # NUMBER_OF_OUTGOING_OBJECT_FUNCTIONS: objects.c:5465 computes only the first 4


def _enum(value, names, what):
    if isinstance(value, int):
        return value
    if value not in names:
        raise ValueError(f"object function: unknown {what} {value!r}")
    return names.index(value)


def _ref(value):
    if isinstance(value, int):
        return value
    v = (value or "none").lower()
    return REFS.index(v) if v in REFS else 0


def function_dict(node):
    """A halotags ObjectFunction node (or a dict with the same keys) -> plain dict of the fields the chain reads."""
    g = node.get if hasattr(node, "get") else node.__getitem__
    lo, hi = g("bounds")
    return {"flags": int(g("flags")), "inverse_period": float(g("inverse period")),
            "scale_period_by": _ref(g("scale period by")), "wave": _enum(g("function"), WAVES, "function"),
            "scale_function_by": _ref(g("scale function by")), "wobble_wave": _enum(g("wobble function"), WAVES, "wobble function"),
            "wobble_period": float(g("wobble period")), "wobble_magnitude": float(g("wobble magnitude")),
            "square_threshold": float(g("square wave threshold")), "step_count": int(g("step count")),
            "map_to": _enum(g("map to"), TRANSITIONS, "map to"), "inverse_step": float(g("inverse step")),
            "inverse_sawtooth": float(g("inverse sawtooth")), "add": _ref(g("add")), "scale_result": _ref(g("scale result by")),
            "bounds_mode": _enum(g("bounds mode"), BOUNDS, "bounds mode"), "turn_off": int(g("turn off with")),
            "lower": float(lo), "upper": float(hi), "inverse_bounds": float(g("inverse bounds")), "scale_by": float(g("scale by"))}


def pack(d):
    """function_dict -> the 64 byte record."""
    turn_off = d["turn_off"] if 0 <= d["turn_off"] < MAX_FUNCTIONS else -1
    return RECORD.pack(d["flags"], d["inverse_period"], d["scale_period_by"], d["wave"], d["scale_function_by"], d["wobble_wave"],
                       d["wobble_period"], d["wobble_magnitude"], d["square_threshold"], d["step_count"], d["map_to"], 0,
                       d["inverse_step"], d["inverse_sawtooth"], d["add"], d["scale_result"], d["bounds_mode"], turn_off,
                       d["lower"], d["upper"], d["inverse_bounds"], d["scale_by"])


def pack_object_functions(obj_node):
    """An object tag's functions block -> (count, bytes) of its first MAX_FUNCTIONS records."""
    rows = list(obj_node["functions"])[:MAX_FUNCTIONS]
    return len(rows), b"".join(pack(function_dict(r)) for r in rows)
