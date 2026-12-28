#!/usr/bin/env python3
"""Generic Halo CE Xbox cache (.map) tag reader, driven by Invader's tag definition JSON.

  python tools/assets/halotags.py inventory [--map a10]      class counts + dependency walk + manifest
  python tools/assets/halotags.py dump <class> <path-substr>  print a parsed tag (shallow)

Fields are parsed lazily: node["field name"] or node.field_name. Reflexives give lists of Nodes,
TagDependency gives Dep(cls, path, id, tag). Source paths come from config/config.local (HALO_XISO)."""
import json
import os
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "audio"))
from xiso import XIso  # noqa: E402

DEFS = ROOT / "third_party" / "invader" / "src" / "tag" / "hek" / "definition"
HEADER = 0x800
BASE_ADDR = 0x803A6000

PRIM = {"float": "f", "Fraction": "f", "Angle": "f", "uint32": "I", "int32": "i", "uint16": "H", "int16": "h",
        "uint8": "B", "int8": "b", "Index": "h", "Pointer": "I", "TagID": "I"}
VEC = {"Point2D": 2, "Vector2D": 2, "Euler2D": 2, "Point3D": 3, "Vector3D": 3, "Euler3D": 3, "Quaternion": 4,
       "ColorRGB": 3, "ColorARGB": 4, "Plane2D": 3, "Plane3D": 4, "Matrix": 9}
INTVEC = {"Point2DInt": ("h", 2), "Rectangle2D": ("h", 4), "ColorARGBInt": ("B", 4)}
SIZES = {"TagString": 32, "TagFourCC": 4, "TagReflexive": 12, "TagDataOffset": 20, "TagDependency": 16,
         "ScenarioScriptNodeValue": 4}
CLASS_STRUCT = {
    "scnr": "Scenario", "sbsp": "ScenarioStructureBSP", "bitm": "Bitmap", "mode": "Model", "antr": "ModelAnimations",
    "coll": "ModelCollisionGeometry", "soso": "ShaderModel", "senv": "ShaderEnvironment", "schi": "ShaderTransparentChicago",
    "scex": "ShaderTransparentChicagoExtended", "sotr": "ShaderTransparentGeneric", "sgla": "ShaderTransparentGlass",
    "smet": "ShaderTransparentMeter", "spla": "ShaderTransparentPlasma", "swat": "ShaderTransparentWater",
    "sky ": "Sky", "scen": "Scenery", "bipd": "Biped", "vehi": "Vehicle", "weap": "Weapon", "eqip": "Equipment",
    "garb": "Garbage", "proj": "Projectile", "ctrl": "DeviceControl", "lifi": "DeviceLightFixture", "mach": "DeviceMachine",
    "plac": "Placeholder", "ssce": "SoundScenery", "actv": "ActorVariant", "actr": "Actor", "udlg": "Dialogue",
    "effe": "Effect", "part": "Particle", "pctl": "ParticleSystem", "cont": "Contrail", "ligh": "Light", "lsnd": "SoundLooping",
    "snd!": "Sound", "deca": "Decal", "font": "Font", "str#": "StringList", "ustr": "UnicodeStringList",
    "hud#": "HUDNumber", "DeLa": "UIWidgetDefinition", "matg": "Globals", "hmt ": "HUDMessageText", "foot": "MaterialEffects",
    "jpt!": "DamageEffect", "lens": "LensFlare", "elec": "Lightning", "glw!": "Glow", "mgs2": "LightVolume", "fog ": "Fog",
    "wind": "Wind", "devc": "InputDeviceDefaults", "item": "Item", "itmc": "ItemCollection", "phys": "Physics",
    "pphy": "PointPhysics", "tagc": "TagCollection", "trak": "CameraTrack", "flag": "Flag", "antr ": "ModelAnimations",
    "wphi": "WeaponHUDInterface", "grhi": "GrenadeHUDInterface", "unhi": "UnitHUDInterface", "hudg": "HUDGlobals",
    "mply": "MultiplayerScenarioDescription", "snde": "SoundEnvironment", "colo": "ColorTable", "metr": "Meter",
    "ant!": "Antenna", "coll ": "ModelCollisionGeometry", "weat": "WeatherParticleSystem", "dobc": "DetailObjectCollection",
    "lsnd ": "SoundLooping", "mod2": "Model", "obje": "Object", "unit": "Unit", "shdr": "Shader", "vcky": "VirtualKeyboard",
    "bloc": "Placeholder", "rain": "WeatherParticleSystem", "licn": "Light",
}


