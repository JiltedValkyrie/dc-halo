"""F1-F4 (docs/archive/campaign/RAM_DEGRADE_LADDER.md): the menu and credits buffers that were static image .bss (scene.c upload 1,048,576 B, credits_play.c pcm 131,072 B,
audio.c samples 65,536 B, credits_art_load.c chunk 65,536 B) are taken on screen entry and freed on exit; release_menu_buffers() (level.c) frees what is left at the start
of every load path. The slot logic runs on the host (tests/menu_buffers_test.c); the rest is source pins on the Dreamcast-only files.
Run: python -m unittest test_menu_buffers (from tests/)"""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path
from tests.support import function

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which("gcc") or shutil.which("cc")


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


def functions(text):
    """{name: body} of the top level functions (a header line at column 0 ending in '{', the body to the next '}' at column 0)."""
    out = {}
    lines = text.split("\n")
    i = 0
    while i < len(lines):
        m = re.match(r"^(?!\s)[A-Za-z_][\w\s\*]*?\b(\w+)\s*\([^;]*\)\s*\{\s*(/\*.*)?$", lines[i])
        if m and not lines[i].startswith(("typedef", "struct", "enum", "if", "for", "while", "switch")):
            j = i + 1
            while j < len(lines) and not lines[j].startswith("}"):
                j += 1
            out[m.group(1)] = "\n".join(lines[i + 1:j])
            i = j
        i += 1
    return out


def strip_comments(text):
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)


# every function that starts a load: the menu (title buffers, scene) is gone and the level / roll / viewer takes the heap
ENTRY_POINTS = ["level_view", "level_campaign", "level_firefight", "level_outpost_range", "level_gallery", "level_credits",
                "level_outpost_intro", "level_outpost_reader_doc", "level_outpost_reader",
                "level_multiplayer", "level_multiplayer_online"]
RELEASE_DELEGATES = {"level_view": "level_view_match", "level_multiplayer": "level_multiplayer_run",
                     "level_multiplayer_online": "level_multiplayer_run"}


