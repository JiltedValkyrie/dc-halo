#!/usr/bin/env python3
"""Windows cutscene editor. Run with: python tools/cutscene_editor.py"""
from __future__ import annotations

import json
import math
from pathlib import Path
import struct
import sys
import tkinter as tk
from tkinter import messagebox, simpledialog, ttk

try:
    from PIL import Image, ImageStat, ImageTk
except ImportError:  # App startup displays the dependency message.
    Image = ImageStat = ImageTk = None

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets_build" / "a10"
EXPORT = ROOT / "export" / "3d"
IMPORT = ROOT / "import" / "3d"
sys.path.insert(0, str(ROOT / "tools" / "assets"))
from cutscene_profiles import ProfileStore, actor_override, set_actor_override

# Host editor uses NumPy for OBJ storage and camera projection; WGL sends cached
# meshes to the Windows OpenGL driver. SH4ZAM serves the Dreamcast C runtime.
try:
    import numpy as np
except ImportError:
    np = None

EVENT = struct.Struct("<4I8f")
SCENE_ROW = struct.Struct("<4I")
KINDS = {
    "biped": {"characters"}, "vehicle": {"vehicles", "scenery"},
    "weapon": {"weapons"}, "equipment": {"powerups", "weapons"},
    "machine": {"devices", "scenery"}, "control": {"devices", "scenery"},
    "scenery": {"scenery", "devices", "powerups", "effects", "cinematics"},
}
REPRESENTATIONS = ("source", "mesh", "card")


def signed_short(value: int) -> int:
    value &= 0xFFFF
    return value - 65536 if value >= 32768 else value


