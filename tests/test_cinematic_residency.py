"""Run actual level resource cleanup/cache functions with host allocation sentinels."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class CinematicResidencyTests(unittest.TestCase):
    def test_shared_textures_survive_bsp_cleanup_and_final_exit_frees_them(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        source = (ROOT / "src/level.c").read_text()
        functions = "\n".join(re.search(
            rf"^static void {name}\(void\) \{{.*?^\}}", source, re.M | re.S
        ).group() for name in ("trim_scene_textures", "unload_bsp", "unload_assets"))
        fixture = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { uint32_t tag; } pak_texture;
typedef struct { void *mem; int tried; } gpu_texture;
typedef struct { unsigned shaders; int *tex; int vehicle; } model_t;
static int cinema_mode,loading_bsp;
static model_t models[1];
static uint32_t model_count=1,counts[7],entry_count=7;
static pak_texture *entries;
static gpu_texture *textures;
static FILE *pak;
static void *bsp,*xf,*xf_out,*chunk_order,*pvs,*chunk_owner;
static int *material_texture;
static unsigned chunk_order_count,pvs_count,pvs_words,max_chunk_vertices,max_part_vertices;
static int sky_available,sky_index,space_stars,space_galaxy,space_nebula;
static int sky_mesh_ready[2];
static int space_threshold,space_basis,space_engine_ready;
static uint32_t space_engine_shader;
static unsigned gpu_frees,model_unloads;
static void reset_fx_headers(void) {}
static void coll_free(void) {}
static void unload_models(void) { model_unloads++; }
static void pvr_mem_free(void *p) { assert(p);gpu_frees++;free(p); }
'''
        cases = r'''
int main(void) {
    int shader=2; models[0].shaders=1; models[0].tex=&shader;
    entries=calloc(entry_count,sizeof(*entries));
    textures=calloc(entry_count,sizeof(*textures));
    for(unsigned i=0;i<entry_count;i++) {
        entries[i].tag=100+i;textures[i].mem=malloc(4);textures[i].tried=1;
    }
    entries[0].tag=5; /* shared sky, even across a windowless shot */
    free(textures[4].mem); textures[4].mem=NULL; /* failed upload */
    material_texture=malloc(2*sizeof(int));
    material_texture[0]=1; material_texture[1]=4; counts[0]=2;
    void *sky=textures[0].mem,*shared=textures[1].mem,*actor=textures[2].mem;
    pak=tmpfile(); assert(pak); FILE *archive=pak;
    trim_scene_textures();
    assert(gpu_frees==3); /* outgoing BSP-only slots 3,5,6 */
    assert(textures[0].mem==sky && textures[1].mem==shared && textures[2].mem==actor);
    assert(!textures[4].tried); /* retry failure, don't poison next shot */
    cinema_mode=1; loading_bsp=8;
    trim_scene_textures();
    assert(gpu_frees==4 && !textures[2].mem && !textures[2].tried);
    assert(textures[0].mem==sky && textures[1].mem==shared);
    textures[2].mem=actor=malloc(4); /* mesh fallback reload */
    bsp=malloc(4);xf=malloc(4);xf_out=malloc(4);chunk_order=malloc(4);
    pvs=malloc(4);chunk_owner=malloc(4);max_part_vertices=99;
    unload_bsp();
    assert(!bsp && !xf && !xf_out && !chunk_order && !pvs && !chunk_owner);
    assert(!material_texture && !model_unloads && pak==archive);
    assert(textures[0].mem==sky && textures[1].mem==shared && textures[2].mem==actor);
    assert(max_part_vertices==99 && sky_index==-1);
    /* Partial next-BSP failure must still clean retained resources exactly once. */
    bsp=malloc(4);
    unload_assets();
    assert(gpu_frees==7 && model_unloads==1);
    assert(!pak && !entries && !textures && !bsp && !entry_count);
    unload_assets();
    assert(gpu_frees==7);
    return 0;
}
'''
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
            folder = Path(folder)
            c = folder / "residency.c"
            exe = folder / "residency.exe"
            c.write_text(fixture + functions + cases)
            subprocess.run([cc, "-std=c99", "-Wall", "-Wextra", str(c), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    unittest.main()
