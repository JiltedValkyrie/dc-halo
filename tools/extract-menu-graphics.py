#!/usr/bin/env python3
"""Convert the maintainer's Xbox UI logo, difficulty icons, sky/ring models and camera path for PowerVR.

HEK field layouts: https://github.com/SnowyMouse/invader.
This is a renderer-specific scene export, not a general Halo map converter.
"""
import array
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import struct
import sys
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("menu_audio", Path(__file__).with_name("extract-menu-audio.py"))
audio = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audio)
sys.path.insert(0, str(Path(__file__).resolve().parent/"assets"))
import disc_profile  # noqa: E402  (config_value: environment, then config.local)


def ring_flag(name):
    """F-RING-RELIEF, build time only, no player setting (11-02). RING_RELIEF: unset is on, 0 is the byte-identical export (tests/test_ring_relief_off.py). RING_SKY (F-TITLE-SKY), RING_SUN (F-TITLE-SUN), RING_SHEEN (F-RING-SHEEN) likewise. RING_GLINT and RING_SEAMLESS: unset is off."""
    value=(disc_profile.config_value(name) or "").strip()
    return value in ("1","ON","on") if value or name not in ("RING_RELIEF","RING_SKY","RING_SUN","RING_SHEEN") else True


def argb4444(image):
    pixels = array.array("H", (((a >> 4) << 12) | ((r >> 4) << 8) |
                              ((g >> 4) << 4) | (b >> 4)
                              for r, g, b, a in image.convert("RGBA").get_flattened_data()))
    if sys.byteorder != "little":
        pixels.byteswap()
    return pixels.tobytes()


def rotate(v, q):
    x, y, z, w = q
    tx = 2 * (y*v[2] - z*v[1])
    ty = 2 * (z*v[0] - x*v[2])
    tz = 2 * (x*v[1] - y*v[0])
    return (v[0]+w*tx+y*tz-z*ty, v[1]+w*ty+z*tx-x*tz, v[2]+w*tz+x*ty-y*tx)


def euler_rotate(v, angles):
    yaw, pitch, roll = angles
    x, y, z = v
    y, z = math.cos(roll)*y-math.sin(roll)*z, math.sin(roll)*y+math.cos(roll)*z
    x, z = math.cos(pitch)*x+math.sin(pitch)*z, -math.sin(pitch)*x+math.cos(pitch)*z
    return math.cos(yaw)*x-math.sin(yaw)*y, math.sin(yaw)*x+math.cos(yaw)*y, z


FLARE_BITMAPS,FLARE_ROWS=7,14   # src/scene.c: 13 reflections + the T^6 centre
HULL_VERTICES=870   # scenery\\halo\\halo's hull part, F-RING-SHEEN


