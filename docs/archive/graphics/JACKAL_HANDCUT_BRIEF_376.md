# Jackal far, hand-cut brief (for her, via Lead) — 2026-11-15, Junior

**Why a brief and not a patch:** the Jackal far (Cortana's cut, 2026-11-10) is already a real cut, and I was told not to redo it. It is still over the all-tiers line (far at most 45% of the near's triangles AND vertices). Any further cut touches what she decided by hand (the heads), so the call is hers.

## Numbers (a30 models.pak blob, worst permutation per region; the same on a50 b30 b40 c10 c40 d20)

| Region | near (Performance) t / v | far now t / v | note |
|---|---|---|---|
| arms | 119 / 140 | 65 / 110 | |
| head, armored | 128 / 170 | 128 / 170 | Halo's own, uncut (her rule: both heads Halo's own) |
| head, base | 66 / 86 | 66 / 86 | Halo's own, uncut |
| legs | 132 / 204 | 104 / 168 | |
| shield | 76 / 120 (off: 16 / 31) | 54 / 83 | |
| torso | 142 / 198 | 74 / 126 | |
| **worst permutation, sum** | **597 / 832** | **425 / 657** (71% / 79%) | the armored head is the worst permutation |

Target by her rule: 268 t / 374 v (45%). Placed in the campaign: 457 Jackals (+15 majors), the third most placed mob.

## What is possible (honest)

- The two heads are 128 + 66 triangles and Halo's own. The armored head alone is 128 of the 268 allowed, so the body would have to fit in about 140 triangles (now 297): torso about 40, arms 30, legs 50, shield 20. That is a very coarse body.
- If the armored head may be cut by hand too (a 50-60 triangle helmet), the body can keep about 210: torso 60, arms 45, legs 70, shield 35. This is the realistic way to 45%.
- If she keeps both heads whole: the honest target is 55-60% (about 330-350 t), the body at about 200 t. Saves about 75-95 t and about 110-170 vertices a Jackal drawn far (about 0.2-0.3 ms ESTIMATE at 1.7 us a vertex), 457 placed.

## What a hand cut must respect (from the 2026-11-10 cut)

- The far is the ONLY slot to touch (the near is Halo's super low, whole, at every setting; no B / F tiers by design).
- Skin: keep Halo's own blend rows (the arms and legs blend between two bones at the elbow / knee); the tool's skin json for the far slot is `jackal_skin_far.json` (export/3d/characters/jackal, produced by `blender_cut_character.py jackal far`).
- No mirror twins (the Jackal is hunched and the shield arm is not symmetric).
- UV within 0.02 of the source surface (same rule as the marine arms, 2026-10-29); the file is `import/3d/<map>/characters/jackal/jackal_far.obj`, one file copied to all seven maps (`tests/test_jackal_far*`-style identical-copy pin).
- Sheets for Gouache first (near | shipped far | new far, close + 4 wu + 2 wu), then Parity.

## Cost of doing it

Blob: about -2.5 KB (body only) to -7.6 KB (to 268 t / 374 v) per map on 7 maps, VRAM 0, AICA 0. Work: one Blender session per variant; I can do the body cut with the sealed-QEM tool (Cortana's recipe, keep = the two heads) in one pass, but the armored head needs a hand-built low-poly helmet if she allows it.

## Decision needed from her

1. Both heads stay Halo's own whole (target 55-60%), or
2. the armored head may be cut by hand (target 45%), or
3. leave the Jackal as it is (71% / 79%).