class AssetCatalog:
    def __init__(self):
        self.inventory = json.loads((ASSETS / "campaign" / "inventory.json").read_text(encoding="utf-8"))
        self.models = json.loads((ASSETS / "models.json").read_text(encoding="utf-8"))
        self.model_by_tag = {int(row["tag"]): row for row in self.models}
        self.tag_by_name = {row["name"].casefold(): int(row["tag"]) for row in self.models}
        self.names = self.inventory["object names"]
        self.geometry: dict[int, dict] = {}
        self.environment_cache = {}
        self.card_photo_cache = {}
        self.card_paths = {}
        preview = ASSETS / "preview"
        for path in preview.glob("impostor_*.png"):
            prefix = path.name.split("_", 2)[1]
            if prefix.isdigit():
                self.card_paths.setdefault(int(prefix), path)
        self.impostors = json.loads((ASSETS / "impostors.json").read_text(encoding="utf-8"))
        for row in self.impostors:
            tag = int(row["tag"])
            if tag not in self.card_paths and not row.get("skipped"):
                self.card_paths[tag] = None

    def compatible_models(self, object_index: int, current_tag: int):
        name = self.names[object_index] if 0 <= object_index < len(self.names) else {}
        allowed = KINDS.get(name.get("object type"), {"characters", "vehicles", "weapons", "devices", "scenery"})
        rows = [row for row in self.models if row["name"].split("\\", 1)[0] in allowed]
        if current_tag in self.model_by_tag and all(int(row["tag"]) != current_tag for row in rows):
            rows.append(self.model_by_tag[current_tag])
        return sorted(rows, key=lambda row: row["name"].casefold())

    def model_path(self, tag: int) -> Path | None:
        row = self.model_by_tag.get(int(tag))
        if not row:
            return None
        parts = row["name"].replace("\\", "/").split("/")
        if len(parts) < 2:
            return None
        category, name = parts[0], parts[-1]
        rel = Path(category) / name / f"{name}.obj"
        for root in (IMPORT, EXPORT):
            path = root / rel
            if path.is_file():
                return path
        return None

    def environment(self, bsp_index: int):
        if bsp_index in self.environment_cache:
            return self.environment_cache[bsp_index]
        inventory = json.loads((ASSETS / "campaign" / "inventory.json").read_text(encoding="utf-8"))
        references = inventory.get("structure bsps", [])
        if not 0 <= bsp_index < len(references):
            return None
        tag_path = references[bsp_index]["structure bsp"]["path"].split("\\")[-1]
        rel = Path("level") / tag_path / f"{tag_path}.obj"
        path = next((root / rel for root in (IMPORT, EXPORT) if (root / rel).is_file()), None)
        if path is None:
            self.environment_cache[bsp_index] = None
            return None
        # Read only a regular sample of BSP triangles; large a10 BSP exports have
        # millions of faces, while an editor backdrop needs a few thousand.
        try:
            with path.open("r", encoding="utf-8", errors="replace") as source:
                face_count = sum(1 for line in source if line.startswith("f "))
            stride = max(1, math.ceil(face_count / 3200))
            selected_faces, needed, needed_uv, mtl_file = [], set(), set(), None
            current, face_number, vertex_count, uv_count = "default", 0, 0, 0
            with path.open("r", encoding="utf-8", errors="replace") as source:
                for line in source:
                    fields = line.split()
                    if not fields:
                        continue
                    if fields[0] == "v":
                        vertex_count += 1
                    elif fields[0] == "vt":
                        uv_count += 1
                    elif fields[0] == "mtllib" and len(fields) > 1:
                        mtl_file = (path.parent / fields[1]).resolve()
                    elif fields[0] == "usemtl" and len(fields) > 1:
                        current = fields[1]
                    elif fields[0] == "f" and len(fields) >= 4:
                        if face_number % stride == 0:
                            indices, uv_indices = [], []
                            for token in fields[1:]:
                                corners = token.split("/")
                                value = int(corners[0])
                                indices.append(value - 1 if value > 0 else vertex_count + value)
                                uv_value = int(corners[1]) if len(corners) > 1 and corners[1] else 0
                                uv_indices.append(uv_value - 1 if uv_value > 0 else uv_count + uv_value if uv_value < 0 else -1)
                            for i in range(1, len(indices) - 1):
                                tri = (indices[0], indices[i], indices[i + 1])
                                uv_tri = (uv_indices[0], uv_indices[i], uv_indices[i + 1])
                                selected_faces.append((tri, uv_tri, current))
                                needed.update(tri)
                                needed_uv.update(index for index in uv_tri if index >= 0)
                        face_number += 1
            original_vertex_count = original_uv_count = 0
            vertices, uv_coords, remap, uv_remap = [], [], {}, {}
            positive_needed = {index for index in needed if index >= 0}
            with path.open("r", encoding="utf-8", errors="replace") as source:
                for line in source:
                    if not line.startswith(("v ", "vt ")):
                        continue
                    fields = line.split()
                    if fields[0] == "v":
                        if len(fields) >= 4:
                            index = original_vertex_count
                            if index in positive_needed:
                                remap[index] = len(vertices)
                                vertices.append((float(fields[1]), float(fields[2]), float(fields[3])))
                        original_vertex_count += 1
                    elif fields[0] == "vt":
                        if len(fields) >= 3 and original_uv_count in needed_uv:
                            uv_remap[original_uv_count] = len(uv_coords)
                            uv_coords.append((float(fields[1]), float(fields[2])))
                        original_uv_count += 1
            if not vertices:
                return None
            faces = [(tuple(remap[index] for index in tri),
                      tuple(uv_remap.get(index, -1) for index in uv_tri), material)
                     for tri, uv_tri, material in selected_faces if all(index in remap for index in tri)]
            coords = np.asarray(vertices, dtype=np.float32)
            centre = (coords.min(axis=0) + coords.max(axis=0)) * 0.5
            radius = float(np.linalg.norm(coords - centre, axis=1).max())
            materials = {"default": ((87, 100, 111), None)}
            if mtl_file and mtl_file.is_file():
                materials.update(self._read_materials(mtl_file))
            result = {"vertices": coords, "uvs": np.asarray(uv_coords, dtype=np.float32),
                      "faces": faces, "materials": materials,
                      "centre": centre, "radius": max(radius, 0.1), "path": path}
        except (OSError, ValueError):
            result = None
        self.environment_cache[bsp_index] = result
        return result

    def model(self, tag: int):
        if tag in self.geometry:
            return self.geometry[tag]
        path = self.model_path(tag)
        if not path:
            return None
        vertices, uvs = [], []
        faces = []
        materials = {"default": ((150, 160, 176), None)}
        current = "default"
        mtl_file = None
        try:
            with path.open("r", encoding="utf-8", errors="replace") as source:
                for line in source:
                    parts = line.split()
                    if not parts:
                        continue
                    if parts[0] == "mtllib" and len(parts) > 1:
                        mtl_file = (path.parent / parts[1]).resolve()
                    elif parts[0] == "v" and len(parts) >= 4:
                        vertices.append((float(parts[1]), float(parts[2]), float(parts[3])))
                    elif parts[0] == "vt" and len(parts) >= 3:
                        uvs.append((float(parts[1]), float(parts[2])))
                    elif parts[0] == "usemtl" and len(parts) > 1:
                        current = parts[1]
                    elif parts[0] == "f" and len(parts) >= 4:
                        indices, uv_indices = [], []
                        for token in parts[1:]:
                            corners = token.split("/")
                            idx = int(corners[0])
                            indices.append(idx - 1 if idx > 0 else len(vertices) + idx)
                            uv_idx = int(corners[1]) if len(corners) > 1 and corners[1] else 0
                            uv_indices.append(uv_idx - 1 if uv_idx > 0 else len(uvs) + uv_idx if uv_idx < 0 else -1)
                        for i in range(1, len(indices) - 1):
                            tri = (indices[0], indices[i], indices[i + 1])
                            if min(tri) >= 0 and max(tri) < len(vertices):
                                faces.append((tri, (uv_indices[0], uv_indices[i], uv_indices[i + 1]), current))
        except (OSError, ValueError):
            return None
        if not vertices or not faces:
            return None
        if mtl_file and mtl_file.is_file():
            materials.update(self._read_materials(mtl_file))
        coords = np.asarray(vertices, dtype=np.float32) if np is not None else vertices
        arr = np.asarray(vertices, dtype=np.float32) if np is not None else None
        if arr is not None:
            centre = (arr.min(axis=0) + arr.max(axis=0)) * 0.5
            radius = float(np.linalg.norm(arr - centre, axis=1).max())
        else:
            centre, radius = (0.0, 0.0, 0.0), 1.0
        result = {"vertices": coords, "uvs": np.asarray(uvs, dtype=np.float32) if np is not None else uvs,
                  "faces": faces, "materials": materials,
                  "centre": centre, "radius": max(radius, 0.1), "path": path}
        self.geometry[tag] = result
        return result

    @staticmethod
    def _read_materials(path: Path):
        rows = {}
        current = None
        texture = None
        kd = (0.65, 0.7, 0.75)
        try:
            lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
        except OSError:
            return rows
        for line in lines + ["newmtl __end"]:
            fields = line.split()
            if not fields:
                continue
            if fields[0] == "newmtl":
                if current:
                    rows[current] = AssetCatalog._material_data(path.parent, texture, kd)
                current = fields[1] if len(fields) > 1 else None
                texture, kd = None, (0.65, 0.7, 0.75)
            elif fields[0] == "Kd" and len(fields) >= 4:
                try:
                    kd = tuple(max(0.0, min(1.0, float(v))) for v in fields[1:4])
                except ValueError:
                    pass
            elif fields[0] == "map_Kd" and len(fields) >= 2:
                texture = fields[-1]
        return rows

    @staticmethod
    def _material_data(folder: Path, texture: str | None, kd):
        image = None
        if texture and Image is not None:
            try:
                image = Image.open((folder / texture).resolve()).convert("RGBA")
                sample = image.convert("RGB")
                sample.thumbnail((32, 32))
                avg = ImageStat.Stat(sample).mean
                colour = tuple(max(22, min(255, round(avg[i] * kd[i]))) for i in range(3))
                return colour, image
            except OSError:
                pass
        return tuple(max(22, min(255, round(c * 255))) for c in kd), image

    def card_image(self, tag: int, size: int):
        if Image is None or ImageTk is None:
            return None
        key = (int(tag), int(size))
        if key in self.card_photo_cache:
            return self.card_photo_cache[key]
        path = self.card_paths.get(int(tag))
        if not path or not Path(path).is_file():
            return None
        try:
            image = Image.open(path).convert("RGBA")
            image.thumbnail((size, size), Image.Resampling.LANCZOS)
            photo = ImageTk.PhotoImage(image)
        except OSError:
            return None
        self.card_photo_cache[key] = photo
        return photo


