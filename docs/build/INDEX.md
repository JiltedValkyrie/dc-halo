# Build index

Build, versioning, profiling, map editor, probe images, perf notes. One row per item. Detail files agent-only, in docs/archive/build/ (link in last column).

| ID | Name | Short description | Status | Date | Detail |
|---|---|---|---|---|---|
| BLD-01 | BUILD.md | How to bake, build, stage and make an image; strict build requirements, self-checks, disc profiles, bake / build / test rules | LIVING | 2026-11-10 | [BUILD.md](../BUILD.md) |
| BLD-02 | BUILDS.md | One row per image made (build number, commit, sha256, notes) | LIVING | 2026-11-04 | [BUILDS.md](../BUILDS.md) |
| BLD-03 | VERSIONING.md | Version = percent, MP version, image names, CDI file names | LIVING | 2026-11-04 | [VERSIONING.md](../VERSIONING.md) |
| BLD-04 | PERF_NOTES.md | Boot results and perf notes log | LIVING | 2026-11-04 | [PERF_NOTES.md](../PERF_NOTES.md) |
| BLD-05 | Release notes | Player release notes per build, newest first (Gouache drafts, Lead approves) | LIVING | 2026-11-04 | [RELEASE_NOTES.md](../archive/build/RELEASE_NOTES.md) |
| BLD-06 | dce-map-editor | Model or card per object, cutscene actors and placements, baking cards | LIVING | 2026-10-30 | [DCE_MAP_EDITOR.md](../archive/build/DCE_MAP_EDITOR.md) |
| BLD-07 | Cutscene editor (now dce-map-editor) | What still applies: versions and the build pin | LIVING | 2026-10-30 | [CUTSCENE_EDITOR.md](../archive/build/CUTSCENE_EDITOR.md) |
| BLD-08 | On-screen profiling | PAUSED menu DEBUG INFO views, per model list, KOS panel | LIVING | 2026-10-30 | [PROFILING.md](../archive/build/PROFILING.md) |
| BLD-09 | Spec: serial breakdown of update frames over 200 ms | Hitch log proposal, serial only | OPEN PROPOSAL | 2026-10-31 | [F90_update_hitch_log_spec.md](../archive/build/F90_update_hitch_log_spec.md) |
| BLD-10 | FIELD OPS hardware probe (test image fieldops-test-1) | Probe for the VMU minigame; built, not booted, not a release | OPEN | 2026-10-30 | [FIELDOPS_PROBE.md](../archive/build/FIELDOPS_PROBE.md) |
| BLD-11 | Phase 0: can OpenCE compile for SH4? | Result of the syntax-only compile of the OpenCE sources | DONE | 2026-10-16 | [PHASE0.md](../archive/build/PHASE0.md) |
| BLD-12 | SH4ZAM review 2026-10-28 | Two reviewers and a fixer over the math, OUTPOST headers and image overwrite safety | DONE | 2026-10-28 | [SH4ZAM_REVIEW.md](../archive/build/SH4ZAM_REVIEW.md) |
| BLD-13 | build_map phases | Several maps bake by step type: lights, sound, campaign chain, sound, cards, chunk-vis one map at a time; dependencies and risks | CODED 2026-11-05 (proof = first real multi-map bake) | 2026-11-05 | [BUILD_PHASES.md](../archive/build/BUILD_PHASES.md) |
| BLD-14 | Resource audit b12 (gameplay) | RAM and VRAM audit from the b11 / b12 serial logs, guesses marked | DONE | 2026-10-31 | [RESOURCE_AUDIT_b12.md](../archive/build/RESOURCE_AUDIT_b12.md) |
| BLD-15 | F62 collision cost profile | Host profile of Truth and Reconciliation collision cost, ranked exact proposals | OPEN | 2026-11-07 | [F62_collision_profile.md](../plans/F62_collision_profile.md) |
| BLD-16 | Locked static bakes | Existing maps reuse approved chunk visibility; new maps bake once; automatic artifact restore | CODED steps 1-3 + 5 (lock, verifier, reuse, developer refresh) | 2026-11-12 | [STATIC_BAKES_PLAN.md](../archive/build/STATIC_BAKES_PLAN.md) |
| BLD-17 | Bitmaps sharding measurement (#315) | bitmaps.pak single loop vs chunks auto with the RAM guard, measured in a scratch output | DONE | 2026-11-12 | [BITMAPS_CHUNKS_315.md](../archive/build/BITMAPS_CHUNKS_315.md) |
| BLD-18 | Boot checklist: open needs-boot issues #282-#313 | One line per issue: map, what to look at, preset, pass condition, grouped by map | LIVING | 2026-11-14 | [BOOT_CHECKLIST_NEEDS_BOOT.md](../archive/build/BOOT_CHECKLIST_NEEDS_BOOT.md) |
| BLD-19 | A Build opens no terminal windows (#322) | Cause by code, measured, and the hidden-worker fix | DONE | 2026-11-13 | [SILENT_BUILD_322.md](../archive/build/SILENT_BUILD_322.md) |
| BLD-20 | Real hardware test matrix + crash photo protocol | Campaign map and MP round checks, GDemu crash page photo steps, extra IO / A-B boot photos, round sheet | LIVING | 2026-12-02 | [HW_TEST_MATRIX.md](../archive/build/HW_TEST_MATRIX.md) |
| BLD-21 | Release-candidate hardware rounds 16-20 Dec | Day by day plan: maps, MP rows, photos, GO list (Parity reviewed; open: second person, day 19-20 split) | OPEN | 2026-12-02 | [RC_ROUNDS_16_20DEC.md](../archive/build/RC_ROUNDS_16_20DEC.md) |
