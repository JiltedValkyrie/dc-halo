# b2 suite failures: environment vs regression (Parity, 2026-11-16, read-only)

Baseline: v1.00 b1 image (commit 16504676) had a green suite after "Suite fixes for v1.00". 16 commits since (git log 16504676..HEAD: #413/#414 arenas, 7c3eea78 languages, tranches E/D/A, C, B, F, #419, ja pool, lobby look). Source: build/test-logs shard and serial logs, failures_20261116.txt (35 rows, 33 distinct tests).

## REGRESSION (a commit since 16504676 changed what the test pins; fix the pin or the code)
| Test | Cause | Commit |
|---|---|---|
| Lows.test_the_limits_are_written_at_the_code | pins the comment "#338: blocking, it cannot be cut off at the budget" in crossplay_fetch.c; tranche E replaced that line | 670c0a3f (E) |
| Wording.test_menu_notes_and_the_split | counts the literal "Connected to a PC host. Matches come in a later build." == 2, now 3 (lobby look compares the note to it) | a21e61c5 (lobby look) |
| PopupLayer.test_depths | counts `d->z=2000.0f+hud_lift;` in hud.c == 4, now 8 (ja_quad adds 4 vertices) | 7c3eea78 (ja) |
| ContentFormat.test_native_oracle_and_c_gates | opence_content_test.c line 437 recomputes settings_crc over all player bytes; C's settings_crc skips players[i][30] (team_index) | 7a8592ac (C) |
| SanitizerProbe.test_every_sanitizer_build_asks_first | test_xp_lobby_layout.py and test_xp_pin_join_menu.py use -fsanitize without tests/host_cc.py skip_unless_sanitizer | 7a8592ac (C), 670c0a3f (D) |
| FontStamp.test_no_real_pak_is_touched | the stage wrote assets_build/menu/dossier_fonts_el.pak (a new Greek pak) outside the test's temp dir | 7c3eea78 (el pak) |
| GuestState.test_campaign_preprocessed_identity | src/level.c campaign tokens differ from the pinned 5764623e: intended campaign changes (ja_level_glyphs_open, lang_mission lock, ja_glyphs_frame hook). Needs a Lead decision to re-pin | 7c3eea78, 8ea31d3e |
| ArenaHost.test_table_is_current | arena_bake.py --check says STALE (header) (arenas files): arena_bake.py changed after b1 and no re-bake was committed. Probable regression; confirm on a clean stage, a damaged assets_build after the D: drop would give the same text | 6197dc20 (#413), b3f8439e (#414) |

## ENVIRONMENT (not a code change; skip)
| Tests | Cause |
|---|---|
| MpChupathingyGate.test_zero_and_one_build, POCBuild x4 (official servers file, public list anchor, off does not link, on compiles), StreamDiagBuildRule x2 (MP_CHUPATHINGY=1 and NET_MODEM_DIAG=1), CompactNanGuardFlags | make -n fails: "No rule to make target '/nokos/kernel/net/net_tcp.c'" and "sed: No such file": hand launch without KOS_BASE / MSYS usr/bin on PATH |
| DnsRetry, RealTls.test_dns_retry_on_fresh_link, LobbyLayout, PinJoinMenu.test_pin_join_sanitizers, CinematicResidencyTests | host gcc build fails: no netdb.h on MinGW, no -fsanitize runtime, gcc failing silently under the hand-launch shell. Senior ran these green in WSL |
| DceDirectory.setUpClass, DirectoryRuntime.test_public_dce_config... | ModuleNotFoundError: cryptography (system Python, not the build-venv) |
| RealEdit, MapSupport, Models x4, World x4, Numbers, D20Table x2, _FailedTest.test_mapeditor_render | ModuleNotFoundError: OpenGL |
| EditorQuietTests.test_the_helper_patches_popen... | ModuleNotFoundError: PySide6 |

Rerun the ENV group with the build-venv python and the MSYS2 MINGW64 shell (tools/kos_cc_check.sh header), the sanitizer ones in WSL.
