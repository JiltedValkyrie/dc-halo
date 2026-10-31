# TODO

Things that are decided but not started. Move an item to [ROADMAP.md](../../ROADMAP.md) or delete it when it is done. Newest first.

## Recreate the hand-cut meshes by script (her order, 2026-10-26)

`import/` is gitignored (the artist exchange folder, and Halo-derived data), so a clone cannot reproduce the hand cuts and a drive loss loses them.
Write scripts that recreate every hand-cut mesh **exactly** from the builder's own Halo discs, as a recipe per model instead of the mesh itself:

- the source tag, which Halo vertices and faces are kept, moved or added, the UV rule, and any part taken from another model (her lever part on the assault rifle);
- the converter replays the recipe and the result must equal the current `import/3d` file triangle for triangle (the checks: assault rifle first person 958 tris,
  `tree_leafy_doublewide` arena cut 258 tris, the Chief 1767, the dropship, the Wraith, the cuts in [docs/archive/graphics/PROP_REDUCTIONS.md](../graphics/PROP_REDUCTIONS.md));
- the Cortana package already regenerates from the user's own Halo 2 disc (`tools/assets/h2_cortana.py`) and needs no recipe;
- start only on her word, after the numbered image `halo-dce-v0.3.8-b2.cdi`.

Until then: decide whether `import/` gets a private backup (a private repo or a second drive). Not decided.

## Parked, small

- Cortana glint quad at the chest light: a separate step after the base Cortana look has been booted ([plans/SH4DER_CORTANA.md](../graphics/SH4DER_CORTANA.md)).
- Script parking (`PARK_THREADS`) on c10 and c40 after b40 has been booted ([plans/MAP_STARTS_NOTES.md](../campaign/MAP_STARTS_NOTES.md)).
- c10 Pelican scope (MAP_STARTS P5b): needs a retail-map bake and a boot.
- Weapons other than the assault rifle: the machine-decimated near and first-person models are fine (her ruling 2026-10-26); the far tier and the OUTPOST / FIREFIGHT lowest tier are Halo's own super-low. No more hand cuts planned.
- After the tester build: the transparent-layer audit (sky bake), the plasma and needler single-player changes, the plasma pistol overheat sound.