class Schema:
    def __init__(self):
        self.defs = {}
        for p in DEFS.glob("*.json"):
            for d in json.loads(p.read_text()):
                if isinstance(d, dict) and "name" in d:
                    self.defs[d["name"]] = d
        self._cache, self._size, self._deps = {}, {}, {}

    def size(self, t):
        if t in PRIM:
            return struct.calcsize("<" + PRIM[t])
        if t in VEC:
            return 4 * VEC[t]
        if t in INTVEC:
            return struct.calcsize("<" + INTVEC[t][0]) * INTVEC[t][1]
        if t in SIZES:
            return SIZES[t]
        d = self.defs[t]
        if d["type"] == "struct":
            return self.struct_size(t)
        return d.get("width", 16) // 8

    def struct_size(self, name):
        if name in self._size:
            return self._size[name]
        d = self.defs[name]
        n = d["size"] if "size" in d else sum(f[1] for f in self.fields(name).values())
        self._size[name] = d.get("size", n)
        return self._size[name]

    def fields(self, name):
        """{field name: (offset, size_total, field dict)} with inheritance and pads (pads omitted)."""
        if name in self._cache:
            return self._cache[name]
        d = self.defs[name]
        out, off = {}, 0
        if "inherits" in d:
            base = self.defs[d["inherits"]]
            out.update(self.fields(d["inherits"]))
            off = base.get("size") or self.struct_size(d["inherits"])
        for f in d["fields"]:
            if f["type"] == "pad":
                off += f["size"]
                continue
            n = f.get("count", 1) * (2 if f.get("bounds") else 1)
            sz = self.size(f["type"]) * n
            out[f["name"]] = (off, sz, f)
            off += sz
        self._cache[name] = out
        return out

    def has_deps(self, name):
        if name in self._deps:
            return self._deps[name]
        self._deps[name] = False
        r = False
        for _, _, f in self.fields(name).values():
            if f["type"] == "TagDependency":
                r = True
            elif f["type"] == "TagReflexive" and self.has_deps(f["struct"]):
                r = True
        self._deps[name] = r
        return r


SCHEMA = None


def schema():
    global SCHEMA
    if SCHEMA is None:
        SCHEMA = Schema()
    return SCHEMA


class Dep:
    def __init__(self, cls, path, tid, tag):
        self.cls, self.path, self.id, self.tag = cls, path, tid, tag

    def __repr__(self):
        return f"Dep({self.cls}:{self.path})" if self.tag else "Dep(null)"

    def __bool__(self):
        return self.tag is not None


class Data:
    """TagDataOffset: size + pointer into the map."""
    def __init__(self, m, size, ptr):
        self.m, self.size, self.ptr = m, size, ptr

    def bytes(self):
        return self.m.data[self.m.a2o(self.ptr):][:self.size] if self.size else b""


class Node:
    def __init__(self, m, struct_name, off):
        self.m, self.struct, self.off = m, struct_name, off
        self.f = schema().fields(struct_name)

    def __getattr__(self, name):
        if name.startswith("_"):
            raise AttributeError(name)
        return self[name.replace("_", " ")]

    def __contains__(self, k):
        return k in self.f

    def keys(self):
        return list(self.f)

    def __getitem__(self, key):
        off, _, f = self.f[key]
        return self.m.decode(f, self.off + off)

    def get(self, key, default=None):
        return self[key] if key in self.f else default

    def to_dict(self, depth=1):
        out = {}
        for k in self.f:
            v = self[k]
            if isinstance(v, list) and v and isinstance(v[0], Node):
                out[k] = [n.to_dict(depth - 1) for n in v] if depth > 0 else f"[{len(v)} x {v[0].struct}]"
            else:
                out[k] = v if not isinstance(v, Data) else f"<data {v.size}>"
        return out


class Tag:
    def __init__(self, m, index, cls, tid, path, ptr):
        self.m, self.index, self.cls, self.id, self.path, self.ptr = m, index, cls, tid, path, ptr
        self._node = None

    @property
    def node(self):
        if self._node is None:
            self._node = Node(self.m, CLASS_STRUCT[self.cls], self.m.a2o(self.ptr))
        return self._node

    def __repr__(self):
        return f"{self.cls}:{self.path}"


