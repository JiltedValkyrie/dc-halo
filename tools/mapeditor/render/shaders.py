"""GLSL 3.30 core sources (one text per stage, specialised with #defines) and the Program wrapper.

Colour model: the PowerVR multiplies gamma-space colours (texture x vertex shade) and blends in gamma space; the editor does
the same so a surface looks like the Dreamcast's. Textures are uploaded as SRGB8_ALPHA8 so mip levels and bilinear taps are
averaged in linear light (better than the console), the sampled value is encoded back to gamma and then multiplied with
the shade exactly as level.c does:
  models   shade = 0.45 + 0.55 * max(0, n . sun), sun = (-0.30, -0.40, 0.86)          (level.c draw_part / build_ctx)
           space shots (a10_space in a cutscene): shade = (0.65 + 0.35 * lit) * 1.3, level.c:1853-1855 (uAmb / uGain)
  BSP      vertex colour (the baked light) x texture; the optional lift uFloor is off unless the user asks (the game's own
           0.10 floor only exists in campaign walk mode, level.c:215)
  glass    constant tint (models 0.65, 0.78, 0.90; BSP 0.68, 0.78, 0.88) x the texture when there is one, at alpha 72/255 x the
           texture alpha (level.c:1857, 1995-1997, 2650-2653)
  alpha    kinds 1 and 3 blend by the texture alpha (kind 3 is alpha tested on other hardware but the Dreamcast draws it
           blended, level.c:2636); additive as level.c's headers blend it
"""
from OpenGL import GL
import numpy as np

SUN = (-0.30, -0.40, 0.86)
GLASS_COLOR = (0.65, 0.78, 0.90)
GLASS_ALPHA = 72.0 / 255.0

COMMON = """
vec3 srgb_encode(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
"""

# ---------------------------------------------------------------------------------------------------- surfaces
SURFACE_VS = """
#ifdef BSP
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aUv;
layout(location = 2) in vec4 aCol;
#else
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aUv;
layout(location = 3) in mat4 iModel;     // 3..6, one column each
layout(location = 7) in uint iId;
#endif
uniform mat4 uVP;
out vec2 vUv;
out vec3 vN;
out vec4 vCol;
out vec3 vWorld;
flat out uint vId;
void main() {
#ifdef BSP
    vec4 w = vec4(aPos, 1.0);
    vN = vec3(0.0, 0.0, 1.0);
    vCol = aCol;
    vId = 0u;
#else
    vec4 w = iModel * vec4(aPos, 1.0);
    vN = mat3(iModel) * aNrm;
    vCol = vec4(1.0);
    vId = iId;
#endif
    vWorld = w.xyz;
    vUv = aUv;
    gl_Position = uVP * w;
}
"""

