"""GPU resources: textures (sRGB, mipmapped, anisotropic), interleaved VBO/VAO meshes, the BSP buffer, frame targets.

Everything here needs a current OpenGL 3.3 core context. All geometry goes up as whole numpy buffers (never per vertex)."""
import ctypes
import time

import numpy as np
from OpenGL import GL

GL_TEXTURE_MAX_ANISOTROPY = 0x84FE
GL_MAX_TEXTURE_MAX_ANISOTROPY = 0x84FF
INSTANCE_DTYPE = np.dtype([("m", "<f4", 16), ("id", "<u4"), ("pad", "<u4", 3)])   # 80 bytes: mat4 (columns) + entity id
INSTANCE_STRIDE = INSTANCE_DTYPE.itemsize
TRANSLUCENT_KINDS = (1, 2, 3, 4, 5)   # alpha, additive, alpha-tested, glass, multiply: drawn back to front after the opaque pass (the Dreamcast
                                       # has no punch-through list in this setup, so kind 3 blends too: level.c:2636)


def voidp(offset):
    return ctypes.c_void_p(int(offset))


class TextureStore:
    """bitmap tag / atlas -> GL texture. Loads are budgeted per frame (`pending` tells the caller to redraw soon)."""

    def __init__(self, catalog=None):
        self.catalog = catalog
        self._tex = {}            # key -> GL id, or 0 when the build has no such bitmap
        self._sizes = {}
        self.source = "pak"       # catalog.texture source: 'pak' = the Dreamcast's VQ texture, 'auto' = the full-resolution export
        self._stale = False       # the source changed: drop the other source's textures at the next frame (context current then)
        self.pending = False
        self._deadline = None
        self.samplers = {}
        max_aniso = 1.0
        try:
            max_aniso = float(GL.glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY))
        except Exception:  # noqa: BLE001
            pass
        self.max_aniso = max(1.0, min(16.0, max_aniso))
        for name, wrap in (("repeat", GL.GL_REPEAT), ("clamp", GL.GL_CLAMP_TO_EDGE)):
            s = GL.glGenSamplers(1)
            GL.glSamplerParameteri(s, GL.GL_TEXTURE_WRAP_S, wrap)
            GL.glSamplerParameteri(s, GL.GL_TEXTURE_WRAP_T, wrap)
            GL.glSamplerParameteri(s, GL.GL_TEXTURE_MIN_FILTER, GL.GL_LINEAR_MIPMAP_LINEAR)
            GL.glSamplerParameteri(s, GL.GL_TEXTURE_MAG_FILTER, GL.GL_LINEAR)
            if self.max_aniso > 1.0:
                GL.glSamplerParameterf(s, GL_TEXTURE_MAX_ANISOTROPY, self.max_aniso)
            self.samplers[name] = s

    def set_source(self, source):
        if source != self.source:
            self.source = source
            self._stale = True

    def begin_frame(self, budget=0.05):
        if self._stale:
            self._stale = False
            self.clear()
        self.pending = False
        self._deadline = time.perf_counter() + budget

    def set_catalog(self, catalog):
        if catalog is not self.catalog:
            self.catalog = catalog
            self.clear()

    def clear(self):
        for t in self._tex.values():
            if t:
                GL.glDeleteTextures(1, [t])
        self._tex.clear()
        self._sizes.clear()

    @staticmethod
    def upload(img, srgb=True, mipmaps=True):
        img = np.ascontiguousarray(img, np.uint8)
        h, w = img.shape[:2]
        t = int(GL.glGenTextures(1))
        GL.glBindTexture(GL.GL_TEXTURE_2D, t)
        GL.glPixelStorei(GL.GL_UNPACK_ALIGNMENT, 1)
        GL.glTexImage2D(GL.GL_TEXTURE_2D, 0, GL.GL_SRGB8_ALPHA8 if srgb else GL.GL_RGBA8, w, h, 0, GL.GL_RGBA,
                        GL.GL_UNSIGNED_BYTE, img)
        GL.glTexParameteri(GL.GL_TEXTURE_2D, GL.GL_TEXTURE_BASE_LEVEL, 0)
        if mipmaps:
            GL.glGenerateMipmap(GL.GL_TEXTURE_2D)
        else:
            GL.glTexParameteri(GL.GL_TEXTURE_2D, GL.GL_TEXTURE_MAX_LEVEL, 0)
        GL.glPixelStorei(GL.GL_UNPACK_ALIGNMENT, 4)      # Qt's glyph cache and QImage uploads assume the default
        return t

    def bitmap(self, tag):
        """GL texture id of a bitmap tag; None while its load is deferred to a later frame; 0 when the build has none."""
        key = ("bitmap", int(tag))
        hit = self._tex.get(key)
        if hit is not None:
            return hit
        if self._deadline is not None and time.perf_counter() > self._deadline:
            self.pending = True
            return None
        img = self.catalog.texture(int(tag), source=self.source) if self.catalog is not None else None
        tex = self.upload(img) if img is not None and img.size else 0
        self._tex[key] = tex
        if tex:
            self._sizes[key] = img.shape[1], img.shape[0]
        return tex

    def atlas(self, tag, card):
        key = ("atlas", int(tag))
        hit = self._tex.get(key)
        if hit is None:
            hit = self.upload(card.atlas)
            self._tex[key] = hit
            self._sizes[key] = card.atlas.shape[1], card.atlas.shape[0]
        return hit

    def size(self, key):
        return self._sizes.get(key, (1, 1))

    def bind(self, tex, clamp=False, unit=0):
        GL.glActiveTexture(GL.GL_TEXTURE0 + unit)
        GL.glBindTexture(GL.GL_TEXTURE_2D, tex)
        GL.glBindSampler(unit, self.samplers["clamp" if clamp else "repeat"])

    def dispose(self):
        self.clear()
        for s in self.samplers.values():
            GL.glDeleteSamplers(1, [s])
        self.samplers.clear()