class HaloMap:
    def __init__(self, raw):
        if raw[:4] != b"daeh":
            raise ValueError("not a Halo cache file")
        ver, length, _, tag_offset, _ = struct.unpack_from("<5I", raw, 4)
        if ver != 5:
            raise ValueError("only Xbox cache version 5 supported")
        self.data = raw[:HEADER] + zlib.decompressobj().decompress(raw[HEADER:])
        if len(self.data) != length:
            raise ValueError("decompressed size mismatch")
        self.tag_offset = tag_offset
        self.regions = []  # extra (addr_lo, addr_hi, file_off) windows, e.g. BSP data
        array, scnr_id, _, count = struct.unpack_from("<4I", self.data, tag_offset)
        self.scenario_id = scnr_id
        self.tags, self.by_id = [], {}
        for i in range(count):
            o = self.a2o(array) + i * 32
            cls = self.data[o:o + 4][::-1].decode("latin-1")
            tid, path, ptr = struct.unpack_from("<III", self.data, o + 12)
            t = Tag(self, i, cls, tid, self.cstr(path), ptr)
            self.tags.append(t)
            self.by_id[tid] = t

    def a2o(self, addr):
        for lo, hi, off in self.regions:
            if lo <= addr < hi:
                return off + addr - lo
        return self.tag_offset + (addr - BASE_ADDR)

    def cstr(self, addr, n=256):
        o = self.a2o(addr)
        return self.data[o:o + n].split(b"\0")[0].decode("latin-1")

    def find(self, cls, substr=""):
        return [t for t in self.tags if t.cls == cls and substr in t.path]

    def tag(self, cls, path):
        for t in self.tags:
            if t.cls == cls and t.path == path:
                return t
        raise KeyError((cls, path))

    def decode(self, f, o):
        t, d = f["type"], self.data
        n = f.get("count", 1) * (2 if f.get("bounds") else 1)
        if t in PRIM:
            v = struct.unpack_from("<%d%s" % (n, PRIM[t]), d, o)
            return v[0] if n == 1 else v
        if t in VEC:
            v = struct.unpack_from("<%df" % (VEC[t] * n), d, o)
            return v if n == 1 else [v[i * VEC[t]:(i + 1) * VEC[t]] for i in range(n)]
        if t in INTVEC:
            c, k = INTVEC[t]
            return struct.unpack_from("<%d%s" % (k * n, c), d, o)
        if t == "TagString":
            return d[o:o + 32].split(b"\0")[0].decode("latin-1")
        if t == "TagFourCC":
            return d[o:o + 4][::-1].decode("latin-1")
        if t == "TagDependency":
            cls, _, _, tid = struct.unpack_from("<IIII", d, o)
            tag = self.by_id.get(tid)
            return Dep(cls.to_bytes(4, "big").decode("latin-1"), tag.path if tag else None, tid, tag)
        if t == "TagReflexive":
            count, ptr = struct.unpack_from("<II", d, o)
            if not count:
                return []
            base, es = self.a2o(ptr), schema().struct_size(f["struct"])
            return [Node(self, f["struct"], base + i * es) for i in range(count)]
        if t == "TagDataOffset":
            size, _, _, ptr = struct.unpack_from("<IIII", d, o)
            return Data(self, size, ptr)
        if t == "ScenarioScriptNodeValue":
            return struct.unpack_from("<I", d, o)[0]
        defn = schema().defs[t]  # enum / bitfield
        w = defn.get("width", 16)
        v = struct.unpack_from("<" + {8: "B", 16: "H", 32: "I"}[w], d, o)[0]
        if defn["type"] == "enum":
            opts = defn["options"]
            return opts[v] if v < len(opts) else v
        return v

    def deps(self, node):
        """Every non-null Dep reachable from a node (recursing into reflexives that can hold deps)."""
        sc = schema()
        out = []
        for k, (off, _, f) in node.f.items():
            if f["type"] == "TagDependency":
                dp = self.decode(f, node.off + off)
                if dp:
                    out.append(dp)
            elif f["type"] == "TagReflexive" and sc.has_deps(f["struct"]):
                for ch in node[k]:
                    out.extend(self.deps(ch))
        return out