SURFACE_FS = COMMON + """
in vec2 vUv;
in vec3 vN;
in vec4 vCol;
in vec3 vWorld;
flat in uint vId;
uniform sampler2D uTex;
uniform int uKind;          // 0 opaque, 1 alpha, 2 additive, 3 alpha tested, 4 glass, 5 multiply
uniform int uTexState;      // 0 textured, 1 none (glass tint), 2 missing (checker)
uniform int uMode;          // 0 lit, 1 unlit, 2 wireframe, 3 representation
uniform vec3 uRep;          // representation tint (models blue-grey)
uniform vec3 uWire;
uniform vec3 uSun;
uniform float uExposure;
uniform float uDim;         // 1 normally, below 1 for rows the campaign never loads
uniform float uAlpha;       // 1 normally, GHOST_ALPHA for a thing removed from the game
uniform float uFloor;      // BSP: the brightest channel of a baked vertex colour is lifted to at least this (flashlight.c FLASHLIGHT_FLOOR)
uniform float uAmb;         // models: ambient term of the shade, 0.45 (0.65 in a cutscene on the a10_space BSP)
uniform float uGain;        // models: gain on the whole shade, 1.0 (1.3 in a cutscene on the a10_space BSP)
#ifdef PICK
out uint fragId;
#else
out vec4 fragColor;
#endif
void main() {
    vec4 t = vec4(1.0);
    if (uTexState == 0) t = texture(uTex, vUv);
    else if (uTexState == 2) {
        vec2 c = floor(vUv * 8.0);
        float k = mod(c.x + c.y, 2.0);
        t = vec4(mix(vec3(0.0), vec3(1.0, 0.0, 1.0), k), 1.0);
        t.rgb = pow(t.rgb, vec3(2.2));
    }
    float a = 1.0;
    if (uKind == 1 || uKind == 2 || uKind == 3) a = t.a;
    if (uKind == 4) a = (uTexState == 0 ? t.a : 1.0) * 72.0 / 255.0;
#ifdef PICK
    if ((uKind == 1 || uKind == 3) && a < 0.5) discard;
    if (uKind == 2 && a < 0.15) discard;
    fragId = vId;
#else
    vec3 g = srgb_encode(t.rgb);
    vec3 n = normalize(vN);
    if (!gl_FrontFacing) n = -n;
    float shade = 1.0;
#ifndef BSP
    if (uMode == 0 || uMode == 3) shade = (uAmb + (1.0 - uAmb) * max(dot(n, uSun), 0.0)) * uGain;
#endif
    vec3 rgb;
#ifdef BSP
    vec3 light = vCol.rgb;
    float m = max(max(light.r, light.g), light.b);
    if (m < uFloor) light = m < 0.01 ? vec3(uFloor * 0.5) : light * min(uFloor / m, 6.0);
    if (uMode == 1) light = vec3(1.0);
#else
    vec3 light = vec3(shade);
#endif
    if (uKind == 4) {
#ifdef BSP
        vec3 tint = vec3(0.68, 0.78, 0.88);
#else
        vec3 tint = vec3(0.65, 0.78, 0.90);
#endif
        rgb = (uTexState == 0 ? g : vec3(1.0)) * tint;      // the PVR modulates the texture by the constant vertex colour
    } else rgb = g * light;
    if (uMode == 3) {
#ifdef BSP
        rgb = vec3(0.17, 0.18, 0.20) * (0.55 + 0.9 * luma(g * light));
#else
        rgb = uRep * (0.30 + 0.9 * luma(g)) * shade;
#endif
    }
    if (uMode == 2) { rgb = uWire; a = 1.0; }
    else if (uKind == 5) rgb = uTexState == 0 ? g : vec3(1.0);   // multiply: the texel alone scales the frame (unlit, level.c)
    else rgb *= uExposure;
    fragColor = vec4(rgb * uDim, a * uAlpha);
#endif
}
"""

# ---------------------------------------------------------------------------------------------------- cards
CARD_VS = """
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aUv;
layout(location = 2) in vec4 aRect;
layout(location = 3) in uint aId;
uniform mat4 uVP;
out vec2 vUv;
flat out vec4 vRect;
flat out uint vId;
void main() {
    vUv = aUv;
    vRect = aRect;
    vId = aId;
    gl_Position = uVP * vec4(aPos, 1.0);
}
"""

CARD_FS = COMMON + """
in vec2 vUv;
flat in vec4 vRect;
flat in uint vId;
uniform sampler2D uTex;
uniform float uTexel;       // 1 / atlas side
uniform int uPlaceholder;   // 1: the red NO CARD quad
uniform int uMode;
uniform vec3 uRep;
uniform vec3 uWire;
uniform float uExposure;
uniform float uDim;
uniform float uAlpha;
#ifdef PICK
out uint fragId;
#else
out vec4 fragColor;
#endif
void main() {
    vec2 q = clamp(vUv, vRect.xy + 0.5 * uTexel, vRect.zw - 0.5 * uTexel);
    vec4 t;
    if (uPlaceholder == 1) {
        vec2 p = (vUv - vRect.xy) / (vRect.zw - vRect.xy);
        float stripe = step(0.5, fract((p.x + p.y) * 6.0));
        float border = step(min(min(p.x, 1.0 - p.x), min(p.y, 1.0 - p.y)), 0.035);
        vec3 c = mix(vec3(0.55, 0.04, 0.04), vec3(0.95, 0.12, 0.10), stripe);
        c = mix(c, vec3(1.0, 0.85, 0.85), border);
        t = vec4(c, 0.78);
#ifdef PICK
        fragId = vId;
        return;
#else
        if (uMode == 2) { fragColor = vec4(uWire, 1.0); return; }
        fragColor = vec4(c, 0.78);
        return;
#endif
    }
    t = texture(uTex, q);
#ifdef PICK
    if (t.a < 0.5) discard;
    fragId = vId;
#else
    if (t.a < 0.01) discard;
    vec3 g = srgb_encode(t.rgb);
    vec3 rgb = g;
    if (uMode == 3) rgb = uRep * (0.30 + 0.9 * luma(g));
    if (uMode == 2) rgb = uWire; else rgb *= uExposure * uDim;
    fragColor = vec4(rgb, t.a * uAlpha);
#endif
}
"""