class CinematicData:
    def __init__(self):
        path = ASSETS / "campaign" / "cinematics.bin"
        data = path.read_bytes()
        if len(data) < 24 or data[:4] != b"DCCI":
            raise ValueError("cinematics.bin missing or invalid; build campaign assets first")
        magic, version, scene_count, event_count, event_size, _ = struct.unpack_from("<4s5I", data)
        if version != 1 or scene_count != 3 or event_size != EVENT.size:
            raise ValueError("editor does not support this cinematic binary version")
        expected = 24 + scene_count * 16 + event_count * event_size
        if expected != len(data):
            raise ValueError("cinematics.bin has invalid event ranges")
        self.scenes = []
        for i in range(scene_count):
            first, count, ticks, bsp = SCENE_ROW.unpack_from(data, 24 + i * 16)
            self.scenes.append({"first": first, "count": count, "ticks": ticks, "bsp": bsp})
        base = 24 + scene_count * 16
        self.events = [EVENT.unpack_from(data, base + i * EVENT.size) for i in range(event_count)]

    def actors_at(self, scene_index: int, tick: int):
        scene = self.scenes[scene_index]
        active = {}
        bsp = scene["bsp"]
        end = scene["first"] + scene["count"]
        for event in self.events[scene["first"]:end]:
            etick, op, arg, aux, *values = event
            if etick > tick:
                break
            if op == 1:  # BSP
                bsp = arg
            elif op == 2:  # CAMERA carries the source structure BSP in aux
                bsp = aux
            elif op == 3:  # CREATE
                active[arg] = {"object_index": arg, "model_tag": aux, "position": tuple(values[:3]),
                               "yaw": values[3], "pitch": values[4], "roll": values[5], "scale": values[6],
                               "kind": int(values[7]) & 15, "variant": 0, "representation": "source"}
            elif op == 4:  # DESTROY
                active.pop(arg, None)
            elif op == 5 and arg in active:  # MOVE
                active[arg]["position"] = tuple(values[:3])
                active[arg]["yaw"], active[arg]["pitch"], active[arg]["roll"] = values[3:6]
            elif op == 6 and arg in active:  # SCALE
                active[arg]["scale"] = values[0]
            elif op == 10:  # CLEAR
                active.clear()
            elif op == 15 and arg in active:  # VARIANT
                active[arg]["variant"] = signed_short(aux)
            elif op == 18 and arg in active:  # editor representation override
                active[arg]["representation"] = {1: "mesh", 2: "card"}.get(aux, "source")
        return active, bsp

    def first_actor_tick(self, scene_index: int) -> int:
        scene = self.scenes[scene_index]
        end = scene["first"] + scene["count"]
        for event in self.events[scene["first"]:end]:
            if event[1] == 3:
                return event[0]
        return 0


