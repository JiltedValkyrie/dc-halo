"""One-shot, pinned recovery of the native POC onto the Build 14 fork.

No network access, assets, branch switching, commits, or pushes here.
The caller must supply --apply and the exact current HEAD; CI separately runs
checks before committing only the paths in the generated receipt. Once the
receipt exists this recipe refuses to reapply over subsequent source work.
"""
from __future__ import annotations
import argparse
import bisect
import difflib
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile
import io
BASE = 'dc188de0590978573d7d05f16344b165aac621be'
CHECKPOINT = '30554dafbc34e0cd5de40179639f34bc4ed23caf'
BUILD14 = '3855458d1c9afa33487b23b2b91b3dfea01f379d'
RECEIPT = 'tools/net/chupathingy_runtime_receipt.json'
PATHS = ('mk/mp.mk', 'src/gameplay.c', 'src/gameplay.h', 'src/level.c', 'src/net/copyleft/opence_authority.c', 'src/net/copyleft/opence_authority.h', 'src/net/copyleft/opence_control.c', 'src/net/copyleft/opence_control.h', 'src/net/copyleft/opence_distributed.c', 'src/net/copyleft/opence_distributed.h', 'src/net/copyleft/opence_level_authority.inc', 'src/net/copyleft/opence_level_reports.inc', 'src/net/copyleft/opence_level_tick.inc', 'src/net/copyleft/opence_lobby.c', 'src/net/copyleft/opence_lobby.h', 'src/net/copyleft/opence_player_state.c', 'src/net/copyleft/opence_prediction.c', 'src/net/copyleft/opence_prediction.h', 'src/net/copyleft/opence_reports.c', 'src/net/copyleft/opence_reports.h', 'src/net/copyleft/opence_tick.c', 'src/net/copyleft/opence_tick.h', 'src/net/copyleft/opence_weapons.c', 'src/net/copyleft/opence_weapons.h', 'src/net/copyleft/opence_world.c', 'src/net/copyleft/opence_world.h', 'src/weapon.c', 'src/weapon.h', 'tests/gameplay_native_tick_test.c', 'tests/opence_authority_test.c', 'tests/opence_control_test.c', 'tests/opence_distributed_test.c', 'tests/opence_level_authority_test.c', 'tests/opence_level_tick_test.c', 'tests/opence_prediction_test.c', 'tests/opence_reports_test.c', 'tests/opence_tick_test.c', 'tests/opence_weapons_test.c', 'tests/opence_world_test.c', 'tests/test_opence_authority.py', 'tests/test_opence_distributed.py', 'tests/test_opence_level_authority.py', 'tests/test_opence_level_tick.py', 'tests/test_opence_prediction.py', 'tests/test_opence_reports.py', 'tests/test_opence_tick.py', 'tests/test_opence_weapons.py')