# ---------------------------------------------------------------------------------------------------- fullscreen
FULLSCREEN_VS = """
out vec2 vPos;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vPos = p * 2.0 - 1.0;
    gl_Position = vec4(vPos, 0.0, 1.0);
}
"""

SKY_FS = COMMON + """
in vec2 vPos;
uniform mat4 uInvVP;   // clip -> world (standard, not reverse)
uniform vec3 uEye;
uniform vec3 uHorizon;
uniform vec3 uZenith;
uniform vec3 uGround;
out vec4 fragColor;
void main() {
    vec4 far = uInvVP * vec4(vPos, 1.0, 1.0);
    vec4 near = uInvVP * vec4(vPos, -1.0, 1.0);
    vec3 dir = normalize(far.xyz / far.w - near.xyz / near.w);
    float h = dir.z;
    vec3 sky = mix(uHorizon, uZenith, pow(clamp(h, 0.0, 1.0), 0.55));
    vec3 ground = mix(uHorizon * 0.8, uGround, smoothstep(0.0, -0.45, h));
    vec3 c = h >= 0.0 ? sky : ground;
    float dither = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) / 255.0;
    fragColor = vec4(c + dither - 0.5 / 255.0, 1.0);
}
"""

PRESENT_FS = """
in vec2 vPos;
uniform sampler2D uImage;
out vec4 fragColor;
void main() {
    fragColor = vec4(texelFetch(uImage, ivec2(gl_FragCoord.xy), 0).rgb, 1.0);
}
"""

OUTLINE_FS = """
in vec2 vPos;
uniform usampler2D uIds;
uniform sampler2D uFlags;    // texel (id % 1024, id / 1024): 1 selected, 2 hovered (R8, 0..1 -> *255)
uniform vec3 uSelColor;
uniform vec3 uHoverColor;
out vec4 fragColor;
int flag(uint id) {
    if (id == 0u) return 0;
    return int(texelFetch(uFlags, ivec2(int(id & 1023u), int(id >> 10)), 0).r * 255.0 + 0.5);
}
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 size = textureSize(uIds, 0);
    int self_flag = flag(texelFetch(uIds, p, 0).r);
    bool self_sel = (self_flag & 1) != 0;
    bool self_hov = (self_flag & 2) != 0;
    float sel = 0.0, hov = 0.0;
    for (int r = 1; r <= 2; r++) {
        for (int i = 0; i < 8; i++) {
            ivec2 d = ivec2(round(vec2(cos(float(i) * 0.785398), sin(float(i) * 0.785398)) * float(r)));
            ivec2 q = clamp(p + d, ivec2(0), size - 1);
            int f = flag(texelFetch(uIds, q, 0).r);
            if ((f & 1) != 0) sel = 1.0;
            if ((f & 2) != 0 && r == 1) hov = 1.0;
        }
    }
    if (!self_sel && sel > 0.0) { fragColor = vec4(uSelColor, 1.0); return; }
    if (!self_sel && !self_hov && hov > 0.0) { fragColor = vec4(uHoverColor, 0.95); return; }
    discard;
}
"""

GRID_VS = """
layout(location = 0) in vec2 aXY;
uniform mat4 uVP;
uniform vec3 uEye;
uniform float uExtent;
out vec3 vWorld;
void main() {
    vec3 w = vec3(uEye.xy + aXY * uExtent, 0.0);
    vWorld = w;
    gl_Position = uVP * vec4(w, 1.0);
}
"""