class Scene:
    def __init__(self, game):
        self.g = game
        self.ids = {}
        off = game.unpack("<I", 16)[0]
        address, _, _, count = game.unpack("<4I", off)
        for i in range(count):
            cls, _, _, tid, path, ptr = game.unpack("<6I", address-game.bias+i*32)
            end = game.data.index(0, path-game.bias)
            self.ids[tid] = (cls.to_bytes(4, "big"), game.data[path-game.bias:end].decode("latin1"), ptr-game.bias)
        self.textures, self.parts = [], []

    def reflexive(self, off):
        count, ptr = self.g.unpack("<II", off)
        if count > 65535:
            raise ValueError("Invalid scene array")
        return count, ptr-self.g.bias

    def dependency(self, off):
        return self.ids[self.g.unpack("<I", off+12)[0]]

    def bitmap(self, tag, index=None):
        """The tag's one bitmap, or bitmap `index` of a tag that holds several (the difficulty icons)."""
        count, off = self.reflexive(tag+96)
        if index is None:
            if count != 1:
                raise ValueError("Expected a single scene bitmap")
        elif not 0 <= index < count:
            raise ValueError(f"Bitmap {index} of {count}")
        else:
            off += index*48
        w,h,depth,kind,fmt,flags = self.g.unpack("<6H", off+4)
        pos,size = self.g.unpack("<II", off+24)
        if kind != 0 or depth != 1 or w*h > 4096*4096:
            raise ValueError("Unsupported scene bitmap dimensions")
        data = audio.checked_slice(self.g.data, pos, size)
        if fmt in (14,15,16):
            block = 8 if fmt == 14 else 16
            return Image.frombytes("RGBA", (w,h), data[:((w+3)//4)*((h+3)//4)*block],
                                   "bcn", (fmt-13, {14:"DXT1",15:"DXT3",16:"DXT5"}[fmt]))
        bpp = {0:1,1:1,2:1,3:2,6:2,8:2,9:2,10:4,11:4}.get(fmt)
        if bpp is None:
            raise ValueError(f"Unsupported scene bitmap format {fmt}")
        if flags & 8:  # Xbox Morton swizzle: interleave only existing axis bits.
            linear = bytearray(w*h*bpp)
            xmask, ymask, bit = [], [], 0
            for i in range(max(w,h).bit_length()-1):
                if 1 << i < w: xmask.append((i,bit)); bit += 1
                if 1 << i < h: ymask.append((i,bit)); bit += 1
            xs = [sum(((x >> i)&1)<<b for i,b in xmask) for x in range(w)]
            ys = [sum(((y >> i)&1)<<b for i,b in ymask) for y in range(h)]
            for y in range(h):
                for x in range(w):
                    src = (xs[x]|ys[y])*bpp
                    dst = (y*w+x)*bpp
                    linear[dst:dst+bpp] = data[src:src+bpp]
            data = bytes(linear)
        data = data[:w*h*bpp]
        if fmt in (10,11):
            return Image.frombytes("RGBA" if fmt==11 else "RGB",(w,h),data,
                                   "raw","BGRA" if fmt==11 else "BGRX").convert("RGBA")
        if fmt == 1:
            return Image.frombytes("L",(w,h),data).convert("RGBA")
        raise ValueError(f"Unimplemented uncompressed scene bitmap {fmt}")

    def texture(self, image, max_size=512, opaque=False):
        w,h = image.size
        while w > max_size or h > max_size:
            w,h = max(8,w//2),max(8,h//2)
        image = image.resize((w,h),Image.Resampling.LANCZOS)
        index = len(self.textures)
        if opaque and ring_flag("RING_SKY"):   # F-TITLE-SKY: alpha never read, same 2 B/px
            self.textures.append((w|1<<16,h,rgb565(image)))
            return index
        self.textures.append((w,h,argb4444(image)))
        return index

    def material(self, cls, name, off):
        u = self.g.unpack
        if cls == b"soso":
            _,_,bitmap = self.dependency(off+164)
            image=self.bitmap(bitmap)
            if self.halo_ring and ring_flag("RING_SEAMLESS"):
                import ring_seamless
                image=ring_seamless.apply(image,inner=("inner" in name.lower() or image.height <= 128))
            elif self.relief:
                import ring_relief
                image=ring_relief.apply(image)
            return self.texture(image,1024,True),0,u("<2f",off+156)
        count, maps = self.reflexive(off+84)
        if cls not in (b"schi",b"sotr") or count < 1:
            raise ValueError(f"Unsupported scene shader {cls!r}")
        stride, bmpoff, scaleoff = (220,108,84) if cls == b"schi" else (100,28,4)
        images, scales = [],[]
        for i in range(count):
            m = maps+i*stride
            images.append(self.bitmap(self.dependency(m+bmpoff)[2]))
            scales.append(u("<2f",m+scaleoff))
        if name.endswith("\\space"):
            # Bake the three fixed Xbox shader layers into one PowerVR texture.
            mask,stars,space = [im.convert("RGB") for im in images]
            if ring_flag("RING_SKY"):
                self.textures.append((1024|1<<16,512,sky_rgb565((mask,stars,space),scales)))   # w | format << 16: F-TITLE-SKY
                return len(self.textures)-1,0,(1,1)
            result = Image.new("RGBA",(1024,512))
            src = [im.load() for im in (mask,stars,space)]
            dims = [im.size for im in (mask,stars,space)]
            pixels=[]
            for y in range(512):
                for x in range(1024):
                    colors=[src[i][int(x/1024*scales[i][0]*dims[i][0])%dims[i][0],
                                   int(y/512*scales[i][1]*dims[i][1])%dims[i][1]] for i in range(3)]
                    pixels.append(tuple(min(255,colors[2][c]+colors[1][c]*colors[0][c]//255) for c in range(3))+(255,))
            result.putdata(pixels)
            return self.texture(result,1024),0,(1,1)
        blend = 2 if "shadow" in name else (1 if name.endswith("\\galaxy") else 3)
        return self.texture(images[0],opaque=blend in (1,2)),blend,scales[0]   # 1 ONE/ONE, 2 DESTCOLOR/ZERO: source alpha unused

    def model(self, name, position=(0,0,0), angles=(0,0,0)):
        u,bias = self.g.unpack,self.g.bias
        off = self.g.tags[(b"mode",name)]
        uvscale = u("<2f",off+48)
        nodes,node = self.reflexive(off+184)
        if nodes != 1:
            raise ValueError("Menu exporter only handles rigid single-node models")
        translation,rotation = u("<3f",node+40),u("<4f",node+52)
        ns,shaders = self.reflexive(off+220)
        mats=[self.material(*self.dependency(shaders+i*32)) for i in range(ns)]
        ng,geometries = self.reflexive(off+208)
        for geo in range(ng):
            np,parts = self.reflexive(geometries+geo*48+36)
            for part in range(np):
                p=parts+part*104
                shader = u("<h",p+4)[0]
                texture,blend,scale=mats[shader]
                count,indices=u("<II",p+72)
                nv=u("<I",p+88)[0]
                address=u("<I",p+100)[0]-bias
                vertices=u("<I",address+4)[0]-bias
                if nv > 20000 or count > 40000:
                    raise ValueError("Scene geometry exceeds budget")
                output=[]
                for i in range(nv):
                    v=vertices+i*32
                    xyz=rotate(u("<3f",v),rotation)
                    xyz=euler_rotate(tuple(xyz[k]+translation[k] for k in range(3)),angles)
                    xyz=tuple(xyz[k]+position[k] for k in range(3))
                    uv=u("<2h",v+24)
                    uv=tuple(uv[k]/32767*uvscale[k]*scale[k] for k in range(2))
                    output.append((*xyz,*uv))
                strip=u("<"+str(count+2)+"H",indices-bias)
                triangles=[]
                for i in range(2,len(strip)):
                    tri=(strip[i-2],strip[i-1],strip[i]) if i%2==0 else (strip[i-1],strip[i-2],strip[i])
                    if max(tri)>=nv: raise ValueError("Bad model triangle index")
                    if len(set(tri))==3: triangles.extend(tri)
                self.parts.append((texture,blend,output,triangles))

    relief=False
    halo_ring=False
    def export(self):
        self.model(r"sky\sky_ui\sky_ui")
        scenario=self.g.tags[(b"scnr",r"levels\ui\ui")]
        count,scenery=self.reflexive(scenario+528)
        if count != 1: raise ValueError("Expected the UI Halo ring scenery")
        self.relief=ring_flag("RING_RELIEF")
        self.halo_ring=True
        self.model(r"scenery\halo\halo",self.g.unpack("<3f",scenery+8),self.g.unpack("<3f",scenery+20))
        self.halo_ring=False
        self.relief=False
        count,cameras=self.reflexive(scenario+1264)
        points={}
        for i in range(count):
            off=cameras+i*104
            name=audio.checked_slice(self.g.data,off+4,32).split(b"\0")[0].decode()
            points[name]=self.g.unpack("<7f",off+40)
        # Read compiled camera_set/sleep pairs from the original ring_loop script.
        size,_,_,ptr,_=self.g.unpack("<5I",scenario+1140)
        syntax=audio.checked_slice(self.g.data,ptr-self.g.bias,size)
        camera_list=[points["uicam"]]
        steps=[]
        for i in range(struct.unpack_from("<H",syntax,46)[0]-5):
            node=struct.unpack_from("<4H3I",syntax,56+i*20)
            if node[1:4] != (246,2,9): continue  # camera_set builtin in retail Xbox
            camera=struct.unpack_from("<4H3I",syntax,56+(i+1)*20)
            duration=struct.unpack_from("<4H3I",syntax,56+(i+2)*20)
            sleep=struct.unpack_from("<4H3I",syntax,56+(i+5)*20)
            index=camera[-1]
            if camera[2]!=13 or index>=count: raise ValueError("Bad camera script")
            point=self.g.unpack("<7f",cameras+index*104+40)
            steps.append((*point,(duration[-1]&65535)/30,(sleep[-1]&65535)/30))
        if len(steps)!=11: raise ValueError("Unsupported UI camera script")
        flare=self.flare() if ring_flag("RING_SUN") else b""
        flare+=self.sheen() if ring_flag("RING_SHEEN") else b""
        data=bytearray(struct.pack("<4sIII",b"DCS1",len(self.textures),len(self.parts),len(steps)))
        data.extend(struct.pack("<7f",*camera_list[0]))
        for step in steps: data.extend(struct.pack("<9f",*step))
        for w,h,pixels in self.textures:
            data.extend(struct.pack("<II",w,h));data.extend(pixels)
        for texture,blend,vertices,indices in self.parts:
            data.extend(struct.pack("<4I",texture,blend,len(vertices),len(indices)))
            for vertex in vertices: data.extend(struct.pack("<5f",*vertex))
            data.extend(struct.pack("<"+str(len(indices))+"H",*indices))
        return data+flare

    def sheen(self):
        """F-RING-SHEEN: 'DCSH', the hull's part index, its area-weighted unit vertex normals (src/scene.c load_sheen)."""
        import numpy as np
        hull=[i for i,p in enumerate(self.parts) if len(p[2])==HULL_VERTICES and not p[1]]
        if len(hull)!=1: raise ValueError("Unsupported title ring hull")
        _,_,vertices,indices=self.parts[hull[0]]
        position=np.array(vertices)[:,:3]
        triangles=np.array(indices).reshape(-1,3)
        face=np.cross(position[triangles[:,1]]-position[triangles[:,0]],position[triangles[:,2]]-position[triangles[:,0]])
        normal=np.zeros_like(position)
        for k in range(3): np.add.at(normal,triangles[:,k],face)
        normal/=np.maximum(np.linalg.norm(normal,axis=1,keepdims=True),1e-9)
        return b"DCSH"+struct.pack("<I",hull[0])+normal.astype("<f4").tobytes()

    def flare(self):
        """F-TITLE-SUN: 'DCFL', first texture, the sky light's direction (3f), 14 rows (src/scene.c flare_row_t). flares_generic joins the scene textures, RGB565, level 0, 23,552 B VRAM."""
        u=self.g.unpack
        count,light=self.reflexive(self.g.tags[(b"sky ",r"sky\sky_ui\sky_ui")]+196)
        cls,name,lens=self.dependency(light)
        if count<1 or (cls,name)!=(b"lens",r"sky\space\sun in space"): raise ValueError("Unsupported title sun")
        yaw,pitch=u("<2f",light+104)
        direction=(math.cos(yaw)*math.cos(pitch),math.sin(yaw)*math.cos(pitch),math.sin(pitch))
        tag=self.g.tags[(b"bitm",r"effects\particles\lens flare\bitmaps\flares_generic")]
        first=len(self.textures)
        for i in range(FLARE_BITMAPS):
            image=self.bitmap(tag,i)
            self.textures.append((image.width|1<<16,image.height,rgb565(image)))
        count,rows=self.reflexive(lens+196)
        if count!=FLARE_ROWS-1: raise ValueError("Unsupported title sun reflections")
        def row(position,half,alpha,tint,bitmap):
            r,g,b=(int(c*255+.5) for c in tint)
            return struct.pack("<3fI",position,half,alpha,bitmap<<24|r<<16|g<<8|b)
        out=bytearray(b"DCFL"+struct.pack("<I3f",first,*direction))
        for i in range(count):
            at=rows+i*128
            bitmap=u("<H",at+4)[0]
            position,half,brightness=u("<f",at+28)[0],u("<f",at+40)[0],u("<f",at+52)[0]
            tint=u("<3f",at+68)
            if not any(tint) and not u("<f",at+64)[0]: tint=(1,1,1)   # no tint: the light's white
            if not i: first_brightness,first_tint,first_half,first_bitmap=brightness,tint,half,bitmap
            out+=row(position,half,brightness*(first_brightness if i else 1),tint,bitmap)
        return bytes(out+row(0,first_half*.3,first_brightness,tuple(1-c for c in first_tint),first_bitmap))   # T^6 centre: bitmap 0 again, colour 1 - tint, half .3 (F-TITLE-SUN)


# The difficulty icons of Halo CE's difficulty select (EASY, NORMAL, HEROIC, LEGENDARY: the empty shield, one blade, two blades, the skull), for the OUTPOST
# CONTRACTS / briefing card and the FIREFIGHT card (src/menu_icons.h, menu_draw.c difficulty badge). The 256 x 256 bitmaps, cropped to the box all four share and
# scaled to ICON_W x ICON_H (the same box for each, so the four line up), in their own colours. 'DIF1' | u16 w | u16 h | u16 count | u16 0, then count x w x h ARGB4444.
DIFFICULTY_TAG=r"ui\shell\main_menu\difficulty_select\difficulty_options"
ICON_W,ICON_H=32,35   # src/menu_icons.h MENU_ICON_W / MENU_ICON_H


def difficulty_icons(scene):
    tag=scene.g.tags[(b"bitm",DIFFICULTY_TAG)]
    images=[scene.bitmap(tag,i).convert("RGBA") for i in range(4)]
    boxes=[im.getchannel("A").point(lambda a:255 if a>8 else 0).getbbox() for im in images]
    if None in boxes: raise ValueError("Empty difficulty icon")
    box=(min(b[0] for b in boxes),min(b[1] for b in boxes),max(b[2] for b in boxes),max(b[3] for b in boxes))
    data=bytearray(struct.pack("<4s4H",b"DIF1",ICON_W,ICON_H,len(images),0))
    for im in images:
        # premultiplied resampling: the transparent texels' colour (black or junk in the DXT5 blocks) does not bleed into the edge
        crop=im.crop(box)
        data.extend(argb4444(crop.convert("RGBa").resize((ICON_W,ICON_H),Image.Resampling.LANCZOS).convert("RGBA")))
    return bytes(data)


# The menu logos: tracked sources, never a local working file or the game files. (file, source, canvas, format): any PNG, any of LOGO_FORMATS; the art stays 1:1 at the canvas's top left.
LOGO_DATA=Path(__file__).resolve().parent/"assets"/"data"
LOGOS=(("logo.argb",LOGO_DATA/"menu_logo_white.png",(512,64),"PAL4"),("logo_title.argb",LOGO_DATA/"menu_logo_title.png",(1024,128),"PAL4"))   # logo_title.argb: the title page's own art (src/scene.c), 800x120 for its 400x60 box
LOGO_FORMATS={"ARGB4444":(0,16),"PAL4":(1,4),"PAL8":(2,8)}   # id, bits per texel


def twiddle_index(x,y,w,h):
    """PVR twiddled position: a rectangle is a row or column of twiddled squares of the shorter side."""
    side=min(w,h)
    out=0
    for bit in range(10):
        out|=((y%side>>bit)&1)<<(2*bit)|((x%side>>bit)&1)<<(2*bit+1)
    return out+(x//side+y//side)*side*side


def bake_logo(source,canvas,fmt):
    """'DCLG', canvas w h, art w h, format, palette count (u16), the ARGB4444 palette, the texels (ARGB4444 linear; PAL twiddled). src/scene.c load_logo."""
    source=Path(source)
    if not source.is_file(): raise ValueError(f"Menu logo source missing: {source}")
    if fmt not in LOGO_FORMATS: raise ValueError(f"Menu logo format {fmt}")
    art=Image.open(source).convert("RGBA")
    w,h=canvas
    if art.width>w or art.height>h or w&(w-1) or h&(h-1): raise ValueError(f"{source.name} {art.size} does not fit the {canvas} texture")
    image=Image.new("RGBA",canvas,(0,0,0,0))
    image.paste(art,(0,0))
    ident,bits=LOGO_FORMATS[fmt]
    if not ident:
        return b"DCLG"+struct.pack("<6H",w,h,art.width,art.height,ident,0)+argb4444(image)
    colours=1<<bits
    rgba=image.tobytes()
    grey={rgba[i:i+3] for i in range(0,len(rgba),4) if rgba[i+3]}
    if len(grey)==1 and colours==16:   # one colour: its alpha ramp, nothing lost at 4 bits
        r,g,b=next(iter(grey))
        palette=[(a,r,g,b) for a in range(0,256,17)]
        index=[rgba[i+3]>>4 for i in range(0,len(rgba),4)]
    else:
        q=image.quantize(colors=colours,method=Image.Quantize.FASTOCTREE)
        raw=q.getpalette("RGBA")
        palette=[(raw[i+3],raw[i],raw[i+1],raw[i+2]) for i in range(0,len(raw),4)]
        palette+=[(0,0,0,0)]*(colours-len(palette))
        index=list(q.tobytes())
    words=struct.pack(f"<{colours}H",*(((a>>4)<<12)|((r>>4)<<8)|((g>>4)<<4)|(b>>4) for a,r,g,b in palette))
    texels=bytearray(w*h*bits//8)
    for y in range(h):
        for x in range(w):
            at=twiddle_index(x,y,w,h)
            if bits==8: texels[at]=index[y*w+x]
            else: texels[at>>1]|=index[y*w+x]<<(4*(at&1))
    return b"DCLG"+struct.pack("<6H",w,h,art.width,art.height,ident,colours)+words+bytes(texels)


def rgb565(image):
    """F-TITLE-SKY: 8-bit RGB rounded to 5/6/5, no dither."""
    import numpy as np
    return rgb565_float(np.asarray(image.convert("RGB"),np.float32)/255)


def rgb565_float(c):
    import numpy as np
    r,g,b=np.rint(c[...,0]*31).astype(np.uint16),np.rint(c[...,1]*63).astype(np.uint16),np.rint(c[...,2]*31).astype(np.uint16)
    return ((r<<11)|(g<<5)|b).astype("<u2").tobytes()


def sky_rgb565(layers,scales):
    """F-TITLE-SKY: the space sky as RGB565: each layer sampled by wrapping bilinear at texel centres, space + stars * mask in float, rounded, no dither."""
    import numpy as np
    def sample(image,scale):
        a=np.asarray(image,np.float32)/255
        h,w=a.shape[:2]
        x=(np.arange(1024)+.5)/1024*scale[0]*w-.5
        y=(np.arange(512)+.5)/512*scale[1]*h-.5
        x0,y0=np.floor(x).astype(int),np.floor(y).astype(int)
        fx,fy=(x-x0)[None,:,None],(y-y0)[:,None,None]
        x1,y1=(x0+1)%w,(y0+1)%h
        x0,y0=x0%w,y0%h
        top=a[y0][:,x0]*(1-fx)+a[y0][:,x1]*fx
        bottom=a[y1][:,x0]*(1-fx)+a[y1][:,x1]*fx
        return top*(1-fy)+bottom*fy
    mask,stars,space=[sample(im,s) for im,s in zip(layers,scales)]
    return rgb565_float(np.clip(space+stars*mask,0,1))


def glint_block():
    """F-RING-RELIEF, at the end of scene.bin: 'DCGL', the anchor (3f), 16 ARGB4444 entries, 32x32 PAL4 twiddled (low nibble = even texel), 512 B."""
    import ring_relief
    levels=ring_relief.glint_levels()
    texels=bytearray(512)
    for y in range(32):
        for x in range(32):
            i=twiddle_index(x,y,32,32)
            texels[i>>1]|=int(levels[y,x])<<(4 if i&1 else 0)
    return b"DCGL"+struct.pack("<3f",*ring_relief.GLINT_POINT)+struct.pack("<16H",*(0xf000|i*0x111 for i in range(16)))+bytes(texels)


def write_logos(output):
    for name,source,canvas,fmt in LOGOS:
        (output/name).write_bytes(bake_logo(source,canvas,fmt))


def write_map_marks(output, scene):
    """The MULTIPLAYER menus' map marks (src/menu_marks.h): the ring O from this ui.map, the "2"
    from Halo 2's mainmenu.map. 2 KB, no VRAM."""
    import map_marks
    if not map_marks.available():
        print("No Halo 2 mainmenu.map (tools/assets/h2_maps.py): no map marks, "
              "the MULTIPLAYER menus show the names alone")
        return
    logo = scene.bitmap(scene.g.tags[(b"bitm", map_marks.CE_LOGO)]).convert("RGBA")
    (output/map_marks.FILE).write_bytes(map_marks.build(logo)[0])


def main():
    if "--logos-only" in sys.argv:   # no game files needed
        output=ROOT/"assets_build"/"menu"
        output.mkdir(parents=True,exist_ok=True)
        write_logos(output)
        return
    source=audio.load().get("HALO_XISO")
    if not source: raise ValueError("Set HALO_XISO through launcher setup")
    raw=audio.read_ui(Path(source))
    game=audio.XboxMap(raw)
    scene=Scene(game)
    output=ROOT/"assets_build"/"menu"
    output.mkdir(parents=True,exist_ok=True)
    write_logos(output)
    (output/"difficulty.argb").write_bytes(difficulty_icons(scene))   # 9 KB, the title menu's CPU frame blits it: no VRAM
    write_map_marks(output, scene)
    flags=f"relief={ring_flag('RING_RELIEF')} glint={ring_flag('RING_GLINT')} sky={ring_flag('RING_SKY')} sun={ring_flag('RING_SUN')} sheen={ring_flag('RING_SHEEN')} seamless={ring_flag('RING_SEAMLESS')}"
    relief_files=[ROOT/"tools"/"assets"/"ring_relief.py",ROOT/"tools"/"assets"/"data"/"ring_hull_shade.png"]
    if ring_flag("RING_SEAMLESS"):
        import ring_seamless
        relief_files.append(ROOT/"tools"/"assets"/"ring_seamless.py")
        relief_files.extend(ring_seamless.patch_files())
    fingerprint=hashlib.sha256(raw+Path(__file__).read_bytes()+flags.encode()+b"".join(f.read_bytes() for f in relief_files)).hexdigest()
    stamp=output/"scene-manifest.json"
    if stamp.exists() and json.loads(stamp.read_text()).get("fingerprint")==fingerprint and (output/"scene.bin").exists():
        print("Scene up to date; logos converted")
        return
    data=scene.export()
    if ring_flag("RING_GLINT"): data+=glint_block()
    (output/"scene.bin").write_bytes(data)
    stamp.write_text(json.dumps({"fingerprint":fingerprint,"flags":flags,"textures":len(scene.textures),
                               "parts":len(scene.parts),"bytes":len(data)},indent=2)+"\n")
    print(f"Exported original sky/ring ({len(scene.parts)} parts), 11 camera moves, and logo")


if __name__=="__main__":
    main()
