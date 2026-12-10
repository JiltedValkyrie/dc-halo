# Warthog chain gun: the tube chambers drawn inside out (analysis, parity side)

Written for: dc-halo-graphics (converter and draw owner, takes it over from dc-halo-vehicles), dc-halo-lead, her.
Status: ANALYSIS 2026-10-30, from the a30 tag data and OpenCE source. No code, no bake. hardware report: "the chambers that connect to the triangular parts, the triangles drew. I think the tube chamber vertices are facing the wrong way." Tracker: FEATURE_GAPS.md F61 (F54 neighbour).

## Result in one paragraph

The winding / normal hypothesis is REFUTED by the data: in every component of the chain gun's near geometry the source strip winding agrees with the vertex normals for 100 % of the triangles (no weak triangles), so `orient()` cannot mis-wind a chamber, and the shader is one-sided on the Xbox too. The strongest remaining suspect is the SKINNING of the blended chute tube (56 vertices weighted between frame chain, frame gun and frame gun mount base), not winding. A software test at several turret poses decides it (section 5).

## 1. Which parts are the chain gun (model `vehicles\warthog\warthog`, a30 tag set; same in the other maps)

- Shader `warthog chain gun` (soso): geometry 1 part 1 (hull region, 775 vertices, the near LOD0) and the `barrels` region geometries 0 / 3 / 6 / 9 (205 / 157 / 60 / 36 vertices, LOD 0..3), plus `warthog chain gun_blur` (18 vertices) in geometries 16-19 and `chain gun belt ammo` (18 vertices, schi alpha blended) in geometry 1 part 11.
- Nodes: `frame gun mount base` (1), `frame chain` (7), `frame gun` (8), `frame barrels` (13); parents: gun mount base is a child of hull, chain and gun are children of the mount base, barrels a child of gun. The default rotations are identity.
- Components of geometry 1 part 1 (welded by position; tris): 114 and 84 tris and the 54 / 54 / 18 / 16 / 16 tri pieces on frame gun; 99 / 48 / 24 / 24 on frame gun mount base; and ONE 64-triangle component (size 0.11 x 0.11 x 0.34, a tube) on nodes 1, 7 and 8 together: the blended feed chute. Tube-like (near cylinders by shape): the two 24-tri pieces (0.07 x 0.07 x 0.02) on the mount base and the 84-tri piece (tube-ness 0.84) on frame gun. The barrel region holds the discs and rings (44 / 32 / 24 tris, 0.04-0.06 across) and three 28-tri rods on frame barrels.

## 2. Shader flags (CONFIRMED in the tag)

`vehicles\warthog\shaders\warthog chain gun`: soso, material metal thick, model flags 0 (NOT two sided, NOT "not alpha tested"), shader flags 1 (the base shader flag, nothing to do with culling), detail `detail corroded metal light` x16 masked by the reflection mask INVERSE, cube `reflection diffuse metal`. OpenCE draws a soso with cull CCW (`rasterizer_xbox_models.c` model draw, D3DRS_CULLMODE D3DCULL_CCW), alpha test ON with reference 0x7F against the base map alpha (unless the not-alpha-tested bit is set): the tube shaders are one sided on the Xbox, and the alpha channel of `warthog chaingun` cuts holes.

## 3. Vertex normals vs strip winding (MEASURED, geometry 1 part 1 and geometry 0)

For each welded component: cross product of every triangle's source winding vs the sum of its corner normals; outwardness measured against the radial direction from the component's axis.

| component group | triangles | cross opposes normal | weak (cos below 0.3) | normals outward from the axis | winding cross outward |
| --- | ---: | ---: | ---: | ---: | ---: |
| geometry 1 part 1, all 645 listed triangles | 645 | 100 % | 0 % | 62 % .. 100 % per component | 0 % .. 38 % |
| geometry 0 (barrels LOD0) | 184 | 100 % | 0 % | 84 % .. 100 % | 0 % .. 16 % |
| geometry 3 (barrels LOD1) | 130 | about 98 % (a few triangles differ) | small | 58 % .. 100 % | 0 % .. 38 % |

Reading: every triangle of the near geometry is wound one way against its normals (the source convention: front faces clockwise, so the cross product points opposite the normal), uniformly; `convert_models.orient()` therefore reverses the whole part uniformly to the port's normal-aligned convention and flips no individual triangle against its neighbours. The outward percentages below 100 on the tubes (62-78 %) are the hollow tubes' inner walls, which carry inward normals as authored: an explicit inner surface, correct for a one sided shader seen from inside. Far LODs (geometry 3 and up, small pieces) show 94-98 % agreement, as the vehicles session measured: those few triangles are the only place orient() can pick a different side.

## 4. The skinning of the chute (the suspect)

- Vertex pairs (node0, node1) in geometry 1 part 1: (8, 84): 435 vertices, (1, 84): 284, (7, 8): 32, (1, 7): 24. The value 84 = raw 252 / 3 is not a node (the model has 18): it is the second-node field of single-node vertices; the weight of those is 32767 (= 1.0 on node 0), so they are harmless as long as the runtime gives weight 1 - w = 0 to the second node. The 56 vertices with (7, 8) and (1, 7) are really blended: the feed chute, mean weight about 0.66.
- OpenCE (`rasterizer.c:1923-1960`): node weight 0 = vertex weight / 32767 on node 0, weight 1 = 1 - weight 0 on node 1, node index = raw / 3; point = w0 x (M0 p) + w1 x (M1 p); the NORMAL is blended the same way and normalised, so a blended vertex's lighting follows both nodes. The tube bends as the gun pitches and the mount base yaws.
- Why this fits her description: only vertices that connect two nodes (the chute joining the gun and the mount base) can turn inside out when the node matrices differ and the blend is wrong: a swapped weight (w on node 1), an ignored second node, a blended normal not normalised, or a CPU back-face cull that decides winding from the unblended positions. Pieces on a single node (the triangular plates) cannot, which matches "the triangles drew".

## 5. Decisive test and the smallest fixes

TEST (graphics or whoever owns the vehicle draw; the data and the formula are above): software-skin geometry 1 part 1 per the OpenCE formula at turret poses (yaw 0 / 90 / 180 degrees, gun pitch -5 / +30) and, per component, compute the share of triangles whose screen winding differs from the rest pose; run the same through the port's skin (the same node matrices) and compare. If the port's share for the chute component is not the same as OpenCE's, the bug is in the port's two-node skin (weight direction, second node handling, normal blend) and the fix is there.
IF the test finds the winding of the chute flips in OpenCE's own blend too (a real fold): then the Xbox shows the same artefact and her complaint is a different surface: re-read her screenshot for which surface.
FALLBACK (only if the skin is exonerated): mark the chute component's shader row two sided in the part table so the tube draws from both sides. Not recommended first: it hides a skinning error and doubles the cost of 64 triangles (small).
NOT recommended: a per-part winding override from the strip: there is no normal / winding disagreement in the near parts to override.
Also check: the port's handling of the second-node sentinel (84 in the converted data: raw 252 / 3), and whether the alpha test (reference 0x7F on the base map alpha, OpenCE) is applied to this shader: a missing alpha test makes holes solid, a different symptom, but worth the same pass.

## 6. Unverified

Nothing booted, no screenshot of the bug seen, the port's skin code not read by me (the draw owner is graphics). The 84 sentinel decoding (raw 252 / 3) is inferred from the converted data; the raw second-node field was not inspected byte by byte. The a30 tag set was used; the Warthog in other maps shares the tags.