class MenuBuffersTest(unittest.TestCase):
    @unittest.skipUnless(CC, "no C compiler")
    def test_slots_and_release_report_on_the_host(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "menu_buffers_test.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/menu_buffers_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout
            self.assertIn("menu buffers ok", out)

    def test_every_load_entry_point_releases_first(self):
        text = read("src/level.c")
        level = functions(text)
        # Both preprocessor signatures share one body. The later MP level_view
        # wrapper must remain a pure delegate, not overwrite the release check.
        self.assertRegex(text, r"static int level_view_match\([^;{}]*\) \{\s*#else\s*int level_view\([^;{}]*\) \{\s*#endif")
        shared = function("level_view", text)
        level["level_view_match"] = re.sub(r"^\s*#endif\b", "", shared.split("{", 1)[1][:-1], count=1)
        for wrapper, call in (
            ("level_view", "level_view_match(name, controls, video, resume, NULL)"),
            ("level_multiplayer", "level_multiplayer_run(controls, video, mp_index, type, team, bots, skill, score_to_win, human_female, human_armour, NULL, NULL)"),
        ):
            self.assertEqual(" ".join(strip_comments(level[wrapper]).split()), f"return {call};", wrapper)
        # Online admission may inspect its ticket before entering the shared
        # loader, but may not allocate/load/start a screen before that release.
        online = strip_comments(level["level_multiplayer_online"])
        # The probe branch delegates into the same release-checked loader.
        probe_start = online.index("#if DCE_OPENCE_WORLD_PROBE")
        probe_end = online.index("#endif", online.index("mp_net_native_probe_finish", probe_start)) + len("#endif")   # past the map choice's own #endif
        probe = " ".join(online[probe_start:probe_end].split())
        self.assertEqual(probe, "#if DCE_OPENCE_WORLD_PROBE opence_lobby_t *native=mp_net_native_probe_take(); "
                         "if (native) { mp_hang_watch_start(); #if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC "
                         "const int result=level_multiplayer_run(controls,video,(unsigned)native->map,"
                         "opence_settings_engine(&native->session.settings)==1u?MP_TYPE_CTF:opence_settings_engine(&native->session.settings)==4u?MP_TYPE_KING: "
                         "opence_settings_engine(&native->session.settings)==3u?MP_TYPE_ODDBALL: "
                         "opence_settings_engine(&native->session.settings)==5u?MP_TYPE_RACE:MP_TYPE_SLAYER,0,1,"
                         "MP_SKILL_NORMAL,15,human_female,0,NULL,native); #else "
                         "const int result=level_multiplayer_run(controls,video,MAP_MP_DEFAULT,0,0,1,"
                         "MP_SKILL_NORMAL,15,0,0,NULL,native); #endif mp_net_native_probe_finish(native); return result; } #endif")
        baseline = online[:probe_start] + online[probe_end:]
        prefix = baseline[:baseline.index("const int result = level_multiplayer_run(")]
        calls = set(re.findall(r"\b([A-Za-z_]\w*)\s*\(", prefix)) - {"if", "sizeof"}
        self.assertLessEqual(calls, {"mp_net_poll", "mp_net_take_load", "snprintf", "level_set_alt_chief", "mp_net_directory_drained", "timer_ms_gettime64", "thd_sleep", "for", "mp_hang_watch_start", "net_game_score_to_win"})
        for name in ENTRY_POINTS:
            self.assertIn(name, level, name)
            target = RELEASE_DELEGATES.get(name, name)
            self.assertIn(target, level, target)
            body = strip_comments(level[target]).split("\n")
            before = []
            for line in body:
                if "release_menu_buffers();" in line:
                    break
                before.append(line.strip())
            else:
                self.fail(f"{name} via {target} never calls release_menu_buffers()")
            # only a mode guard may come first (the build without the mode returns before it loads anything)
            for line in before:
                self.assertRegex(line, r"^$|^if\s*\(!\w+\)\s*return 0;$|^campaign_error\[0\] = 0;", f"{name}: code before release_menu_buffers(): {line}")

    def test_no_other_function_starts_a_load_unlisted(self):
        """Any non-static level.c function that sets up the PVR for a screen or calls level_view must be on the list (a new entry point cannot skip the release)."""
        text = read("src/level.c")
        level = functions(text)
        starters = []
        for name, body in level.items():
            if re.search(r"^(?:static\s)", next((l for l in text.split("\n") if re.match(rf"^[^\s].*\b{name}\s*\(", l)), "")):
                continue
            code = strip_comments(body)
            if re.search(r"\blevel_pvr_start\(|\blevel_view(?:_match)?\(|\blevel_firefight\(|\blevel_multiplayer_run\(", code):
                starters.append(name)
        self.assertEqual(sorted(set(starters) - set(ENTRY_POINTS) - {"level_firefight_contract"}), [],   # level_firefight_contract only sets the contract and calls level_firefight, which releases first
                          "a public level_* function that loads but does not release the menu buffers first")

    def test_main_releases_before_the_launch(self):
        main = read("src/main.c")
        launch = main[main.index("if (menu.launch_level) {"):]
        release = launch.index("release_menu_buffers();")
        for call in ("level_gallery(", "level_firefight(", "level_outpost_reader_doc(", "level_outpost_intro(", "level_outpost_range(", "level_credits(", "level_campaign("):
            self.assertLess(release, launch.index(call), call)
        # the autostart test path calls level_view, which releases itself
        self.assertIn("level_view(HALO_AUTOSTART_LEVEL", main)

    def test_release_row_uses_the_loadram_free_ram(self):
        level = read("src/level.c")
        body = functions(level)["release_menu_buffers"]
        self.assertIn("mb_release_all(owners, sizeof(owners) / sizeof(owners[0]), sys_free_ram)", body)
        self.assertIn("mb_format_row(", body)
        self.assertIn('printf("%s\\n", row);', body)
        self.assertLess(level.index("static size_t sys_free_ram(void)"), level.index("size_t release_menu_buffers(void)"))
        self.assertIn("audio_release_buffers", body)
        self.assertIn("credits_release_buffers", body)
        header = read("src/menu_buffers.h")
        self.assertIn('"HEAP menu buffers: free before %lu KB, after %lu KB (released %lu B)"', header)

    def test_no_static_array_left_for_the_four_buffers(self):
        patterns = {"src/scene.c": r"upload", "src/credits_play.c": r"pcm", "src/audio.c": r"samples", "src/credits_art_load.c": r"chunk|head"}
        for rel, names in patterns.items():
            code = strip_comments(read(rel))
            self.assertIsNone(re.search(rf"static\s+[\w\s]*\b(?:{names})\s*\[", code), f"{rel}: a static array is back")
        # no big static array at all in these four files
        for rel in patterns:
            for m in re.finditer(r"^static\s+[^(\n]*?\[([^\]\n]+)\]", strip_comments(read(rel)), flags=re.M):
                size = m.group(1)
                self.assertNotRegex(size, r"1024\s*\*\s*512|BUFFER_BYTES|CREDITS_BUFFER|CREDITS_ART_CHUNK", f"{rel}: {m.group(0)}")

    def test_the_buffers_are_slots_taken_on_entry_and_freed_on_exit(self):
        audio = strip_comments(read("src/audio.c"))
        self.assertIn("static mb_slot_t samples_slot;", audio)
        self.assertIn("mb_slot_acquire(&samples_slot, BUFFER_BYTES, alloc32)", audio)
        self.assertEqual(len(re.findall(r"mb_slot_release\(&samples_slot\)", audio)), 4)   # invalid:, audio_release_buffers, audio_shutdown, drop_music
        self.assertRegex(audio, r"size_t audio_release_buffers\(void\) \{\s*if \(stream != SND_STREAM_INVALID\) return 0;")   # a live stream keeps its buffer
        play = strip_comments(read("src/credits_play.c"))
        self.assertIn("mb_slot_acquire(&pcm_slot, CREDITS_PCM_BYTES, alloc32)", play)
        self.assertRegex(play, r"(?s)static void music_stop\(snd_stream_hnd_t s\) \{.*?mb_slot_release\(&pcm_slot\);", )
        art = strip_comments(read("src/credits_art_load.c"))
        self.assertIn("mb_slot_acquire(&chunk_slot, CREDITS_ART_CHUNK, alloc32)", art)
        self.assertRegex(art, r"(?s)void credits_art_close\(void\) \{.*?mb_slot_release\(&chunk_slot\);")

    def test_released_buffers_are_never_dereferenced(self):
        audio = strip_comments(read("src/audio.c"))
        self.assertIn("uint8_t *samples = samples_slot.p;", audio)
        self.assertRegex(audio, r"if \(!samples \|\| !have_music \|\|")
        play = strip_comments(read("src/credits_play.c"))
        self.assertRegex(play, r"int16_t \*pcm = pcm_slot\.p;\s*if \(!pcm\) \{ \*received = 0; return NULL; \}")
        art = strip_comments(read("src/credits_art_load.c"))
        self.assertIn(".chunk = chunk_slot.p,", art)
        stream = strip_comments(read("src/art_stream.c"))
        self.assertIn("if (!src->file || !src->chunk)", stream)
        scene = strip_comments(read("src/scene.c"))
        self.assertIn("if (upload && !(ui_hold && ui_uploaded)) {", scene)
        # allocation failure on entry: nothing crashes, the effect is skipped
        self.assertIn("goto invalid;", audio)
        self.assertRegex(play, r"(?s)mb_slot_acquire\(&pcm_slot.*?\{.*?return SND_STREAM_INVALID;", )
        self.assertRegex(art, r"(?s)mb_slot_acquire\(&chunk_slot.*?\{.*?return 0;", )

    def test_the_scene_upload_buffer_lives_with_the_menu(self):
        scene = strip_comments(read("src/scene.c"))
        self.assertIn("static uint16_t *upload;", scene)
        self.assertIn("upload=memalign(32,UI_BYTES);", scene)
        self.assertRegex(scene, r"(?s)void scene_shutdown\(void\) \{.*?free\(upload\);\s*upload=NULL;")
        self.assertEqual(1024 * 512 * 2, 1048576)
        init = functions(read("src/scene.c"))["scene_init"]
        self.assertRegex(init, r"(?s)if \(!upload\) \{.*?pvr_mem_free\(ui_texture\);.*?return -1;")   # a failed alloc gives the texture back
        # the margin of the texture stays transparent black
        self.assertIn("shz_memset8(upload,0,UI_BYTES);", init)

    def test_dead_buffers_are_not_reachable_from_a_level(self):
        """Only the menu loop (main.c), the credits roll and the audio stream use them. level.c reaches the credits only through credits_roll (level_credits, campaign_credits: the
        roll takes and frees its own buffers), the audio only through audio_poll (returns at once with no stream)."""
        for rel in ("src/level.c",):
            code = strip_comments(read(rel))
            for token in ("samples_slot", "pcm_slot", "chunk_slot", "scene_render(", "scene_init(", "credits_art_open(", "credits_art_load_now(", "credits_art_pump("):
                self.assertNotIn(token, code, f"{rel} uses {token}")
        for rel in sorted(p.name for p in (ROOT / "src").glob("*.c")):
            if rel in ("audio.c", "credits_play.c", "credits_art_load.c", "scene.c"):
                continue
            code = strip_comments(read("src/" + rel))
            for token in ("samples_slot", "pcm_slot", "chunk_slot"):
                self.assertNotIn(token, code, f"{rel} uses {token}")
        level = strip_comments(read("src/level.c"))
        # the roll's callers: the menu's CREDITS and the end of the campaign
        self.assertEqual(len(re.findall(r"credits_roll\(", level)), 2)


if __name__ == "__main__":
    unittest.main()
