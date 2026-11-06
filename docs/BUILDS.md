# Builds

One row per image made (the build number is images made for that version, not commits; see [VERSIONING.md](VERSIONING.md)).
`tools/build_number.py` reads and appends this table; `tools/build-game.ps1` calls it after a successful image.
Build profiles (F15.content, Lead 2026-11-03): one counter for every image; the name says the content: `halo-dce-v<NN>-b<N>.cdi` campaign + OUTPOST,
`-b<N>-mp<0.NN>.cdi` MULTIPLAYER only, `-b<N>-full-mp<0.NN>.cdi` both (after F15.exec); <0.NN> is the MP version, a label and not a counter.
The version is the percent, two digits: `v0.55` = 55 %, old rows spell it `0.5.5`; both are the same version and share one build counter.
MP images carry `-PARITYTEST` (always last) until she approves MULTIPLAYER.

| Version | Build | Commit | Image | sha256 | Date |
|---|---|---|---|---|---|
| 0.3.8 | 1 | 8b09a38 | halo-dce-v0.3.8-b1.cdi | 1e566ef5b781c33c29c36f050f67df148abd1b7d414d5a3e5a16f9f35471b989 | 2026-10-26 |
| 0.3.8 | 2 | 5a23074 | halo-dce-v0.3.8-b2.cdi | 8e3c23820b185ac41b201ceb8c45cb81244f1da4ad635047de57d75daf528b6c | 2026-10-26 |
| 0.3.8 | 3 | e570570 | halo-dce-v0.3.8-b3.cdi | 3b27a4cd56eb797cf78305508c9819ee2926b245bdc30fe65a9a9300cd8b7533 | 2026-10-27 |
| 0.3.8 | 4 | 70fe0fb | halo-dce-v0.3.8-b4.cdi | 5e9077539da84f1a7a6cac14f5a82eda300e0d470ac37ccc2a9ea33e22127086 | 2026-10-27 |
| 0.3.8 | 5 | b5387b0 | halo-dce-v0.3.8-b5.cdi | b400afc628d6571ebf178c6d4f81ec5e2ae7d37eb409f79bf360b8b5717343bd | 2026-10-27 |
| 0.3.8 | 6 | 341eea5 | halo-dce-v0.3.8-b6.cdi | 0521f0175cbda79f6e5b5589fd3227ef421d2f685b998fa64ebe6657a8cc15b4 | 2026-10-27 |
| 0.3.8 | 7 | 29f2190 | halo-dce-v0.3.8-b7.cdi | b3129f794c86bf77741ec348feaec1687fe87c780ebf0bdeea937c1f3ec11c14 | 2026-10-27 |
| 0.3.8 | 8 | 0516f3f-dirty | halo-dce-v0.3.8-b8.cdi | f21d6eb8df5107ce322b85339ee309aaa657e8f643f0d08f727969cf510ceee6 | 2026-10-28 |
| 0.3.8 | 9 | 84bc379 | halo-dce-v0.3.8-b9.cdi | 485a9345845acf280334f0f9da85fd54afb82436b1677907f52cb161b0a9cfbe | 2026-10-29 |
| 0.3.8 | 10 | ade013e-dirty | halo-dce-v0.3.8-b10.cdi | ea86de3fb82436156455bb493fbfb665a7be1ac0d11fd518b1b95addc959a116 | 2026-10-29 |
| 0.3.8 | 11 | 839b33f-dirty | halo-dce-v0.3.8-b11.cdi | e6b8889d4acb166ced1a2414162a5337b75e137e4a02e1576f1e62f24ae8092e | 2026-10-30 |
| 0.4.5 | 1 | d8c3fb5 | halo-dce-v0.4.5-b1.cdi | 1df59cd719651719b0e0c74f604168530cefd77ac621c7ba3b2ef232a19bf99b | 2026-10-30 |
| 0.4.5 | 2 | 38f2e3e-dirty | halo-dce-v0.4.5-b2.cdi | a83df2338d220ede0fa4810c925c142b35acbf3a94385030302fcb2e85464fd2 | 2026-10-30 |
| 0.4.5 | 3 | cfac5de | halo-dce-v0.4.5-b3.cdi | 2a0116a07032664f622bb12f10241499211269e3d4b0b13c9b3ba6051af3d935 | 2026-10-30 |
| 0.5.0 | 1 | df3d84d | halo-dce-v0.5.0-b1.cdi | 2943d1fb9bb1bfbe17fe887587370dbf4dc0464224e12b4cd9d4e3b766b3a9a6 | 2026-10-30 |
| 0.5.0 | 2 | 618c62a | halo-dce-v0.5.0-b2.cdi | b61ff961e9c977380e77d71d40789941dab235be9c9ad7652ba62799cd748999 | 2026-10-30 |
| 0.5.0 | 3 | bf5b447 | halo-dce-v0.5.0-b3.cdi | eb98c6acf407d47c2f7d2a70cb5de5443c325cf119f8a9e026bb9c82e567b8e7 | 2026-10-30 |
| 0.5.0 | 4 | 3a759d2 | halo-dce-v0.5.0-b4.cdi | 133bbe65e239aa0fe1397cb38f7c87079b82453455dddfaeb651a469b0981446 | 2026-10-30 |
| 0.5.0 | 5 | 4294ca0-dirty | halo-dce-v0.5.0-b5.cdi | 3f0f7f10b473abc02816bd9f8d07eacf9188c93812a5eb157fe07e4302d7dcdc | 2026-10-30 |
| 0.5.0 | 6 | b9c2411 | halo-dce-v0.5.0-b6.cdi | 9ec972d8ee94829da515e42c8aa799926a5e025e72363c3c8211d962257b398c | 2026-10-30 |
| 0.5.0 | 7 | 59ec979 | halo-dce-v0.5.0-b7.cdi | 359b42302759eccdebfd34fdeb9524a8e33de74190892b7c27247c759c26bc55 | 2026-10-30 |
| 0.5.0 | 8 | 08d4efa | halo-dce-v0.5.0-b8.cdi | 77e070759cd56ec33c96c718f05f471493ea6b981144a4a4e305ad12fa00a223 | 2026-10-31 |
| 0.5.0 | 9 | 40a8c16 | halo-dce-v0.5.0-b9.cdi | 20082c41a86f4f1cfcfd94b51ee4178d7913c6e1c875a42ccecebf77faf6639b | 2026-10-31 |
| 0.5.0 | 10 | 1779077 | halo-dce-v0.5.0-b10.cdi | 2b181aebf4619154ecd7fc34d8ff9b1b03d4c057a9f4dfd2d2b69ce21fce69fc | 2026-10-31 |
| 0.5.0 | 11 | e99cfcb | halo-dce-v0.5.0-b11.cdi | 3b9cfd359ead0eb6107929788f52d28311968ba7d9f4bcc685d6f2aa631cc7b7 | 2026-10-31 |
| 0.5.0 | 12 | 3f1b43c | halo-dce-v0.5.0-b12.cdi | 4664ed56991fbcc750b5dc6c87976a13c3691fa0c70b291e3cd79003dd06d3a1 | 2026-10-31 |
| 0.5.0 | 13 | 545b7d5 | halo-dce-v0.5.0-b13.cdi | 755021d34c8c9e15255f837f3b71ba897df5b65d167585f17158a0d9f5748966 | 2026-10-31 |
| 0.5.0 | 14 | 1c7793a | halo-dce-v0.5.0-b14.cdi | f9cf13e290e871b77e506fddfa2bb31540023e098b51ce710d13048fb8748a31 | 2026-10-31 |
| 0.5.0 | 15 | 0cdc4e5 | halo-dce-v0.5.0-b15.cdi | 6e8fdbeccd5fa6ea4c37ab2db1fb5f08d79bc3b3c2f41a046b01696ab5445ae1 | 2026-10-31 |
| 0.5.0 | 16 | efa8ed8 | halo-dce-v0.5.0-b16.cdi | 0f6ea976d536f3e72a4bcaaeb385ce50c1704bf2420176d9c1263eb4f803c8e0 | 2026-10-31 |
| 0.5.0 | 17 | c5410be | halo-dce-v0.5.0-b17.cdi | 75e543c713cb73b3475605aeeb3ca03ff14b78008e13861a44b93aea8604894c | 2026-10-31 |
| 0.5.0 | 18 | 2c4e41a | halo-dce-v0.5.0-b18.cdi | afba46d6c5d1fe4a372beccaa47f553db56105873ac3b68adbb530ac2e0b9aca | 2026-11-01 |
| 0.5.0 | 19 | 704ec3d-dirty | halo-dce-v0.5.0-b19.cdi | 2c5b42fb3cc329571df2d5d44058b7dcfea7f168618308e8ccc4f31ac4a1edbf | 2026-11-01 |
| 0.5.0 | 20 | 704ec3d-dirty | halo-dce-v0.5.0-b20.cdi | 3eabeaf15cf7df5d07343eeb5bbfef1a3eb118afd37c5d6356b78f15bc82a9c3 | 2026-11-01 |
| 0.5.0 | 21 | 704ec3d-dirty | halo-dce-v0.5.0-b21.cdi | 12407fd3527aedfae35a919922273d3c0380ece74f44f22b8b20b9f0e9694cf7 | 2026-11-01 |
| 0.5.0 | 22 | 196af63 | halo-dce-v0.5.0-b22.cdi | 552f2fd3108e89332e5266d7c6fbe5370615faf7965fb801f396c558e120f1b8 | 2026-11-01 |
| 0.5.0 | 23 | c031dc9 | halo-dce-v0.5.0-b23-PARITYTEST.cdi | 5419f05cdff1807158eb91194d40e74085980324e9a62589be66cbbf8ec9ac16 | 2026-11-01 |
| 0.5.0 | 24 | bdbda56 | halo-dce-v0.5.0-b24-PARITYTEST.cdi | a111e0518f3339730ff18525b1e24aa6788b37db9074a73eff75a754c5406dea | 2026-11-01 |
| 0.5.0 | 25 | 471242e | halo-dce-v0.5.0-b25-PARITYTEST.cdi | d1c573bfdd4cb0bb37a8a5063871a67bee2ef62ed292dea6ce683cd5c0ca6109 | 2026-11-01 |
| 0.5.3 | 1 | ad4c657 | halo-dce-v0.5.3-b1-PARITYTEST.cdi | 6c4e6af24c983a8696529eb31e545ca6b1b40a576531e8b5ce718e40c990d292 | 2026-11-01 |
| 0.5.3 | 2 | 0e68bc8 | halo-dce-v0.5.3-b2.cdi | e2692d0cefebc521b562be34dfaaea1fe795c7ed47f24f413d93a6751c9c8dd1 | 2026-11-01 |
| 0.5.3 | 3 | eb061db | halo-dce-v0.5.3-b3-TITLEONLY.cdi | 3c8177509c35f1c02937474976da2c4086c156bf8f23bf3ccfdd80264bf4d572 | 2026-11-02 | feature/menus eb061db, title and menus test only, never to testers; gallery pak hybrid (Dreamcast Magic not tested) |
| 0.5.3 | 4 | fe67989 | halo-dce-v0.5.3-b4-TITLEONLY.cdi | c0986cb23fea5221a730489d44ab99661a6a17271aee2bb4d32b35ee6dd52949 | 2026-11-02 | feature/menus fe67989, F-PRESETS-V43 menu test only, no maps no songs, never to testers |
| 0.5.5 | 1 | 7a7a4f1 | halo-dce-v0.5.5-b1.cdi | a8edadd57b0db4388404c28465c184fd3f057a8fae8c72b8e77710288b8eabee | 2026-11-03 | feature/release-0.5.5 7a7a4f1, v0.5.5 release candidate (menus v43, DOSSIER, sun, cutscene detail, MIP BIAS 0.75, Fidelity retune, Tier 1+2 -Os, F-MONITOR-FLY); not booted; audio: map_mono (995 of 1468 a10 manifest entries differ, sfx_common -3,105 B); H2 Cortana +116 KB b40 / d40, ff terminal +6.4 KB a30 / c40 / d20; a10 baked with the 11-02 13:35 editor pin; Junior 10 shards green except the a10 anims_whole fixture rerun |
| 0.5.5 | 2 | 0b85d0e | halo-dce-v0.5.5-b1-PARITYTEST.cdi | b56ca2afb92dfab794123c2467b172ef0845cc2d654cede77c8ab513da5e50e2 | 2026-11-03 feature/release-0.5.5 0b85d0e, PARITYTEST copy of v0.5.5 b1 for Parity's boot (full serial log), title reads Build 2, never to testers |
| 0.5.5 | 3 | 2d4f99f | halo-dce-v0.5.5-b3-PARITYTEST.cdi | 0fb10767d222bb71051a87bf0322de16c12083eb01ccb120d62fe09d534fea84 | 2026-11-03 | feature/multiplayer 2d4f99f, MP Disc 3 test image (Parity boot only, never to testers), not booted; MP ELF (DCE_MULTIPLAYER=1, full serial) as 1ST_READ.BIN, Blood Gulch + Hang 'Em High (MIDSHIP hosted), gallery.pak = release b1 bytes; MP ELF text +34,840 B, data +0, bss +160 B vs the b1 PARITYTEST campaign ELF; campaign SH-4 level.o identical |
| 0.55 | 4 | 6183cab | halo-dce-v0.55-b4.cdi | 044afba4a1e5a9a1d0c044037618e2bc636c78af573646e40fd7caab7cf55174 | 2026-11-03 | feature/multiplayer 6183cab (built from a detached clean bake tree at that commit; later commits 28fce9cc are tools only), v0.55 campaign image, PLAY_MODE gdemu full quality (1,388 MB, does not fit CD-R), not booted; all 9 campaign maps baked, a30 chunk-vis = byte-identical to the 11-02 file (race rebake, same SHA-256), title lockup, Recommended Settings (PC editor only), MP vehicle sound fix; Halo 2 Cortana from her disc, 3363_H2_Cortana removed; Zanzibar + Cyclotron arenas not yet regenerated with the builder (28fce9cc), next image, full 10-shard run + A10 golden/bridge on this bake still to do |
| 0.55 | 5 | 6183cab | halo-dce-v0.55-b5-mp0.15-PARITYTEST.cdi | 4cff745eb4583a64cc3ccbcb5a0ee0bea2f912b0faf471a710b35b8dac1c4b07 | 2026-11-03 | feature/multiplayer 6183cab (baked tree; image built from 28c284e3, later commits are docs and tools only), MP 0.15 test image (Parity boot only, never to testers), not booted; Blood Gulch + Hang 'Em High (MIDSHIP hosted), PLAY_MODE gdemu full quality (607 MB), MP vehicle sound (AICA 54 KB per map), title lockup, version swap; Zanzibar + Cyclotron arenas not yet regenerated with the builder (28fce9cc) |
| 0.55 | 6 | 3821f3c | halo-dce-v0.55-b6-mp0.15-PARITYTEST.cdi | 2371a48085a3ca1c33892b8e797513fa0b45b4008d8702177e3a9a70e69445f4 | 2026-11-04 | feature/pvp-modern, clean 3821f3cd; private Blood Gulch only, partial Disc 3 marker, RELS, PLAY_MODE gdemu; 86,407,273 B. Build increment only: campaign 55%, MP 15% unchanged. Full input verifier PASS; DPM1 53 records, 46,504,386 payload B; all 63 staged files and ELF boot program read back from CDI exactly. Story-art source pictures absent: verifier warning retained. No multiplayer gameplay, WAN, console or native PC cross-play acceptance; never to testers. |
| 0.55 | 7 | 05cfbdf4 | halo-dce-v0.55-b7-mp0.15-PARITYTEST.cdi | df892d57fc71fd8b6030dab567dd54bec5aec0b80a11bfbaa6860974b79fe28e | 2026-11-04 | feature/pvp-modern, clean source; Blood Gulch partial Disc 3, RELS, PLAY_MODE gdemu, native admission compiled, CROSSPLAY defaultOFF. 86,458,665 B. Campaign55/MP15 unchanged. Stage65 files and 2,371,956 B boot program match actual CDI/ELF exactly. Ten-shard failures retained with focused fixes: committed208 checks,179 pass/29 prerequisite skips. Story-art source warning retained. No paired gameplay, native world, console, DreamPi or WAN acceptance; private PARITYTEST only. |