class BatchGL:
    """One draw range of a mesh: a model's part-material (all parts sharing a material are contiguous in the IBO)."""
    __slots__ = ("material", "offset", "count", "kind", "two_sided", "bitmap", "clamp")

    def __init__(self, material, offset, count, kind, two_sided, bitmap, clamp):
        self.material, self.offset, self.count = material, offset, count
        self.kind, self.two_sided, self.bitmap, self.clamp = kind, two_sided, bitmap, clamp


class MeshGL:
    """A model on the GPU: interleaved pos3 nrm3 uv2 VBO, uint32 IBO, one VAO (attribs 0-2) plus the per-instance attribs 3-7
    that `point_instances` aims at a stream VBO."""

    def __init__(self, positions, normals, uvs, indices, batches, bmin, bmax, name=""):
        self.name = name
        self.bmin = np.asarray(bmin, np.float64)
        self.bmax = np.asarray(bmax, np.float64)
        self.centre = (self.bmin + self.bmax) * 0.5
        self.radius = float(np.linalg.norm(self.bmax - self.bmin) * 0.5)
        self.batches = batches
        self.has_translucent = any(b.kind in TRANSLUCENT_KINDS for b in batches)
        self.index_count = int(len(indices))
        verts = np.empty((len(positions), 8), np.float32)
        verts[:, 0:3], verts[:, 3:6], verts[:, 6:8] = positions, normals, uvs
        self.vao = int(GL.glGenVertexArrays(1))
        self.vbo = int(GL.glGenBuffers(1))
        self.ibo = int(GL.glGenBuffers(1))
        GL.glBindVertexArray(self.vao)
        GL.glBindBuffer(GL.GL_ARRAY_BUFFER, self.vbo)
        GL.glBufferData(GL.GL_ARRAY_BUFFER, verts.nbytes, verts, GL.GL_STATIC_DRAW)
        for loc, size, off in ((0, 3, 0), (1, 3, 12), (2, 2, 24)):
            GL.glEnableVertexAttribArray(loc)
            GL.glVertexAttribPointer(loc, size, GL.GL_FLOAT, GL.GL_FALSE, 32, voidp(off))
        GL.glBindBuffer(GL.GL_ELEMENT_ARRAY_BUFFER, self.ibo)
        idx = np.ascontiguousarray(indices, np.uint32)
        GL.glBufferData(GL.GL_ELEMENT_ARRAY_BUFFER, idx.nbytes, idx, GL.GL_STATIC_DRAW)
        for loc in (3, 4, 5, 6, 7):
            GL.glEnableVertexAttribArray(loc)
            GL.glVertexAttribDivisor(loc, 1)
        GL.glBindVertexArray(0)

    def point_instances(self, inst_vbo, offset):
        """Aim the instance attributes at records starting `offset` bytes into inst_vbo (the VAO must be bound)."""
        GL.glBindBuffer(GL.GL_ARRAY_BUFFER, inst_vbo)
        for k in range(4):
            GL.glVertexAttribPointer(3 + k, 4, GL.GL_FLOAT, GL.GL_FALSE, INSTANCE_STRIDE, voidp(offset + 16 * k))
        GL.glVertexAttribIPointer(7, 1, GL.GL_UNSIGNED_INT, INSTANCE_STRIDE, voidp(offset + 64))

    def dispose(self):
        GL.glDeleteVertexArrays(1, [self.vao])
        GL.glDeleteBuffers(2, [self.vbo, self.ibo])


