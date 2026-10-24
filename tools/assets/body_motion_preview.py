"""Stage C review stills: actual C spring response on the preferred bind mesh.
Not an emulator/PVR render; this checks selected tissue, caps and direction.
Usage: python tools/assets/body_motion_preview.py --driver <body_motion_test.exe> --out-dir <scratch>
"""
from pathlib import Path
import argparse
import json
import subprocess
import numpy as np
from PIL import Image, ImageDraw
import body_weights as bw

ROOT=Path(__file__).resolve().parents[2]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--driver",type=Path,required=True)
    parser.add_argument("--out-dir",type=Path,required=True)
    args=parser.parse_args()
    data=np.load(ROOT/"export/h2/cortana/preview.npz")
    pos,tri,n=data["h2_pos"],data["h2_tris"],data["h2_n0"]
    weights=bw.weights(pos,n,tri); island=bw.hair_island(pos,n,tri)
    face=pos[tri[(~island[tri]).all(1)&(pos[tri,2].max(1)>.145)]]
    responses=subprocess.run([str(args.driver),"--preview"],check=True,text=True,capture_output=True).stdout.splitlines()
    args.out_dir.mkdir(parents=True,exist_ok=True)
    stats={}
    light=np.array([.5,-.3,1.0]);light/=np.linalg.norm(light)
    for line in responses:
        name,*values=line.split();v=np.array(values,float);moved=pos.copy()
        for i,weight in enumerate(weights):
            amount=(int(weight)&127)/127
            if not amount: continue
            if weight&128:
                q=pos[i]-np.array([-.006,0,.166])
                if abs(pos[i,1])<.005 or q@q<.0094**2: continue
                moved[i,1]+=np.sign(pos[i,1])*min(v[6]*amount,bw.HAIR_LIMIT)
            else:moved[i]+=v[:3] * amount if pos[i,1]>=0 else v[3:6]*amount
        selected=np.flatnonzero(weights>128)
        before=bw.mesh_distance(pos[selected],face);after=bw.mesh_distance(moved[selected],face)
        ratio=float(np.min(after/before))
        if ratio<.998: raise RuntimeError(f"{name}: face clearance ratio {ratio}")
        stats[name]={"driver":v.tolist(),"face_clearance_ratio":ratio,"active_hair_vertices":int((np.linalg.norm(moved[selected]-pos[selected],axis=1)>0).sum())}
        image=Image.new("RGB",(1320,840),(18,22,30));draw=ImageDraw.Draw(image)
        panels=[("Full mesh: actual displacement",(-.03,.03,-.005,.186),1.0),
                ("Rear hips: actual displacement",(-.025,.025,.078,.11),1.0),
                ("Bob tips: arrows magnified 100x",(-.021,.01,.149,.183),100.0)]
        for column,(label,bounds,magnify) in enumerate(panels):
            left=column*440
            lo,hi,zlo,zhi=bounds
            def project(p):
                # Left panel looks from the side, close-ups from the front/back.
                horizontal=(p[:,1] if column==1 else .8*p[:,1]-.6*p[:,0])
                scale=min(400/(hi-lo),700/(zhi-zlo))
                return np.c_[left+220+horizontal*scale,790-(p[:,2]-zlo)*scale]
            screen=project(moved)
            depth=-moved[:,0] if column==1 else .8*moved[:,0]+.6*moved[:,1]
            for ids in tri[np.argsort(depth[tri].mean(1))]:
                q=moved[ids]
                if q[:,2].max()<zlo or q[:,2].min()>zhi:continue
                normal=np.cross(q[1]-q[0],q[2]-q[0]);norm=np.linalg.norm(normal)
                shade=.25+.75*max(0,float(normal@light/norm)) if norm>0 else .25
                color=tuple(int(c*shade) for c in (95,180,240))
                draw.polygon([tuple(p) for p in screen[ids]],fill=color)
            for i in np.flatnonzero(weights):
                if pos[i,2]<zlo or pos[i,2]>zhi:continue
                x,y=screen[i]
                if left+8<x<left+432 and 60<y<808:
                    draw.ellipse((x-2,y-2,x+2,y+2),fill=(255,190,75))
                    if column==2 and weights[i]>128:
                        a=project(pos[[i]])[0];b=project((pos[i]+(moved[i]-pos[i])*magnify)[None])[0]
                        draw.line([tuple(a),tuple(b)],fill=(255,90,100),width=2)
            draw.text((left+12,48),label,fill=(230,235,245))
        draw.text((16,12),f"Stage C / {name} / AGE 30 / game amplitude; viewer applies 10% / bind geometry diagnostic, NOT PVR",fill=(240,240,240))
        draw.text((16,815),f"Hair clearance ratio {ratio:.6f}; hip offsets {v[2]:.6f}/{v[5]:.6f} u; hair driver {v[6]:.8f} u",fill=(230,235,245))
        image.save(args.out_dir/f"{name}.png")
    (args.out_dir/"preview.json").write_text(json.dumps(stats,indent=2)+"\n",encoding="utf-8")
    print(json.dumps(stats,indent=2))

if __name__=="__main__":main()