| 0.55 | 8 | d06a9abf (feature/pvp-modern) | halo-dce-v0.55-b8-mp0.15-PARITYTEST.cdi | 3dee2b44af84b53001348175107c1a3f5d866dfe0974a3aaf99f5809aafcacab | 2026-11-04 |
| 0.55 | 9 | d8e352901c83a610c26b2ec38eb7e1e28960b640 | halo-dce-v0.55-b9-mp0.15-PARITYTEST.cdi | 6998e8824259be64c698aec7e188e8c6a8eb23f2b5cdeacd39f17ee591b73fa3 | 2026-11-04 |
| 0.55 | 10 | 1ef20e8397bc597959514d7ae6123605fd5885fd | halo-dce-v0.55-b10-mp0.15-PARITYTEST.cdi | b5ab136b0a00f6daec69103d5df32b3c8ed1d818bdf15fe4a61f465197e81fda | 2026-11-04 | Diagnostic only: MENU_TIMING_PROBE=1; 96 B state, +1664 B resident, VRAM/AICA0. Payload identical b9; no boot or performance acceptance. |
| 0.55 | 11 | ba3b53f550ebffb2b3b6b9be589b83bbd89e937f | halo-dce-v0.55-b11-mp0.15-PARITYTEST.cdi | 92781927dde05a2a85a10d8871acac050f2eee5f3d6d92adc254829a5b273699 | 2026-11-04 | Unbuffered music opens; same payload as b9, initial Flycast title smoke only. |