class MissingConfig(SystemExit):
    """A key of config/config.local (or its environment variable) is not set. A SystemExit and nothing else: a converter on the command line ends with the message, and no
    `except Exception` (sfx_areas scenario_bsp_names, sfx_use kind_skip_mask) swallows it into an empty result. Tests ask tests/xiso_config.py, which turns it into a skip naming the key."""


def config():
    cfg = {}
    p = ROOT / "config" / "config.local"
    if p.exists():
        for line in p.read_text().splitlines():
            if "=" in line and not line.startswith("#"):
                k, v = line.split("=", 1)
                cfg[k.strip()] = v.strip()
    cfg.update({k: v for k, v in os.environ.items() if k in ("HALO_XISO", "HALO2_XISO", "HALO_PC_DIR", "FFMPEG")})   # the environment wins over config/config.local
    return cfg


def audio_dir(name="a10"):
    """Where convert_audio.py writes a map's audio: a10 keeps the original shared folder (its campaign tools read it there),
    every other map its own assets_build/<map>/audio."""
    return ROOT / "assets_build" / "audio" if name == "a10" else ROOT / "assets_build" / name / "audio"


def load_map(name="a10"):
    """Decompressed map is cached next to build output (reading 175MB from the ISO is slow)."""
    import pc_map
    if name in pc_map.PC_MP_MAPS:
        return pc_map.load_pc_map(name)
    image = config().get("HALO_XISO")
    if not image:
        raise MissingConfig("HALO_XISO not set (environment variable, or config/config.local: the launcher's setup writes it)")
    with XIso(image) as iso:
        return HaloMap(iso.read_file(f"maps/{name}.map"))


def reachable(m, skip_classes=("sbsp",)):
    """Set of tag ids reachable from the scenario and globals through dependency fields."""
    seen, stack = set(), [t for t in m.tags if t.id == m.scenario_id] + m.find("matg")
    while stack:
        t = stack.pop()
        if t.id in seen:
            continue
        seen.add(t.id)
        if t.cls not in CLASS_STRUCT or t.cls in skip_classes:
            continue
        for dp in m.deps(t.node):
            stack.append(dp.tag)
    return seen


def inventory(name, out_dir):
    from collections import Counter
    m = load_map(name)
    counts = Counter(t.cls for t in m.tags)
    unknown = sorted(c for c in counts if c not in CLASS_STRUCT)
    print(f"{name}: {len(m.tags)} tags, {len(counts)} classes")
    for c, n in counts.most_common():
        print(f"  {c!r:8} {n:5}{'  (no struct mapping)' if c in unknown else ''}")
    # reachability from the scenario + globals
    root = [t for t in m.tags if t.id == m.scenario_id] + m.find("matg")
    seen, stack, missing = set(), list(root), 0
    while stack:
        t = stack.pop()
        if t.id in seen:
            continue
        seen.add(t.id)
        if t.cls not in CLASS_STRUCT or t.cls == "sbsp":
            continue  # BSP data lives in its own address window (handled by the BSP converter)
        try:
            for dp in m.deps(t.node):
                stack.append(dp.tag)
        except Exception as e:  # noqa: BLE001
            missing += 1
            print(f"  parse error {t}: {e}")
    reach = [t for t in m.tags if t.id in seen]
    print(f"reachable from scnr+matg: {len(reach)}/{len(m.tags)}  (parse errors {missing})")
    out = Path(out_dir)
    out.mkdir(parents=True, exist_ok=True)
    manifest = {"map": name, "tags": [[t.index, t.cls, t.path, t.id in seen] for t in m.tags],
                "counts": counts.most_common(), "unmapped_classes": unknown}
    (out / "tag_manifest.json").write_text(json.dumps(manifest, indent=1))
    print("wrote", out / "tag_manifest.json")


def main(argv):
    if not argv or argv[0] not in ("inventory", "dump"):
        sys.exit(__doc__)
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    if argv[0] == "inventory":
        inventory(name, ROOT / "assets_build" / name)
    else:
        m = load_map(name)
        for t in m.find(argv[1], argv[2] if len(argv) > 2 else "")[:3]:
            print(t)
            print(json.dumps(t.node.to_dict(1), indent=1, default=repr)[:6000])


if __name__ == "__main__":
    main(sys.argv[1:])