from cutscene_gl import GpuViewport as Viewport


class CutsceneEditor(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Halo: DCE Cutscene Editor")
        self.geometry("1460x900")
        self.minsize(1050, 680)
        self.configure(background="#20262d")
        self.style = ttk.Style(self)
        self.style.theme_use("clam")
        self.style.configure("TFrame", background="#20262d")
        self.style.configure("TLabel", background="#20262d", foreground="#e4e9ee")
        self.style.configure("TButton", padding=(8, 5))
        self.style.configure("TCombobox", fieldbackground="#f1f3f5")
        self.style.configure("Treeview", background="#171c22", fieldbackground="#171c22", foreground="#e4e9ee",
                             rowheight=25, borderwidth=0)
        self.style.configure("Treeview.Heading", background="#303943", foreground="#dbe3ea")
        try:
            if not (ASSETS / "models.json").is_file():
                raise FileNotFoundError("Dreamcast assets missing. Run the asset build first.")
            self.catalog = AssetCatalog()
            self.cinematics = CinematicData()
            self.store = ProfileStore(ASSETS)
            self.profile = self.store.load_working()
        except Exception as exc:
            messagebox.showerror("Cutscene editor", str(exc))
            self.destroy()
            raise
        self.scene_index = 0
        self.scene_name = tk.StringVar(value="x10")
        self.show_bsp_var = tk.BooleanVar(value=False)
        self.current_bsp = self.cinematics.scenes[0]["bsp"]
        self.selected_id = None
        self.current_tick = 0
        self.actors = {}
        self.version_var = tk.StringVar()
        self.model_var = tk.StringVar()
        self.variant_var = tk.StringVar()
        self.rep_var = tk.StringVar()
        self.status_var = tk.StringVar(value="Ready. RMB + WASD fly • Q/E lift • Shift fast • MMB pan • wheel zoom • F focus")
        self._make_ui()
        self._refresh_versions()
        self.current_tick = self.cinematics.first_actor_tick(self.scene_index)
        self._refresh_timeline()
        self.viewport.focus_scene()
        self.bind("<KeyPress-f>", lambda e: self.viewport.focus_selected())
        self.bind("<KeyPress-F>", lambda e: self.viewport.focus_selected())
        self.bind("<Configure>", lambda e: self.viewport.draw() if hasattr(self, "viewport") else None)

    def _make_ui(self):
        top = ttk.Frame(self, padding=(8, 8, 8, 6))
        top.pack(fill="x")
        ttk.Label(top, text="Scene").pack(side="left", padx=(0, 6))
        scene = ttk.Combobox(top, textvariable=self.scene_name, values=("x10", "x20", "x30"), state="readonly", width=8)
        scene.pack(side="left")
        scene.bind("<<ComboboxSelected>>", self._scene_changed)
        ttk.Checkbutton(top, text="Show BSP", variable=self.show_bsp_var,
                        command=self._toggle_bsp).pack(side="left", padx=(8, 0))
        ttk.Separator(top, orient="vertical").pack(side="left", fill="y", padx=10)
        ttk.Label(top, text="Saved version").pack(side="left", padx=(0, 6))
        self.version_combo = ttk.Combobox(top, textvariable=self.version_var, state="readonly", width=24)
        self.version_combo.pack(side="left")
        ttk.Button(top, text="Load version", command=self.load_version).pack(side="left", padx=4)
        ttk.Button(top, text="Save as version…", command=self.save_version).pack(side="left", padx=4)
        ttk.Button(top, text="Defaults", command=self.defaults).pack(side="left", padx=4)
        ttk.Button(top, text="Build with this version", command=self.pin_build_version).pack(side="left", padx=(10, 4))
        self.build_label = ttk.Label(top, text="")
        self.build_label.pack(side="left", padx=8)

        body = ttk.Panedwindow(self, orient="horizontal")
        body.pack(fill="both", expand=True, padx=8, pady=(0, 8))
        left = ttk.Frame(body, padding=6, width=225)
        centre = ttk.Frame(body, padding=4)
        right = ttk.Frame(body, padding=10, width=280)
        body.add(left, weight=1)
        body.add(centre, weight=5)
        body.add(right, weight=1)
        ttk.Label(left, text="ACTORS AT PLAYHEAD", font=("Segoe UI", 9, "bold")).pack(anchor="w", pady=(2, 8))
        self.actor_tree = ttk.Treeview(left, columns=("model",), show="tree headings", selectmode="browse")
        self.actor_tree.heading("#0", text="Actor")
        self.actor_tree.heading("model", text="Model")
        self.actor_tree.column("#0", width=138, stretch=True)
        self.actor_tree.column("model", width=74, stretch=False)
        self.actor_tree.pack(fill="both", expand=True)
        self.actor_tree.bind("<<TreeviewSelect>>", self._tree_select)

        self.viewport = Viewport(centre, self)
        self.viewport.pack(fill="both", expand=True)
        timeline = ttk.Frame(centre, padding=(0, 7, 0, 0))
        timeline.pack(fill="x")
        self.time_label = ttk.Label(timeline, text="00:00.00 / 00:00.00", width=22)
        self.time_label.pack(side="left")
        self.timeline = ttk.Scale(timeline, from_=0, to=1, orient="horizontal", command=self._time_changed)
        self.timeline.pack(side="left", fill="x", expand=True)
        self.play_button = ttk.Button(timeline, text="Play", command=self.toggle_play)
        self.play_button.pack(side="left", padx=(6, 0))
        self.playing = False

        ttk.Label(right, text="ACTOR SETTINGS", font=("Segoe UI", 9, "bold")).pack(anchor="w", pady=(0, 12))
        self.selected_label = ttk.Label(right, text="Select actor in viewport or list", wraplength=250)
        self.selected_label.pack(anchor="w", pady=(0, 12))
        ttk.Label(right, text="3D model").pack(anchor="w")
        self.model_combo = ttk.Combobox(right, textvariable=self.model_var, state="readonly", height=24)
        self.model_combo.pack(fill="x", pady=(3, 10))
        self.model_combo.bind("<<ComboboxSelected>>", self._model_changed)
        ttk.Label(right, text="Source variant / permutation").pack(anchor="w")
        self.variant_spin = tk.Spinbox(right, from_=-32768, to=32767, textvariable=self.variant_var,
                                       bg="#f1f3f5", fg="#121820", command=self.apply_actor_settings)
        self.variant_spin.pack(fill="x", pady=(3, 10))
        self.variant_spin.bind("<Return>", lambda e: self.apply_actor_settings())
        ttk.Label(right, text="Draw as").pack(anchor="w")
        self.rep_combo = ttk.Combobox(right, textvariable=self.rep_var,
                                      values=("source", "mesh", "card"), state="readonly")
        self.rep_combo.pack(fill="x", pady=(3, 10))
        self.rep_combo.bind("<<ComboboxSelected>>", lambda e: self.apply_actor_settings())
        self.card_preview_label = ttk.Label(right, text="Card preview")
        self.card_preview_label.pack(anchor="w", pady=(12, 4))
        self.card_preview = ttk.Label(right, text="No card preview", anchor="center")
        self.card_preview.pack(fill="x", ipady=34)
        self.card_limit_label = ttk.Label(right, text="", wraplength=250, foreground="#e6bc77")
        self.card_limit_label.pack(anchor="w", pady=(5, 0))
        ttk.Button(right, text="Focus actor  (F)", command=self.viewport.focus_selected).pack(fill="x", pady=(14, 5))
        ttk.Button(right, text="Apply actor settings", command=self.apply_actor_settings).pack(fill="x")
        ttk.Label(right, text="Model cards use converted Dreamcast atlases.\nVariants follow source region rules.",
                  wraplength=250, foreground="#aebbc6").pack(anchor="w", pady=(14, 0))

        ttk.Label(self, textvariable=self.status_var, anchor="w", padding=(10, 5)).pack(fill="x")

    def _refresh_versions(self):
        versions = self.store.versions()
        self.version_by_name = {(row["name"] + "  [STALE]" if row["stale"] else row["name"]): row for row in versions}
        self.version_combo.configure(values=tuple(self.version_by_name))
        if self.version_var.get() not in self.version_by_name:
            self.version_var.set(next(iter(self.version_by_name), ""))
        chosen = self.store.project.get("build_version_id")
        row = next((item for item in versions if item["id"] == chosen), None)
        suffix = " [STALE]" if row and row["stale"] else ""
        self.build_label.configure(text=f"Build: {row['name'] + suffix if row else 'not selected'}")

    def _scene_changed(self, _event=None):
        self.scene_index = ("x10", "x20", "x30").index(self.scene_name.get())
        self.current_tick = self.cinematics.first_actor_tick(self.scene_index)
        self._refresh_timeline()
        self.selected_id = None
        self._refresh_actor_list()

    def _toggle_bsp(self):
        if self.show_bsp_var.get() and not self.actors:
            environment = self.catalog.environment(self.current_bsp)
            if environment:
                self.viewport.target = environment["centre"]
                self.viewport.distance = max(20.0, min(1000.0, environment["radius"] * 1.25))
        self.viewport.draw()

    def _refresh_timeline(self):
        ticks = self.cinematics.scenes[self.scene_index]["ticks"]
        self.timeline.configure(to=max(1, ticks))
        self.timeline.set(self.current_tick)
        self._set_playhead(int(self.current_tick))

    def _time_changed(self, value):
        self.playing = False
        self.play_button.configure(text="Play")
        self.current_tick = int(float(value))
        self._set_playhead(self.current_tick)

    def _set_playhead(self, tick):
        self.actors, self.current_bsp = self.cinematics.actors_at(self.scene_index, tick)
        for actor in self.actors.values():
            override = actor_override(self.profile, self.scene_name.get(), actor["object_index"])
            actor["source_model_tag"] = actor["model_tag"]
            if "model_tag" in override:
                actor["model_tag"] = int(override["model_tag"])
            actor["source_variant"] = actor["variant"]
            if "variant" in override:
                actor["variant"] = int(override["variant"])
            actor["source_representation"] = actor["representation"]
            actor["representation"] = override.get("representation", actor["representation"])
        self._refresh_actor_list()
        seconds = tick / 30.0
        duration = self.cinematics.scenes[self.scene_index]["ticks"] / 30.0
        self.time_label.configure(text=f"{seconds // 60:02.0f}:{seconds % 60:05.2f} / {duration // 60:02.0f}:{duration % 60:05.2f}")
        self.viewport.draw()

    def _refresh_actor_list(self):
        for item in self.actor_tree.get_children():
            self.actor_tree.delete(item)
        for object_index, actor in sorted(self.actors.items(), key=lambda item: self.actor_name(item[0]).casefold()):
            model = self.catalog.model_by_tag.get(actor["model_tag"], {}).get("name", "missing")
            self.actor_tree.insert("", "end", iid=str(object_index), text=self.actor_name(object_index),
                                   values=(model.split("\\")[-1],))
        if self.selected_id is not None and self.actor_tree.exists(str(self.selected_id)):
            self.actor_tree.selection_set(str(self.selected_id))
        elif self.selected_id not in self.actors:
            self.selected_id = None
        self._show_actor_settings()

    def actor_name(self, object_index):
        if 0 <= object_index < len(self.catalog.names):
            return self.catalog.names[object_index].get("name", f"Actor {object_index}")
        return f"Actor {object_index}"

    def _tree_select(self, _event=None):
        chosen = self.actor_tree.selection()
        if chosen and int(chosen[0]) != self.selected_id:
            self.select_actor(int(chosen[0]))

    def select_actor(self, object_index):
        if object_index not in self.actors or object_index == self.selected_id:
            return
        self.selected_id = object_index
        if self.actor_tree.exists(str(object_index)):
            self.actor_tree.selection_set(str(object_index))
            self.actor_tree.see(str(object_index))
        self._show_actor_settings()
        self.after_idle(self.viewport.draw)

    def selected_actor(self):
        return self.actors.get(self.selected_id)

    def _show_actor_settings(self):
        actor = self.selected_actor()
        if not actor:
            self.selected_label.configure(text="Select actor in viewport or list")
            self.model_combo.configure(values=())
            self.model_var.set("")
            self.variant_var.set("")
            self.rep_var.set("source")
            self.card_limit_label.configure(text="")
            self._show_card_preview(None)
            return
        self.selected_label.configure(text=f"{self.actor_name(self.selected_id)}  ·  {self.scene_name.get()}  ·  tag {actor['model_tag']}")
        compatible = self.catalog.compatible_models(self.selected_id, actor["model_tag"])
        self.model_choice_by_text = {f"{row['tag']}  {row['name']}": int(row["tag"]) for row in compatible}
        self.model_text_by_tag = {tag: name for name, tag in self.model_choice_by_text.items()}
        self.model_combo.configure(values=tuple(self.model_choice_by_text))
        self.model_var.set(self.model_text_by_tag.get(actor["model_tag"], ""))
        self.variant_var.set(str(actor["variant"]))
        self.rep_var.set(actor["representation"])
        self._show_card_preview(actor["model_tag"])
        if actor["representation"] == "card" and actor["variant"] != 0:
            self.card_limit_label.configure(text="This card atlas uses the model's first permutation. Nonzero variant affects mesh view, not the baked card.")
        else:
            self.card_limit_label.configure(text="")

    def _show_card_preview(self, tag):
        if tag is None:
            self.card_preview.configure(image="", text="No card preview")
            self.card_preview.image = None
            return
        photo = self.catalog.card_image(tag, 180)
        if photo:
            self.card_preview.configure(image=photo, text="")
            self.card_preview.image = photo
        elif tag in self.catalog.card_paths:
            self.card_preview.configure(image="", text="Card data exists; preview PNG missing")
            self.card_preview.image = None
        else:
            self.card_preview.configure(image="", text="No baked card for this model")
            self.card_preview.image = None

    def _model_changed(self, _event=None):
        self._show_card_preview(self.model_choice_by_text.get(self.model_var.get()))

    def apply_actor_settings(self):
        actor = self.selected_actor()
        if not actor:
            return
        try:
            model_tag = self.model_choice_by_text[self.model_var.get()]
            variant = int(self.variant_var.get().strip())
        except (KeyError, ValueError):
            self.status_var.set("Choose a listed model and a whole-number source variant.")
            return
        representation = self.rep_var.get()
        if representation not in REPRESENTATIONS:
            self.status_var.set("Unknown draw mode.")
            return
        model_info = self.catalog.model_by_tag.get(model_tag, {})
        is_vehicle = model_info.get("name", "").startswith(("vehicles\\", "scenery\\vehicles\\"))
        if representation == "card" and model_tag not in self.catalog.card_paths:
            self.status_var.set("This model has no baked Dreamcast card. Choose another model or use mesh.")
            return
        if representation == "mesh" and is_vehicle:
            self.status_var.set("Dreamcast cutscene vehicles need their card atlas. Choose source or card.")
            return
        source_variant = actor["source_variant"]
        model_override = model_tag if model_tag != actor["source_model_tag"] else None
        variant_override = variant if variant != source_variant else None
        set_actor_override(self.profile, self.scene_name.get(), self.selected_id, self.actor_name(self.selected_id),
                           model_override, variant_override, representation,
                           self.catalog.model_by_tag[model_tag]["name"] if model_override is not None else None)
        self.store.write_working(self.profile)
        self.status_var.set("Working settings saved. Save as version to pin this experiment for a build.")
        self._set_playhead(self.current_tick)

    def save_version(self):
        name = simpledialog.askstring("Save as version", "Name this settings version:", parent=self)
        if name is None:
            return
        try:
            self.profile = self.store.save_as_version(name, self.profile)
            self._refresh_versions()
            self.version_var.set(self.profile["name"])
            self.status_var.set(f"Saved immutable version: {self.profile['name']}")
        except Exception as exc:
            messagebox.showerror("Save as version", str(exc), parent=self)

    def load_version(self):
        name = self.version_var.get()
        row = self.version_by_name.get(name)
        if not row:
            return
        if messagebox.askyesno("Load version", f"Replace working settings with '{name}'?", parent=self):
            try:
                self.profile = self.store.activate_version(row["id"])
                self._set_playhead(self.current_tick)
                self.status_var.set(f"Loaded saved version: {name}")
            except Exception as exc:
                messagebox.showerror("Load version", str(exc), parent=self)

    def defaults(self):
        if not messagebox.askyesno("Defaults", "Reset all working settings to the backed-up extracted defaults?", parent=self):
            return
        self.profile = self.store.reset_defaults()
        self.selected_id = None
        self._set_playhead(self.current_tick)
        self.status_var.set("Working settings reset. Saved versions and defaults backup kept.")

    def pin_build_version(self):
        row = self.version_by_name.get(self.version_var.get())
        if not row:
            self.status_var.set("Save a version before selecting it for builds.")
            return
        if row["stale"]:
            messagebox.showerror("Build version", "This version came from different source assets. Save it as a new version after reloading current assets.", parent=self)
            return
        self.store.mark_build_version(row["id"])
        self._refresh_versions()
        self.status_var.set(f"Builds now use '{row['name']}'. Build start snapshots this saved version.")

    def visible_actors(self):
        return self.actors

    def _on_resize(self, _event=None):
        self.viewport.draw()

    def toggle_play(self):
        self.playing = not self.playing
        self.play_button.configure(text="Pause" if self.playing else "Play")
        if self.playing:
            self._play_step()

    def _play_step(self):
        if not self.playing:
            return
        end = self.cinematics.scenes[self.scene_index]["ticks"]
        if self.current_tick >= end:
            self.current_tick = 0
        else:
            self.current_tick = min(end, self.current_tick + 1)
        self.timeline.set(self.current_tick)
        self._set_playhead(self.current_tick)
        self.after(33, self._play_step)


def main():
    if np is None or Image is None:
        root = tk.Tk()
        root.withdraw()
        messagebox.showerror("Cutscene editor", "NumPy and Pillow are required for the 3D viewport, textures, and card previews. Install them with: python -m pip install numpy pillow")
        return 2
    app = CutsceneEditor()
    app.mainloop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