<!-- feature/multiplayer rows below (upstream numbering; feature/mp030-merge brought both lines together, the counter continues after the higher) -->
| 0.55 | 6 | 6e004ee | halo-dce-v0.55-b6-full-mp0.20-PARITYTEST.cdi | 92c77601be231bedf8c97c34361ef43997c790aec416654f7feac4cc59c5d3e2 | 2026-11-04 | feature/mp-night 6e004ee (clean detached bake tree at that commit), v0.55 + MP 0.20 SINGLE image of both halves (campaign + 13 MP maps, MP.BIN hop, 1,733 MB, PLAY_MODE gdemu full quality, does not fit CD-R), Parity boot only, never to testers, not booted; menus: ODST-style dark panel + Saira, EXTRAS (ONI DATABASE, DISCOGRAPHY, THEATRE), MP CUSTOMISE (NAME, COLOUR, SEX), GAME OPTIONS hub + 5 pages for all seven game types (faint rows have no engine read yet), game types Slayer, Team Slayer, King, Crazy King, CTF, Oddball, Race with flag/ball/Race-flag draw (no King hill ring, no nav icons); MP rocks without cross-quads, DCO touch fix, blended-ground fix, flag/ball far cuts; boot gate: VRAM LEDGER end of load >= 448 KB on BG/SW/BC/Damnation for CTF/Oddball/Race |
| 0.55 | 7 | 0485550 | halo-dce-v0.55-b7-full-mp0.30-PARITYTEST.cdi | 798a0d484f7ac90e9f2174dd212049ec79ff9950d1144d8afc75b35f2a25dfe6 | 2026-11-04 |
| 0.55 | 8 | 36690b5 | halo-dce-v0.55-b8-full-mp0.30.cdi | 89d49d860dd7ada9897f9da55880a6cdc5557924a19059fa44c0aa8e8af4d04c | 2026-11-04 |
| 0.55 | 9 | 617ec10 | halo-dce-v0.55-b9-full-mp0.30.cdi | f0267af76493176efe7a343321f8e1cca5c24d5c7469752aea4b61898e02cfa8 | 2026-11-04 |
| 0.55 | 13 | a7b68738 | halo-dce-v0.55-b13-mp0.45-PARITYTEST.cdi | 937bc1480b1444899052e989146b338c68de80963e00ef99e19fca9e6a29c75a | 2026-11-06 | Console image, MP only, DIRECTORY_CONSOLE_SETUP=1, feature/build13. Same code as the console session on ec1124b6 plus version and test readouts removed. This image: Flycast listed join through the relay only. |
| 0.55 | 13 | a7b68738 | halo-dce-v0.55-b13-mp0.45-web-PARITYTEST.cdi | 23bf8395cc363289125b16fa9ecac0ed48b0d00bbe03ba872a694ae39a1bbadf | 2026-11-06 | Web tool image, MP only, feature/build13. |