def recover(root: Path, before: Path, after: Path) -> None:
    for rel in PATHS:
        dest, base, source = (root / rel, before / rel, after / rel)
        if not source.is_file():
            raise ValueError('unexpected checkpoint deletion: ' + rel)
        if not dest.exists():
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(source.read_bytes())
        elif dest.read_bytes() == source.read_bytes():
            continue
        else:
            merged = subprocess.run(['git', 'merge-file', '-p', '-L', 'BUILD14', '-L', 'NATIVE_BASE', '-L', 'CHECKPOINT', str(dest), str(base), str(source)], capture_output=True)
            if merged.returncode not in (0, 2) or (merged.returncode and rel != 'src/level.c'):
                raise RuntimeError('unexpected merge conflict: ' + rel)
            dest.write_bytes(merged.stdout)
    p = root / 'src/level.c'
    s = p.read_text()
    s = re.sub('<<<<<<<[^\n]*\n=======\n.*?>>>>>>>[^\n]*\n', '', s, count=1, flags=re.S)
    s = re.sub('<<<<<<<[^\n]*\n.*?>>>>>>>[^\n]*\n', '        const uint32_t rows = native_probe ? GP_MAX_ACTORS : online ? MP_LEVEL_BOTS : r->match.game.count > 1 ? (uint32_t)r->match.game.count - 1u : 1u;\n', s, count=1, flags=re.S)
    assert '<<<<<<<' not in s
    s = s.replace('    mp_native_t native;', '    mp_native_t *native; /* POC state exists only for a selected native match. */')
    s = s.replace('r->native.', 'r->native->').replace('mp_run->native.', 'mp_run->native->')
    s = s.replace('mp_native_t *n=&r->native;', 'mp_native_t *n=r->native;')
    needle = '    if (bots_here) r->work = (mp_nav_work_t *)(void *)((char *)r + work_at);'
    assert needle in s
    s = s.replace(needle, '#if DCE_OPENCE_WORLD_PROBE\n    if (native_probe) {\n        /* Not part of the ordinary DCE match allocation. Preserve the end-load\n         * reserve even before assets are loaded; final check is before LOADED. */\n        if (sys_free_ram() < sizeof(mp_native_t) + 2u * 1024u * 1024u ||\n            !(r->native = calloc(1, sizeof *r->native))) {\n            free(r);\n            snprintf(campaign_error,sizeof campaign_error,"CROSSPLAY: insufficient match memory");\n            return -1;\n        }\n        r->native->lobby=native_probe;\n        r->native->pose_actor=-1;\n    }\n#endif\n' + needle)
    s = s.replace('#if DCE_OPENCE_WORLD_PROBE\n    r->native->lobby=native_probe;\n    r->native->pose_actor=-1;\n#endif\n', '')
    s = s.replace('    free(r->ng_buf); free(r->nav_buf); free(r);', '#if DCE_OPENCE_WORLD_PROBE\n    free(r->native);\n#endif\n    free(r->ng_buf); free(r->nav_buf); free(r);')
    s = s.replace('    r->rng = online ? online->match.seed : (uint32_t)timer_ms_gettime64() * 2654435761u + 0x2545f491u;', '    r->rng = online ? online->match.seed : (uint32_t)timer_ms_gettime64() * 2654435761u + 0x2545f491u;\n#if DCE_OPENCE_WORLD_PROBE\n    if (native_probe) r->rng = ((opence_lobby_t *)native_probe)->session.admission_seed;\n#endif')
    s = s.replace('        opence_lobby_probe_detach(native_probe);\n        opence_world_close(&r->native->world);', '        opence_lobby_probe_detach(native_probe);\n        opence_tick_close(&r->native->tick);\n        opence_authority_close(&r->native->authority);\n        opence_reports_close(&r->native->reports);\n        opence_world_close(&r->native->world);')
    s = s.replace('    if (!mp_native_load_metadata(r) ||', '    if (sys_free_ram() < 2u * 1024u * 1024u || pvr_mem_available() < 448u * 1024u) {\n        snprintf(campaign_error,sizeof campaign_error,"CROSSPLAY: memory reserve not met");\n        return -1;\n    }\n    if (!mp_native_load_metadata(r) ||')
    s = s.replace('loading_show("PC map test", "Gameplay is incomplete. B / BACKSPACE: cancel");', 'loading_show("CROSSPLAY POC", "Synchronizing players. B / BACKSPACE: cancel");')
    s = s.replace('PC map test:', 'CROSSPLAY POC:')
    p.write_text(s)
    for rel in ['src/net/copyleft/opence_level_tick.inc', 'src/net/copyleft/opence_level_reports.inc', 'src/net/copyleft/opence_level_authority.inc']:
        p = root / rel
        s = p.read_text().replace('r->native.', 'r->native->').replace('mp_run->native.', 'mp_run->native->').replace('mp_native_t *n=&r->native;', 'mp_native_t *n=r->native;')
        p.write_text(s)
    for rel in ['tests/opence_level_tick_test.c', 'tests/opence_level_authority_test.c', 'tests/opence_reports_test.c']:
        p = root / rel
        s = p.read_text()
        if 'mp_native_t native;' in s:
            s = s.replace('mp_native_t native;', 'mp_native_t *native;')
            pos = s.find('static mp_run_t ')
            if pos < 0:
                raise RuntimeError(rel)
            s = s[:pos] + 'static mp_native_t native_storage;\n' + s[pos:]
            s = s.replace('r->native.', 'r->native->').replace('mp_run->native.', 'mp_run->native->').replace('run.native.', 'run.native->')
            s = s.replace('memset(&run,0,sizeof run);', 'memset(&run,0,sizeof run);memset(&native_storage,0,sizeof native_storage);run.native=&native_storage;')
            p.write_text(s)
    R = root
    p = R / 'mk/mp.mk'
    s = p.read_text()
    s = s.replace('MP_OPENCE ?= 0', '# Experimental, direct native client. Requires both compile-time and menu opt-in.\nMP_CHUPATHINGY ?= 0\nifneq ($(filter-out 0 1,$(MP_CHUPATHINGY)),)\n$(error MP_CHUPATHINGY must be 0 or 1)\nendif\nifeq ($(MP_CHUPATHINGY),1)\nMP_OPENCE ?= 1\nMP_OPENCE_WORLD_PROBE ?= 1\nifneq ($(MP_OPENCE),1)\n$(error MP_CHUPATHINGY requires MP_OPENCE=1)\nendif\nifneq ($(MP_OPENCE_WORLD_PROBE),1)\n$(error MP_CHUPATHINGY requires MP_OPENCE_WORLD_PROBE=1)\nendif\nMP_FLAGS += -DDCE_CHUPATHINGY_POC=1\nendif\nMP_OPENCE ?= 0')
    s = s.replace('MP_ONLY_OBJS += build/mp/opence_tick.o', 'ifeq ($(MP_CHUPATHINGY),1)\nMP_ONLY_OBJS += build/mp/opence_tick.o')
    needle = 'build/mp/opence_reports.o\n'
    assert needle in s
    s = s.replace(needle, needle + 'endif\n', 1)
    s = s.replace('@echo "$(MP_OPENCE) $(MP_OPENCE_WORLD_PROBE)"', '@echo "$(MP_OPENCE) $(MP_OPENCE_WORLD_PROBE) $(MP_CHUPATHINGY)"')
    s += '\n# Private POC ELF only: no map download, public server or automatic image build.\n.PHONY: chupathingy-poc-elf\nchupathingy-poc-elf:\n\t$(MAKE) mp-elf MP_CHUPATHINGY=1 MP_OPENCE=1 MP_OPENCE_WORLD_PROBE=1\n'
    p.write_text(s)
    p = R / 'src/net/copyleft/opence_content.h'
    s = p.read_text()
    s = s.replace('#define OPENCE_CONTENT_GAME_CAPABILITIES 0u', '#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC\n/* The POC links actual movement, inventory, weapons and report owners.\n * This is implementation selection, NOT a claim of hardware/live acceptance. */\n#define OPENCE_CONTENT_GAME_CAPABILITIES (OPENCE_CAP_ALL & ~(OPENCE_CAP_MAP_WEAPONS | OPENCE_CAP_VEHICLES))\n#else\n#define OPENCE_CONTENT_GAME_CAPABILITIES 0u\n#endif')
    p.write_text(s)
    p = R / 'src/net/copyleft/opence_lobby.c'
    s = p.read_text()
    s = s.replace('        result==OPENCE_CONTENT_MISSING_CAPABILITY) l->probe_valid=1;', '#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC\n        result==OPENCE_CONTENT_OK) l->probe_valid=1;\n#else\n        result==OPENCE_CONTENT_MISSING_CAPABILITY) l->probe_valid=1;\n#endif')
    s = s.replace('        if (!opence_content_world_ticket(&l->probe_ticket,&l->session,l->generation,', '#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC\n        if (!opence_content_ticket(&l->probe_ticket,&l->session,l->generation,\n#else\n        if (!opence_content_world_ticket(&l->probe_ticket,&l->session,l->generation,\n#endif')
    p.write_text(s)
    p = R / 'tests/opence_level_tick_test.c'
    s = p.read_text().replace('mp_native_t *n=&run.native;', 'mp_native_t *n=run.native;')
    p.write_text(s)
    p = R / 'tests/opence_level_authority_test.c'
    s = p.read_text()
    a = s.index('typedef struct {\n    struct {mp_game_t game;} match;')
    b = s.index('static gameplay_t gameplay;', a)
    s = s[:a] + 'typedef struct {opence_world_t world;opence_reports_t reports;uint32_t life[2];int32_t life_id[2];\n    mp_motion_t motion[2];int8_t desired_zoom;} fixture_native_t;\ntypedef struct {struct {mp_game_t game;} match;fixture_native_t *native;} mp_run_t;\nstatic fixture_native_t native_storage;\n' + s[b:]
    s = s.replace('r->native.', 'r->native->').replace('static mp_run_t run;', 'static mp_run_t run={.native=&native_storage};')
    p.write_text(s)
    for rel in ['tests/test_opence_level_tick.py', 'tests/test_opence_level_authority.py', 'tests/test_opence_weapons.py', 'tests/test_opence_reports.py']:
        p = R / rel
        s = p.read_text()
        s = s.replace('"-DDCE_OPENCE=1",', '"-DDCE_OPENCE=1", "-DDCE_CHUPATHINGY_POC=1",')
        p.write_text(s)
    p = R / 'tests/test_gameplay_native_tick.py'
    s = p.read_text()
    s = s.replace('f"-DDCE_OPENCE={native}",', 'f"-DDCE_OPENCE={native}", f"-DDCE_CHUPATHINGY_POC={int(bool(mp and native and bound))}",')
    p.write_text(s)
    p = R / 'tests/opence_level_tick_test.c'
    s = p.read_text().replace('#include "gameplay.h"', '#include "gameplay.h"\n#include "collision.h"')
    s = s.replace('#define mp_motion_local_step(m,a,pi,k,s,st,p,c,u,i) fixture_move(0,p,i)', '#define mp_motion_local_step(m,a,pi,k,s,st,p,c,u,i) ((void)(s),(void)(st),fixture_move(0,p,i))')
    s = s.replace('#define mp_motion_step(m,b,id,a,pi,k,s,st,p,c,u,i) fixture_move(1,p,i)', '#define mp_motion_step(m,b,id,a,pi,k,s,st,p,c,u,i) ((void)(s),(void)(st),fixture_move(1,p,i))')
    s = s.replace('if(fault==0)fail_move=1;if(fault==1)fail_move=2;if(fault==2)fail_arms=1;', 'if(fault==0)fail_move=1;\n        if(fault==1)fail_move=2;\n        if(fault==2)fail_arms=1;')
    s = s.replace('if(fault==3)fail_game=1;if(fault==4)have_tags=0;', 'if(fault==3)fail_game=1;\n        if(fault==4)have_tags=0;')
    p.write_text(s)
    p = R / 'tests/test_opence_weapons.py'
    s = p.read_text().replace('"-Werror", *flags,', '"-Werror", "-DDCE_CHUPATHINGY_POC=1", *flags,')
    p.write_text(s)
    p = R / 'tests/gameplay_native_tick_test.c'
    s = p.read_text()
    s = s.replace('int main(void) {\n#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE', 'int main(void) {\n#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE && defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC')
    s = s.replace('    saved=g;', '    memcpy(saved,&g,sizeof g);\n    float saved_death_age=g.actors[0].death_age;')
    s = s.replace('g.actors[0].death_age>saved.actors[0].death_age', 'g.actors[0].death_age>saved_death_age')
    p.write_text(s)
    p = R / 'tests/test_gameplay_native_tick.py'
    s = p.read_text()
    pos = s.index('    def test_default_modes_compile_out')
    a = s[:pos]
    b = s[pos:].replace('f"-DDCE_CHUPATHINGY_POC={int(bool(mp and native and bound))}",', '"-DDCE_CHUPATHINGY_POC=0",')
    p.write_text(a + b)
    p = R / 'tests/opence_level_tick_test.c'
    s = p.read_text().replace('"MAmAGEHPSR"', '"MAmaGEHPSR"').replace('"MAmAGEHPSMAmAGEHPSMAmAGEHPSR"', '"MAmaGEHPSMAmaGEHPSMAmaGEHPSR"')
    p.write_text(s)
    p = R / 'src/menu.c'
    s = p.read_text()
    s = s.replace('    m->mp_crossplay ^= MENU_XPLAY_LAN;', '    if (menu_net_crossplay) (void)menu_net_crossplay(m, !m->mp_native);', 1)
    needle = '        if (m->mp_kind == MP_KIND_FIND && m->mp_kind_row == MP_KIND_JOIN) {   /* the signed match list; its first row refreshes, its second is DIRECT CONNECT */'
    assert needle in s
    s = s.replace(needle, needle + '\n            if (menu_mp_crossplay_on(m)) {\n                /* Native POC: the explicit address page, not the DCE directory. */\n                m->page=PAGE_MP_JOIN; m->mp_join_row=MP_JOIN_ADDRESS;\n                m->mp_join_edit=0; m->mp_join_listed=0; return MENU_ACCEPT;\n            }')
    s = s.replace('else if (m->mp_kind == MP_KIND_FIND && menu_mp_crossplay_on(m)) return MENU_SILENT;', 'else if (menu_mp_crossplay_on(m)) return MENU_SILENT;')
    p.write_text(s)
    p = R / 'src/menu.h'
    s = p.read_text()
    old = 'static inline int menu_mp_crossplay(const menu_t *m) { return m->mp_crossplay & (m->mp_kind == MP_KIND_FIND ? MENU_XPLAY_FIND : m->mp_kind == MP_KIND_LAN ? MENU_XPLAY_LAN : 0u); }'
    new = 'static inline int menu_mp_crossplay(const menu_t *m) { return menu_mp_crossplay_on(m) && (m->mp_kind == MP_KIND_FIND || m->mp_kind == MP_KIND_LAN); }'
    assert old in s
    s = s.replace(old, new)
    s = s.replace('return m->mp_crossplay & MENU_XPLAY_LAN ? MENU_LAN_PC : MENU_LAN_NONE;', 'return menu_mp_crossplay_on(m) ? MENU_LAN_PC : MENU_LAN_NONE;')
    p.write_text(s)
    p = R / 'src/net/menu_net.c'
    s = p.read_text()
    s = s.replace('if (profile == OPENCE_CONTENT_MISSING_CAPABILITY) {', 'if (profile == OPENCE_CONTENT_MISSING_CAPABILITY || profile == OPENCE_CONTENT_OK) {')
    needle = 'void menu_directory_refresh(menu_t *m) {'
    assert needle in s
    s = s.replace(needle, needle + '\n    if (menu_mp_crossplay_on(m)) return; /* Direct POC never queries the DCE directory. */')
    p.write_text(s)
    p = R / 'src/net/copyleft/opence_lobby.h'
    s = p.read_text().replace('probe_valid, probe_taken, probe_ready, probe_reserved;', 'probe_valid, probe_taken, probe_ready, finished;')
    p.write_text(s)
    p = R / 'src/net/copyleft/opence_lobby.c'
    s = p.read_text()
    s = s.replace('    if (l->failure) return;', '    if (l->failure || l->finished) return;', 1)
    old = '    if (l->probe_taken && e->kind==OPENCE_EVENT_PACKET &&\n        (e->packet_kind==21 || e->packet_kind==22 || e->packet_kind==23 ||\n         e->packet_kind==30 || e->packet_kind==31)) l->failure=OPENCE_LOBBY_DATA;'
    new = '    if (l->probe_taken && e->kind==OPENCE_EVENT_PACKET) {\n        if (e->packet_kind==21 || e->packet_kind==22) l->failure=OPENCE_LOBBY_DATA;\n        /* network_messages.h: GAME_OVER, SWITCH_TO_PREGAME, EXIT_POSTGAME.\n         * A new roster/map requires a new session; do not keep stale objects. */\n        if (e->packet_kind==23 || e->packet_kind==30 || e->packet_kind==31) {\n            l->finished=1; return;\n        }\n    }'
    assert old in s
    s = s.replace(old, new)
    p.write_text(s)
    p = R / 'src/level.c'
    s = p.read_text()
    s = s.replace('} mp_native_t;', '} mp_native_t;\n_Static_assert(sizeof(mp_native_t)<=96u*1024u,"native POC match-state ceiling");', 1)
    needle = '        opence_lobby_t *l=mp_run->native->lobby;'
    assert needle in s
    s = s.replace(needle, needle + '\n        if (l->finished) {\n            mp_run->match.game.over=1; mp_leave=1;\n            return; /* Host-ended match follows normal release, not CONNECTION LOST. */\n        }', 1)
    p.write_text(s)
    p = R / 'tests/opence_level_tick_test.c'
    s = p.read_text().replace('printf("ACTUAL_ORDER %s\\n",order);', '')
    p.write_text(s)
    rels = ['src/level.c', 'src/gameplay.c', 'src/gameplay.h', 'src/weapon.c', 'src/weapon.h', 'src/net/copyleft/opence_lobby.c', 'src/net/copyleft/opence_lobby.h', 'src/menu.c', 'src/menu.h', 'src/net/menu_net.c']
    TOKEN = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', re.S)

    def safe_boundaries(lines):
        s = ''.join(lines)
        offsets = [0]
        for l in lines:
            offsets.append(offsets[-1] + len(l))
        forbidden = set()
        for m in TOKEN.finditer(s):
            if m.group().startswith('//'):
                continue
            for n in range(bisect.bisect_right(offsets, m.start()), bisect.bisect_left(offsets, m.end())):
                forbidden.add(n)
        for i, l in enumerate(lines):
            if l.rstrip('\r\n').endswith('\\'):
                forbidden.add(i + 1)
        return set(range(len(lines) + 1)) - forbidden

    def balanced(lines):
        depth = 0
        s = TOKEN.sub(lambda m: '\n' * m.group().count('\n'), ''.join(lines))
        for l in s.splitlines():
            m = re.match(r'\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b', l)
            if not m:
                continue
            t = m.group(1)
            if t in ('if', 'ifdef', 'ifndef'):
                depth += 1
            elif t == 'endif':
                depth -= 1
                if depth < 0:
                    return False
            elif depth <= 0:
                return False
        return depth == 0
    for rel in rels:
        old = subprocess.check_output(['git', 'show', 'HEAD:' + rel], cwd=root).decode().splitlines(True)
        new = (root / rel).read_text().splitlines(True)
        sm = difflib.SequenceMatcher(None, old, new, autojunk=False)
        sa, sb = (safe_boundaries(old), safe_boundaries(new))
        bounds = []
        diffs = []
        for tag, a, b, c, d in sm.get_opcodes():
            if tag == 'equal':
                for off in range(b - a + 1):
                    if a + off in sa and c + off in sb:
                        bounds.append((a + off, c + off))
            else:
                diffs.append((a, b, c, d))
        bounds = sorted(set(bounds + [(0, 0), (len(old), len(new))]))
        chunks = []
        for a, b, c, d in diffs:
            left = bisect.bisect_right(bounds, (a, c)) - 1
            right = bisect.bisect_left(bounds, (b, d))
            while not (balanced(old[bounds[left][0]:bounds[right][0]]) and balanced(new[bounds[left][1]:bounds[right][1]])):
                if left == 0 and right == len(bounds) - 1:
                    raise RuntimeError('unbalanced ' + rel)
                left = max(0, left - 1)
                right = min(len(bounds) - 1, right + 1)
            lo, hi = (bounds[left], bounds[right])
            if chunks and (lo[0] <= chunks[-1][1][0] or lo[1] <= chunks[-1][1][1]):
                chunks[-1] = (chunks[-1][0], max(hi, chunks[-1][1]))
            else:
                chunks.append((lo, hi))
        if any(not (balanced(old[a:b]) and balanced(new[c:d])) for (a, c), (b, d) in chunks):
            chunks = [((0, 0), (len(old), len(new)))]
        out = []
        at = 0
        for (a, c), (b, d) in chunks:
            assert balanced(old[a:b]) and balanced(new[c:d]), rel
            out += old[at:a]
            out.append('#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */\n')
            out += new[c:d]
            out.append('#else /* POC-ONLY BASELINE */\n')
            out += old[a:b]
            out.append('#endif /* POC-ONLY END */\n')
            at = b
        out += old[at:]
        result = ''.join(out)
        for enable, want in [(0, ''.join(old)), (1, ''.join(new))]:
            got = []
            state = None
            for l in result.splitlines(True):
                if l.endswith('/* POC-ONLY BEGIN */\n'):
                    assert state is None
                    state = True
                    continue
                if l == '#else /* POC-ONLY BASELINE */\n':
                    assert state is True
                    state = False
                    continue
                if l == '#endif /* POC-ONLY END */\n':
                    assert state is False
                    state = None
                    continue
                if state is None or state == bool(enable):
                    got.append(l)
            assert ''.join(got) == want, (rel, enable)
        (root / rel).write_text(result)
        print(rel, 'guarded chunks', len(chunks), 'extra lines', len(out) - len(new))
    p = R / 'docs/plans/FEATURE_GAPS.md'
    row = '| F-PVP-CHUPATHINGY | Optional Chupathingy native POC | PARTLY 2026-11-06. Recovered native movement, weapons, authority, reports and prediction onto Build 14 behind MP_CHUPATHINGY=1 plus session CROSSPLAY. Default 0; DCE v7 retained. Direct two-player Xbox Blood Gulch on-foot Slayer only; no map weapons/vehicles. Runtime match state allocated only for native play, capped at 96 KiB; actual target text/heap and hardware performance UNMEASURED, not accepted. Before LOADED require 2 MiB free main RAM and 448 KiB VRAM. No private assets, release/version credit or merge. Host/synthetic tests do not prove a rendered crossplay match. See docs/archive/multiplayer/CHUPATHINGY_SPIKE.md. | src/net/copyleft/opence_*, src/level.c, src/menu.*, mk/mp.mk | POC branch | real-host/game/hardware gates open |'
    p.write_text(p.read_text() + '\n' + row + '\n')
    p = R / 'docs/multiplayer/INDEX.md'
    p.write_text(p.read_text() + '\n| F-PVP-CHUPATHINGY | Optional native Chupathingy POC | Gated native runtime recovery and direct join; live gameplay and target qualification pending | PARTLY | 2026-11-06 | [POC](../archive/multiplayer/CHUPATHINGY_SPIKE.md) |\n')