def uv_is_clamped(uvs, indices, eps=0.01):
    """A material whose UVs stay inside [0, 1] was authored for a clamped lookup; any tiling wraps."""
    if len(indices) == 0:
        return False
    u = uvs[np.unique(indices)]
    return bool(u.min() >= -eps and u.max() <= 1.0 + eps)


def mesh_from_model(model):
    """catalog.ModelData -> MeshGL (batches per material with the wrap rule of that material's UV range)."""
    batches = []
    for b in model.batches:
        mat = model.materials[b.material]
        span = model.indices[b.index_start:b.index_start + b.index_count]
        batches.append(BatchGL(mat.index, b.index_start * 4, b.index_count, mat.kind, mat.two_sided, mat.bitmap,
                               uv_is_clamped(model.uvs, span)))
    return MeshGL(model.positions, model.normals, model.uvs, model.indices, batches, model.bounds_min, model.bounds_max,
                  model.name)


def marker_mesh(size=0.35):
    """A small cube standing on the origin: the stand-in for an entity whose model is not in the build (checker texture)."""
    h = size * 0.5
    corners = np.array([[x, y, z] for z in (0.0, size) for y in (-h, h) for x in (-h, h)], np.float32)
    faces = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    pos, nrm, uv, idx = [], [], [], []
    for quad in faces:
        a, b, c = (corners[quad[i]] for i in range(3))
        n = np.cross(b - a, c - a)
        n = n / np.linalg.norm(n)
        base = len(pos)
        for i, q in enumerate(quad):
            pos.append(corners[q])
            nrm.append(n)
            uv.append(((i in (1, 2)) * 1.0, (i in (2, 3)) * 1.0))
        idx += [base, base + 1, base + 2, base, base + 2, base + 3]
    batches = [BatchGL(0, 0, len(idx), 0, True, 0xFFFFFFFE, True)]
    return MeshGL(np.array(pos, np.float32), np.array(nrm, np.float32), np.array(uv, np.float32),
                  np.array(idx, np.uint32), batches, corners.min(0), corners.max(0), "marker")


class BspGL:
    """The level: one interleaved VBO (pos3 uv2 rgba8 light) and one IBO in chunk order; chunks are drawn by index range."""

    def __init__(self, bsp):
        self.bsp = bsp
        v = bsp.positions
        verts = np.zeros(len(v), dtype=[("p", "<f4", 3), ("uv", "<f4", 2), ("c", "u1", 4)])
        verts["p"], verts["uv"], verts["c"] = v, bsp.uvs, bsp.colors
        self.vao = int(GL.glGenVertexArrays(1))
        self.vbo = int(GL.glGenBuffers(1))
        self.ibo = int(GL.glGenBuffers(1))
        GL.glBindVertexArray(self.vao)
        GL.glBindBuffer(GL.GL_ARRAY_BUFFER, self.vbo)
        GL.glBufferData(GL.GL_ARRAY_BUFFER, verts.nbytes, verts, GL.GL_STATIC_DRAW)
        GL.glEnableVertexAttribArray(0)
        GL.glVertexAttribPointer(0, 3, GL.GL_FLOAT, GL.GL_FALSE, 24, voidp(0))
        GL.glEnableVertexAttribArray(1)
        GL.glVertexAttribPointer(1, 2, GL.GL_FLOAT, GL.GL_FALSE, 24, voidp(12))
        GL.glEnableVertexAttribArray(2)
        GL.glVertexAttribPointer(2, 4, GL.GL_UNSIGNED_BYTE, GL.GL_TRUE, 24, voidp(20))
        GL.glBindBuffer(GL.GL_ELEMENT_ARRAY_BUFFER, self.ibo)
        idx = np.ascontiguousarray(bsp.indices, np.uint32)
        GL.glBufferData(GL.GL_ELEMENT_ARRAY_BUFFER, idx.nbytes, idx, GL.GL_STATIC_DRAW)
        GL.glBindVertexArray(0)
        # wrap rule per material over all of its chunks
        self.clamp = {}
        for m in range(len(bsp.materials)):
            chunks = np.nonzero(bsp.chunk_material == m)[0]
            span = np.concatenate([bsp.chunk_indices(c) for c in chunks]) if len(chunks) else np.zeros(0, np.uint32)
            self.clamp[m] = uv_is_clamped(bsp.uvs, span)
        self.first = bsp.chunk_first_index.astype(np.int64)
        self.count = bsp.chunk_index_count.astype(np.int64)
        self.material = bsp.chunk_material.astype(np.int64)
        self.kind = np.array([bsp.materials[m].kind for m in self.material], np.int64) if len(self.material) else \
            np.zeros(0, np.int64)

    def dispose(self):
        GL.glDeleteVertexArrays(1, [self.vao])
        GL.glDeleteBuffers(2, [self.vbo, self.ibo])