GRID_FS = """
in vec3 vWorld;
uniform vec3 uEye;
uniform float uFade;       // distance at which the grid is gone
out vec4 fragColor;
float lines(vec2 p, float cell) {
    vec2 q = p / cell;
    vec2 w = fwidth(q);
    vec2 g = abs(fract(q - 0.5) - 0.5) / max(w, vec2(1e-6));
    float line = 1.0 - min(min(g.x, g.y), 1.0);
    float fadeout = 1.0 - smoothstep(0.07, 0.18, max(w.x, w.y));   // cells smaller than ~6 px vanish
    return line * fadeout;
}
void main() {
    vec2 p = vWorld.xy;
    float minor = lines(p, 1.0);
    float major = lines(p, 10.0);
    float huge = lines(p, 100.0);
    float a = max(max(minor * 0.22, major * 0.42), huge * 0.65);
    vec3 col = vec3(0.62, 0.66, 0.72);
    vec2 w = fwidth(p);
    float ax = 1.0 - smoothstep(0.0, 1.5, abs(p.y) / max(w.y, 1e-6));   // X axis (y == 0): red
    float ay = 1.0 - smoothstep(0.0, 1.5, abs(p.x) / max(w.x, 1e-6));   // Y axis (x == 0): green
    if (ax > 0.0) { col = mix(col, vec3(0.95, 0.22, 0.20), ax); a = max(a, ax * 0.9); }
    if (ay > 0.0) { col = mix(col, vec3(0.30, 0.85, 0.30), ay); a = max(a, ay * 0.9); }
    float d = length(vWorld.xy - uEye.xy);
    a *= 1.0 - smoothstep(uFade * 0.35, uFade, d);
    if (a < 0.004) discard;
    fragColor = vec4(col, a);
}
"""

LINES_VS = """
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aCol;
uniform mat4 uVP;
out vec4 vCol;
void main() {
    vCol = aCol;
    gl_Position = uVP * vec4(aPos, 1.0);
}
"""

LINES_FS = """
in vec4 vCol;
out vec4 fragColor;
void main() { fragColor = vCol; }
"""


def build_source(stage_text, defines=(), stage=None):
    head = "#version 330 core\n" + "".join(f"#define {d}\n" for d in defines)
    return head + stage_text


class Program:
    """A linked shader program with cached uniform locations and values (skips redundant glUniform calls)."""

    def __init__(self, vs, fs, defines=(), name=""):
        self.name = name
        self.id = GL.glCreateProgram()
        stages = []
        for kind, text in ((GL.GL_VERTEX_SHADER, vs), (GL.GL_FRAGMENT_SHADER, fs)):
            s = GL.glCreateShader(kind)
            GL.glShaderSource(s, build_source(text, defines))
            GL.glCompileShader(s)
            if not GL.glGetShaderiv(s, GL.GL_COMPILE_STATUS):
                log = GL.glGetShaderInfoLog(s)
                log = log.decode("utf-8", "replace") if isinstance(log, bytes) else str(log)
                raise RuntimeError(f"shader {name} ({'vertex' if kind == GL.GL_VERTEX_SHADER else 'fragment'}) failed:\n{log}")
            GL.glAttachShader(self.id, s)
            stages.append(s)
        GL.glLinkProgram(self.id)
        if not GL.glGetProgramiv(self.id, GL.GL_LINK_STATUS):
            log = GL.glGetProgramInfoLog(self.id)
            log = log.decode("utf-8", "replace") if isinstance(log, bytes) else str(log)
            raise RuntimeError(f"program {name} failed to link:\n{log}")
        for s in stages:
            GL.glDetachShader(self.id, s)
            GL.glDeleteShader(s)
        self._locs = {}
        self._vals = {}

    def use(self):
        GL.glUseProgram(self.id)

    def loc(self, name):
        v = self._locs.get(name)
        if v is None:
            v = GL.glGetUniformLocation(self.id, name)
            self._locs[name] = v
        return v

    def i(self, name, v):
        if self._vals.get(name) != v:
            self._vals[name] = v
            GL.glUniform1i(self.loc(name), v)

    def f(self, name, v):
        v = float(v)
        if self._vals.get(name) != v:
            self._vals[name] = v
            GL.glUniform1f(self.loc(name), v)

    def v3(self, name, v):
        v = tuple(float(x) for x in v)
        if self._vals.get(name) != v:
            self._vals[name] = v
            GL.glUniform3f(self.loc(name), *v)

    def mat4(self, name, m):
        """Row-major numpy matrix (column-vector convention): uploaded transposed."""
        arr = np.ascontiguousarray(m, np.float32)
        key = arr.tobytes()
        if self._vals.get(name) != key:
            self._vals[name] = key
            GL.glUniformMatrix4fv(self.loc(name), 1, GL.GL_TRUE, arr)

    def forget(self):
        self._vals.clear()

    def delete(self):
        if self.id:
            GL.glDeleteProgram(self.id)
            self.id = 0