def extract(root: Path, ref: str, dest: Path) -> None:
    data = subprocess.check_output(['git', 'archive', '--format=tar', ref, 'src', 'tests', 'mk'], cwd=root)
    with tarfile.open(fileobj=io.BytesIO(data)) as archive:
        archive.extractall(dest, filter='data')

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--apply', action='store_true', required=True)
    parser.add_argument('--expected-head', required=True)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    head = subprocess.check_output(['git','rev-parse','HEAD'],cwd=root,text=True).strip()
    if head != args.expected_head or (root / RECEIPT).exists():
        parser.error('unexpected HEAD or recovery already applied; inspect rather than overwrite')
    subprocess.run(['git','diff','--quiet','HEAD'],cwd=root,check=True)
    subprocess.run(['git','merge-base','--is-ancestor',BUILD14,'HEAD'],cwd=root,check=True)
    with tempfile.TemporaryDirectory(prefix='chupa-recovery-') as td:
        before, after = Path(td) / 'before', Path(td) / 'after'
        extract(root, BASE, before)
        extract(root, CHECKPOINT, after)
        recover(root, before, after)
    paths = set(PATHS) | {'src/menu.c','src/menu.h','src/net/menu_net.c','src/net/copyleft/opence_content.h','tests/test_gameplay_native_tick.py','docs/plans/FEATURE_GAPS.md','docs/multiplayer/INDEX.md'}
    receipt = {'input_head':head,'build14':BUILD14,'recovered_checkpoint':CHECKPOINT,'gameplay_accepted':False,'target_qualified':False,'files':{name:hashlib.sha256((root/name).read_bytes()).hexdigest() for name in sorted(paths)}}
    (root / RECEIPT).write_text(json.dumps(receipt,indent=2)+'\n',encoding='utf-8')
    print('Native runtime recovery written; run tests before committing.')
    return 0

if __name__ == '__main__':
    raise SystemExit(main())