class Targets:
    """Multisampled colour+depth scene FBO, its single-sample resolve, and the R32UI entity-id FBO, all at one size."""

    def __init__(self, width, height, samples):
        self.width, self.height = int(width), int(height)
        self.samples = samples
        w, h = self.width, self.height
        self.ms_fbo = int(GL.glGenFramebuffers(1))
        self.ms_color = int(GL.glGenRenderbuffers(1))
        self.ms_depth = int(GL.glGenRenderbuffers(1))
        GL.glBindRenderbuffer(GL.GL_RENDERBUFFER, self.ms_color)
        GL.glRenderbufferStorageMultisample(GL.GL_RENDERBUFFER, samples, GL.GL_RGBA8, w, h)
        GL.glBindRenderbuffer(GL.GL_RENDERBUFFER, self.ms_depth)
        GL.glRenderbufferStorageMultisample(GL.GL_RENDERBUFFER, samples, GL.GL_DEPTH_COMPONENT32F, w, h)
        GL.glBindFramebuffer(GL.GL_FRAMEBUFFER, self.ms_fbo)
        GL.glFramebufferRenderbuffer(GL.GL_FRAMEBUFFER, GL.GL_COLOR_ATTACHMENT0, GL.GL_RENDERBUFFER, self.ms_color)
        GL.glFramebufferRenderbuffer(GL.GL_FRAMEBUFFER, GL.GL_DEPTH_ATTACHMENT, GL.GL_RENDERBUFFER, self.ms_depth)
        self._check("scene")
        self.res_tex = int(GL.glGenTextures(1))
        GL.glBindTexture(GL.GL_TEXTURE_2D, self.res_tex)
        GL.glTexImage2D(GL.GL_TEXTURE_2D, 0, GL.GL_RGBA8, w, h, 0, GL.GL_RGBA, GL.GL_UNSIGNED_BYTE, None)
        GL.glTexParameteri(GL.GL_TEXTURE_2D, GL.GL_TEXTURE_MIN_FILTER, GL.GL_NEAREST)
        GL.glTexParameteri(GL.GL_TEXTURE_2D, GL.GL_TEXTURE_MAG_FILTER, GL.GL_NEAREST)
        self.res_fbo = int(GL.glGenFramebuffers(1))
        GL.glBindFramebuffer(GL.GL_FRAMEBUFFER, self.res_fbo)
        GL.glFramebufferTexture2D(GL.GL_FRAMEBUFFER, GL.GL_COLOR_ATTACHMENT0, GL.GL_TEXTURE_2D, self.res_tex, 0)
        self._check("resolve")
        self.id_tex = int(GL.glGenTextures(1))
        GL.glBindTexture(GL.GL_TEXTURE_2D, self.id_tex)
        GL.glTexImage2D(GL.GL_TEXTURE_2D, 0, GL.GL_R32UI, w, h, 0, GL.GL_RED_INTEGER, GL.GL_UNSIGNED_INT, None)
        GL.glTexParameteri(GL.GL_TEXTURE_2D, GL.GL_TEXTURE_MIN_FILTER, GL.GL_NEAREST)
        GL.glTexParameteri(GL.GL_TEXTURE_2D, GL.GL_TEXTURE_MAG_FILTER, GL.GL_NEAREST)
        self.id_depth = int(GL.glGenRenderbuffers(1))
        GL.glBindRenderbuffer(GL.GL_RENDERBUFFER, self.id_depth)
        GL.glRenderbufferStorage(GL.GL_RENDERBUFFER, GL.GL_DEPTH_COMPONENT32F, w, h)
        self.id_fbo = int(GL.glGenFramebuffers(1))
        GL.glBindFramebuffer(GL.GL_FRAMEBUFFER, self.id_fbo)
        GL.glFramebufferTexture2D(GL.GL_FRAMEBUFFER, GL.GL_COLOR_ATTACHMENT0, GL.GL_TEXTURE_2D, self.id_tex, 0)
        GL.glFramebufferRenderbuffer(GL.GL_FRAMEBUFFER, GL.GL_DEPTH_ATTACHMENT, GL.GL_RENDERBUFFER, self.id_depth)
        self._check("id")

    @staticmethod
    def _check(name):
        status = GL.glCheckFramebufferStatus(GL.GL_FRAMEBUFFER)
        if status != GL.GL_FRAMEBUFFER_COMPLETE:
            raise RuntimeError(f"{name} framebuffer incomplete (0x{int(status):x})")

    def dispose(self):
        GL.glDeleteFramebuffers(3, [self.ms_fbo, self.res_fbo, self.id_fbo])
        GL.glDeleteRenderbuffers(3, [self.ms_color, self.ms_depth, self.id_depth])
        GL.glDeleteTextures(2, [self.res_tex, self.id_tex])
