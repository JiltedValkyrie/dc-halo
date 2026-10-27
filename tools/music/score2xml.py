#!/usr/bin/env python3
r"""score2xml.py - convert a small text music format (.score) to MusicXML + MIDI and validate it.

CLI:
    python tools/music/score2xml.py INPUT.score [INPUT2.score ...] --out-dir DIR [--check]

Writes DIR/<stem>.musicxml and DIR/<stem>.mid per input (unless --check), prints a report,
exits 1 if any ERROR (warnings do not fail).  --out-dir inside the dc-halo repo is refused,
except under docs/music/ (the bonus sheet music folder, docs/music/sheets).
Files with ERRORs write no output.

FORMAT SPEC (.score, UTF-8 text)
--------------------------------
- `#` starts a comment (to end of line) when it is at line start or preceded by whitespace
  (so F#4, key=F# major and chord F#m are safe). Blank lines ignored.
- Header lines: `title: ...`, `subtitle: ...`, `composer: ...`, `arranger: ...`, `rights: ...`.
  `rights` is the copyright line: MusicXML identification/rights (notation programs show it as
  the page footer) and the MIDI copyright meta event (first event of track 0).
- Part line: `part <id> "<Full name>" "<Abbr>" clef=<treble|bass|alto|tenor|treble8|bass8|perc>
  program=<1-128 GM> [low=<pitch>] [high=<pitch>] [vol=<0-127>] [pan=<-64..63>] [harm] [perc]`.
  Order of parts = score order. `perc` = unpitched percussion part (MIDI channel 10).
  `harm` = check notes against chord symbols (see checks).
  Optional for notation programs (MuseScore picks real instruments, e.g. Muse Sounds, from these):
  `match=<name>` (quote it if it has spaces) is written as the MusicXML part-name that the program
  matches, and the full name is then shown through part-name-display; `sound=<id>` is the MusicXML
  instrument-sound (e.g. strings.violin, voice.tenor); `ensemble` marks a section (MusicXML
  <ensemble/>). MuseScore 4.7 maps "Violins", "Violas", "Violoncellos", "Contrabasses", "Horn in F",
  "Trombones", "Tuba", "Timpani", "Tenor", "Bass", "Contralto", "Women", "Piano", "Tenor Saxophone"
  correctly, but "Violins I" becomes a solo violin and "Cellos" a solo cello. Drums get their
  instrument-sound from DRUM_SOUND.
  Pitches in the .score are ALWAYS the sounding pitch. treble8 = G clef line 2 with
  clef-octave-change -1; bass8 = F clef line 4 with clef-octave-change -1 (contrabass). With
  treble8/bass8 the MusicXML pitch stays the sounding pitch; only the clef carries the octave
  change.
- Global bar directive: `at <bar>: [time=<n>/<d>] [tempo=<bpm>@<beat>] [key=<tonic> <mode>]
  [mark=<text_with_underscores>]`. beat is `q`, `q.`, `h`, `e`. Applies to all parts from that
  bar. Bar 1 must set time, tempo and key. Modes: major, minor, dorian, phrygian, lydian,
  mixolydian, aeolian, locrian. Key fifths = major fifths of tonic (C0 G1 D2 A3 E4 B5 F#6 C#7
  F-1 Bb-2 Eb-3 Ab-4 Db-5 Gb-6 Cb-7) + mode offset (major 0, mixolydian -1, dorian -2,
  minor/aeolian -3, phrygian -4, locrian -5, lydian +1). E dorian = 2.
- Chords line: `chords <startbar>: <bar> | <bar> | ...` each bar holds 1+ symbols splitting the
  bar evenly (2 symbols = each half), `-` = previous chord continues, `NC` = no chord. Several
  chords lines allowed. Symbol = root `[A-G](#|b)?` + quality + optional `/bass`. Qualities and
  pitch-class sets: `` {0,4,7}, `m` {0,3,7}, `5` {0,7}, `sus2` {0,2,7}, `sus4` {0,5,7},
  `6` {0,4,7,9}, `m6` {0,3,7,9}, `7` {0,4,7,10}, `m7` {0,3,7,10}, `maj7` {0,4,7,11},
  `add9` {0,2,4,7}, `madd9` {0,2,3,7}, `dim` {0,3,6}, `aug` {0,4,8}, `mmaj7` {0,3,7,11},
  `9` {0,2,4,7,10}, `m9` {0,2,3,7,10}, `maj9` {0,2,4,7,11}, `7sus4` {0,5,7,10},
  `m11` {0,2,3,5,7,10}, `madd11` {0,3,5,7}, `maj7#11` {0,4,6,7,11}. Slash bass adds that
  pitch class.
- Macro: `def <name>: <tokens>` (may span one line). Use: `$name` or `$name*N` (N copies).
- Music line: `<partid>: <tokens>`. Lines for the same part append in order.
- Tokens are whitespace separated:
  - `|` bar line. Every bar must sum exactly to the time signature. A trailing `|` at stream
    end is optional.
  - `R` whole-bar rest (alone in its bar; length = current bar length).
  - Note: `<Step><acc><oct>[:<dur>][~][+art...][=lyric]`. Step A-G; acc one of ``, `#`, `b`,
    `##`, `bb`, `n` (n = natural, forces a natural sign); oct -1..9 (scientific: C4 = middle
    C = MIDI 60). If `:<dur>` is omitted, reuse the previous duration of that part.
  - Chord: `[E3,B3,E4]:w` (commas, no spaces) with the same suffixes.
  - Rest: `r:<dur>` (or `r` reusing previous duration).
  - Percussion notes (only in `perc` parts): a drum name instead of a pitch, same suffixes,
    chords allowed (`[taiko,ltom]:q`). Table name -> GM key: kick 36, bassdrum 35, taiko 35,
    gran 35, ltom 41, mtom 45, htom 48, snare 38, rim 37, side 37, clap 39, conga_lo 64,
    conga_hi 63, bongo_lo 61, bongo_hi 60, timbale 65, crash 49, susp 55, ride 51, hat 42,
    tri 81, shaker 70, gong 52, metal 53, anvil 56. Each has a fixed display step/octave on
    the percussion staff (table DRUMS below).
  - Duration `<base><dots><3>`: base w=96 h=48 q=24 e=12 s=6 t=3 divisions (24 per quarter).
    `.` x1.5, `..` x1.75. Suffix `3` = triplet x2/3 (e3=8, q3=16, s3=4, h3=32); dots with 3 =
    ERROR.
  - `~` tie to the next note/chord of the same part (pitches must match, may cross bar lines).
  - Articulations `+acc` (accent), `+stacc`, `+ten`, `+marc`, `+trem` (single-note tremolo,
    3 strokes), `+ferm` (fermata), `+harm` (natural harmonic, small circle).
  - Lyric `=text` (underscores become spaces). Syllabic: text ending in `-` = begin (or middle
    if previous lyric ended in `-`); a lyric after one ending in `-` = end (or middle). Strip
    the `-` from the shown text.
  - Dynamics token (applies at the next note): `!ppp !pp !p !mp !mf !f !ff !fff !sfz !fp`.
    Hairpins: `!cresc` / `!dim` start a wedge at the next note, `!end` stops it at the next
    note.
  - Words: `@text_with_underscores` = text direction above the next note (e.g. `@arco`,
    `@hum_(mm)`).
  - Group repeat: tokens `(` ... `)*N` repeat the enclosed tokens N times (may contain `|`,
    macros, nested groups).

CHECKS (report lines: `ERROR <file>:<part>:bar <n>: ...` / `WARN ...`)
- ERROR: bar duration mismatch, unknown token, bad pitch/drum, tie to a different pitch or tie
  with no following note, dotted triplet, parts with different bar counts, missing bar-1
  time/tempo/key, `R` not alone.
- WARN: note outside the part's low/high range; in `harm` parts, a note that STARTS on a beat
  (multiple of 24 divisions in x/4 and x/2; 36 in 6/8, 9/8, 12/8) whose pitch class is not in
  the active chord set (skipped when chord is NC or no chord given).
- Report summary: per part note count and range used; total bars; total seconds; start time
  (m:ss.s) of every bar that has a `mark`.

IMPLEMENTATION NOTES / DECISIONS (where the spec leaves room)
- Beat for the harm check: x/4, x/2 -> 24; 6/8, 9/8, 12/8 -> 36; other x/8 -> 12; x/16 -> 6.
- A dynamic (or a new wedge) arriving while a wedge is open also stops that wedge at that note
  (an explicit `!end` is then not needed).
- A wedge still open at the end of a part is closed after the last note, with a WARN.
- sfz = 120 for that note only; fp = 92 then 50 for following notes. Wedge MIDI velocity is
  interpolated per note index from the level at the wedge start to the next dynamic mark in
  the part (or +-16 if none), reaching it at the note that ends the wedge.
- Tuplet bracket closes when the summed (actual) duration of the run of consecutive triplet
  events reaches a multiple of 2 x the largest base; a run cut short by a non-triplet event or
  the bar end is closed there with a WARN.
- Accidental rule: per measure, per (step, octave) memory, initial = key signature. A note
  that is the tied continuation of the previous note shows no accidental.
- Dynamics, words and wedges attach to the next NOTE/CHORD (not a rest).
- Pitched parts beyond 15 get shared MIDI channels (wrap) with a WARN.
- MIDI also gets a key-signature meta on track 0. Articulations do not change MIDI.
"""
import argparse
import bisect
import os
import re
import shlex
import struct
import sys
import xml.etree.ElementTree as ET

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))   # tools/music/ -> the repo root

LETTER_SEMI = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
ACC_ALTER = {'': 0, '#': 1, 'b': -1, '##': 2, 'bb': -2, 'n': 0}
PITCH_RE = re.compile(r'^([A-G])(##|bb|#|b|n)?(-?\d)$')
BASE_UNITS = {'w': 96, 'h': 48, 'q': 24, 'e': 12, 's': 6, 't': 3}
TYPE_NAME = {'w': 'whole', 'h': 'half', 'q': 'quarter', 'e': 'eighth', 's': '16th', 't': '32nd'}
DUR_RE = re.compile(r'^([whqest])(\.{0,2})(3?)$')
NOTE_RE = re.compile(r'^(?P<body>\[[^\]]*\]|[^:~+=]+)(?::(?P<dur>[^~+=]+))?(?P<tie>~)?'
                     r'(?P<arts>(?:\+[a-z]+)*)(?:=(?P<lyric>.*))?$')
COMMENT_RE = re.compile(r'(^|\s)#.*$')
ARTS = {'acc', 'stacc', 'ten', 'marc', 'trem', 'ferm', 'harm'}
DYNS = {'ppp', 'pp', 'p', 'mp', 'mf', 'f', 'ff', 'fff', 'sfz', 'fp'}
DYN_VEL = {'ppp': 24, 'pp': 36, 'p': 50, 'mp': 64, 'mf': 78, 'f': 92, 'ff': 106, 'fff': 120}
FIFTHS_LETTER = {'F': -1, 'C': 0, 'G': 1, 'D': 2, 'A': 3, 'E': 4, 'B': 5}
MODE_OFF = {'major': 0, 'mixolydian': -1, 'dorian': -2, 'minor': -3, 'aeolian': -3,
            'phrygian': -4, 'locrian': -5, 'lydian': 1}
BEAT_UNITS = {'q': 24, 'q.': 36, 'h': 48, 'e': 12}
# name -> (GM key, display step, display octave); display positions are all distinct
DRUMS = {
    'gran': (35, 'C', 4), 'taiko': (35, 'D', 4), 'bassdrum': (35, 'E', 4), 'kick': (36, 'F', 4),
    'ltom': (41, 'G', 4), 'mtom': (45, 'A', 4), 'htom': (48, 'B', 4), 'snare': (38, 'C', 5),
    'rim': (37, 'D', 5), 'side': (37, 'E', 5), 'clap': (39, 'F', 5), 'conga_lo': (64, 'G', 3),
    'conga_hi': (63, 'A', 3), 'bongo_lo': (61, 'B', 3), 'bongo_hi': (60, 'F', 3),
    'timbale': (65, 'E', 3), 'ride': (51, 'G', 5), 'hat': (42, 'A', 5), 'crash': (49, 'B', 5),
    'susp': (55, 'C', 6), 'gong': (52, 'D', 6), 'metal': (53, 'E', 6), 'anvil': (56, 'F', 6),
    'tri': (81, 'G', 6), 'shaker': (70, 'A', 6),
}
# MusicXML instrument-sound ids for the drums (notation programs use them to pick a real instrument)
DRUM_SOUND = {
    'gran': 'drum.bass-drum', 'bassdrum': 'drum.bass-drum', 'kick': 'drum.bass-drum', 'taiko': 'drum.taiko',
    'ltom': 'drum.tom-tom', 'mtom': 'drum.tom-tom', 'htom': 'drum.tom-tom', 'snare': 'drum.snare-drum',
    'rim': 'drum.snare-drum', 'side': 'drum.snare-drum', 'conga_lo': 'drum.conga', 'conga_hi': 'drum.conga',
    'bongo_lo': 'drum.bongo', 'bongo_hi': 'drum.bongo', 'timbale': 'drum.timbale', 'crash': 'metal.cymbal.crash',
    'susp': 'metal.cymbal.suspended', 'ride': 'metal.cymbal.ride', 'hat': 'metal.hi-hat', 'tri': 'metal.triangle',
    'gong': 'metal.gong',
}
CHORD_Q = {
    '': (0, 4, 7), 'm': (0, 3, 7), '5': (0, 7), 'sus2': (0, 2, 7), 'sus4': (0, 5, 7),
    '6': (0, 4, 7, 9), 'm6': (0, 3, 7, 9), '7': (0, 4, 7, 10), 'm7': (0, 3, 7, 10),
    'maj7': (0, 4, 7, 11), 'add9': (0, 2, 4, 7), 'madd9': (0, 2, 3, 7), 'dim': (0, 3, 6),
    'aug': (0, 4, 8), 'mmaj7': (0, 3, 7, 11), '9': (0, 2, 4, 7, 10), 'm9': (0, 2, 3, 7, 10),
    'maj9': (0, 2, 4, 7, 11), '7sus4': (0, 5, 7, 10), 'm11': (0, 2, 3, 5, 7, 10),
    'madd11': (0, 3, 5, 7), 'maj7#11': (0, 4, 6, 7, 11),
}
CHORD_KIND = {
    '': 'major', 'm': 'minor', '5': 'power', 'sus2': 'suspended-second', 'sus4': 'suspended-fourth',
    '6': 'major-sixth', 'm6': 'minor-sixth', '7': 'dominant', 'm7': 'minor-seventh',
    'maj7': 'major-seventh', 'dim': 'diminished', 'aug': 'augmented', 'mmaj7': 'major-minor',
    '9': 'dominant-ninth', 'm9': 'minor-ninth', 'maj9': 'major-ninth',
}
CLEFS = {'treble': ('G', 2, None), 'bass': ('F', 4, None), 'alto': ('C', 3, None),
         'tenor': ('C', 4, None), 'treble8': ('G', 2, -1), 'bass8': ('F', 4, -1),
         'perc': ('percussion', None, None)}
SHARP_ORDER = 'FCGDAEB'
FLAT_ORDER = 'BEADGCF'


class Ev:
    def __init__(self, kind):
        self.kind = kind          # note | rest | bar_rest
        self.pitches = []
        self.dur = 0
        self.baseu = 0
        self.basec = 'q'
        self.dots = 0
        self.trip = False
        self.tie_out = False
        self.tie_in = False
        self.arts = []
        self.lyric = None         # (text, syllabic)
        self.dyn = None
        self.wedge = None         # 'cresc' | 'dim' start here
        self.wedge_stop = False
        self.words = []
        self.bar = 0
        self.off = 0
        self.tup_start = False
        self.tup_stop = False


class Part:
    def __init__(self):
        self.id = ''
        self.name = ''
        self.abbr = ''
        self.clef = 'treble'
        self.program = 1
        self.low = None
        self.high = None
        self.vol = 100
        self.pan = 0
        self.harm = False
        self.perc = False
        self.bars = []
        self.tokens = []
        self.channel = 0
        self.wedge_open_end = False
        self.drum_ids = {}
        self.match = ''       # MusicXML part-name for notation programs to match (e.g. "Violins"); `name` is then shown
        self.sound = ''       # MusicXML instrument-sound id (e.g. strings.violin)
        self.ensemble = False # a section, not a soloist (MusicXML <ensemble/>)


class Score:
    def __init__(self, path):
        self.path = path
        self.file = os.path.basename(path)
        self.title = self.subtitle = self.composer = self.arranger = self.rights = ''
        self.parts = []
        self.at = {}
        self.chord_lines = []     # (startbar, text, lineno)
        self.msgs = []
        self.nerr = 0
        self.chords = []          # (abs_units, sym or None, bar, off, text)
        self.chord_pos = []
        self.nbars = 0
        self.tm = TimeMap(self)

    def err(self, part, bar, msg):
        self.nerr += 1
        self.msgs.append("ERROR %s:%s:%s: %s" % (self.file, part or '-', ('bar %d' % bar) if bar else 'file', msg))

    def warn(self, part, bar, msg):
        self.msgs.append("WARN %s:%s:%s: %s" % (self.file, part or '-', ('bar %d' % bar) if bar else 'file', msg))


def fq(units):
    return ('%.3f' % (units / 24.0)).rstrip('0').rstrip('.')


def parse_pitch(s):
    m = PITCH_RE.match(s)
    if not m:
        return None
    step, acc, octv = m.group(1), m.group(2) or '', int(m.group(3))
    alter = ACC_ALTER[acc]
    midi = (octv + 1) * 12 + LETTER_SEMI[step] + alter
    if not 0 <= midi <= 127:
        return None
    return dict(step=step, acc=acc, alter=alter, oct=octv, midi=midi,
                name='%s%s%d' % (step, acc if acc != 'n' else '', octv))


def parse_dur(s):
    m = DUR_RE.match(s)
    if not m:
        raise ValueError('bad duration %r' % s)
    b, dots, trip = m.group(1), len(m.group(2)), m.group(3) == '3'
    if dots and trip:
        raise ValueError('dotted triplet %r' % s)
    base = BASE_UNITS[b]
    num, den = {0: (1, 1), 1: (3, 2), 2: (7, 4)}[dots]
    if trip:
        num, den = 2, 3
    if (base * num) % den:
        raise ValueError('duration %r is not a whole number of divisions' % s)
    return dict(basec=b, dots=dots, trip=trip, units=base * num // den, baseu=base)


def parse_key(s):
    p = s.split()
    if len(p) != 2:
        raise ValueError('key needs "<tonic> <mode>"')
    m = re.match(r'^([A-G])(#|b)?$', p[0])
    if not m or p[1] not in MODE_OFF:
        raise ValueError('bad key %r' % s)
    f = FIFTHS_LETTER[m.group(1)] + (7 if m.group(2) == '#' else -7 if m.group(2) == 'b' else 0) + MODE_OFF[p[1]]
    if not -7 <= f <= 7:
        raise ValueError('key %r has %d fifths (out of -7..7)' % (s, f))
    return (p[0], p[1], f)


def key_alters(fifths):
    d = {c: 0 for c in 'ABCDEFG'}
    if fifths > 0:
        for c in SHARP_ORDER[:fifths]:
            d[c] = 1
    elif fifths < 0:
        for c in FLAT_ORDER[:-fifths]:
            d[c] = -1
    return d


def parse_chord_symbol(s):
    m = re.match(r'^([A-G])(#|b)?(.*?)(?:/([A-G](?:#|b)?))?$', s)
    if not m or m.group(3) not in CHORD_Q:
        return None
    rs, ra = m.group(1), m.group(2) or ''
    ralt = 1 if ra == '#' else -1 if ra == 'b' else 0
    rpc = (LETTER_SEMI[rs] + ralt) % 12
    q = m.group(3)
    pcs = set((rpc + i) % 12 for i in CHORD_Q[q])
    bass = None
    if m.group(4):
        bm = re.match(r'^([A-G])(#|b)?$', m.group(4))
        ba = 1 if bm.group(2) == '#' else -1 if bm.group(2) == 'b' else 0
        pcs.add((LETTER_SEMI[bm.group(1)] + ba) % 12)
        bass = (bm.group(1), ba)
    return dict(text=s, root=(rs, ralt), q=q, bass=bass, pcs=pcs)


# ------------------------------------------------------------------ time map
class TimeMap:
    def __init__(self, sc):
        self.sc = sc
        self.cache = {}

    def eff(self, b):
        if b in self.cache:
            return self.cache[b]
        e = dict(time=(4, 4), key=('C', 'major', 0), tempo=(120.0, 'q'))
        for bar in sorted(self.sc.at):
            if bar > b:
                break
            for k in ('time', 'key', 'tempo'):
                if k in self.sc.at[bar]:
                    e[k] = self.sc.at[bar][k]
        e['barlen'] = e['time'][0] * 96 // e['time'][1]
        bpm, beat = e['tempo']
        e['qbpm'] = bpm * BEAT_UNITS[beat] / 24.0
        self.cache[b] = e
        return e

    def barlen(self, b):
        return self.eff(b)['barlen']


# ------------------------------------------------------------------ parsing
def split_tokens(line):
    out = []
    for t in line.split():
        while t.startswith('(') and len(t) > 1:
            out.append('(')
            t = t[1:]
        m = re.match(r'^(.+?)(\)\*\d+)$', t)
        if m and not t.startswith(')'):
            out.append(m.group(1))
            out.append(m.group(2))
        else:
            out.append(t)
    return out


def expand(sc, pid, tokens, macros, depth=0):
    if depth > 20:
        sc.err(pid, 0, 'macro recursion too deep')
        return []
    cur = []
    stack = []
    for t in tokens:
        if t == '(':
            stack.append(cur)
            cur = []
            continue
        m = re.match(r'^\)\*(\d+)$', t)
        if m:
            if not stack:
                sc.err(pid, 0, 'unmatched ")*N" group end')
                continue
            grp = cur
            cur = stack.pop()
            cur.extend(grp * int(m.group(1)))
            continue
        m = re.match(r'^\$(\w+)(?:\*(\d+))?$', t)
        if m:
            if m.group(1) not in macros:
                sc.err(pid, 0, 'unknown macro $%s' % m.group(1))
                continue
            sub_ = expand(sc, pid, macros[m.group(1)], macros, depth + 1)
            cur.extend(sub_ * (int(m.group(2)) if m.group(2) else 1))
            continue
        cur.append(t)
    if stack:
        sc.err(pid, 0, 'unclosed "(" group')
        while stack:
            g = cur
            cur = stack.pop()
            cur.extend(g)
    return cur


def parse_stream(sc, part, tokens, tm):
    bars = []
    cur = []
    has_r = False
    prev = None
    pend = dict(dyn=None, wedge=None, stop=False, words=[])
    wedge_open = False
    lyric_dash = False

    def bar_no():
        return len(bars) + 1

    def close_bar():
        nonlocal cur, has_r
        b = bar_no()
        bl = tm.barlen(b)
        found = 0
        for e in cur:
            if e.kind == 'bar_rest':
                e.dur = bl
            found += e.dur
        if found != bl:
            sc.err(part.id, b, 'bar duration mismatch: expected %s, found %s (quarters)' % (fq(bl), fq(found)))
        off = 0
        for e in cur:
            e.bar = b
            e.off = off
            off += e.dur
        bars.append(cur)
        cur = []
        has_r = False

    for t in tokens:
        b = bar_no()
        if t == '|':
            close_bar()
            continue
        if t == 'R':
            if cur:
                sc.err(part.id, b, '"R" not alone in its bar')
            cur.append(Ev('bar_rest'))
            has_r = True
            continue
        if t.startswith('!'):
            w = t[1:]
            if w in DYNS:
                pend['dyn'] = w
            elif w in ('cresc', 'dim'):
                pend['wedge'] = w
            elif w == 'end':
                pend['stop'] = True
            else:
                sc.err(part.id, b, 'unknown token %r' % t)
            continue
        if t.startswith('@'):
            pend['words'].append(t[1:].replace('_', ' '))
            continue
        m = NOTE_RE.match(t)
        if not m:
            sc.err(part.id, b, 'unknown token %r' % t)
            continue
        if has_r:
            sc.err(part.id, b, '"R" not alone in its bar (token %r follows)' % t)
        body = m.group('body')
        arts = re.findall(r'\+([a-z]+)', m.group('arts') or '')
        bad = [a for a in arts if a not in ARTS]
        if bad:
            sc.err(part.id, b, 'unknown articulation +%s in %r' % (bad[0], t))
            continue
        try:
            if m.group('dur') is not None:
                prev = parse_dur(m.group('dur'))
            elif prev is None:
                raise ValueError('no previous duration to reuse in %r' % t)
            d = prev
        except ValueError as ex:
            sc.err(part.id, b, str(ex))
            continue
        if body == 'r':
            e = Ev('rest')
            if m.group('tie'):
                sc.err(part.id, b, 'tie on a rest (%r)' % t)
        else:
            e = Ev('note')
            names = body[1:-1].split(',') if body.startswith('[') else [body]
            ok = True
            for n in names:
                if part.perc:
                    if n not in DRUMS:
                        sc.err(part.id, b, 'bad drum %r in %r' % (n, t))
                        ok = False
                        continue
                    k, ds, do = DRUMS[n]
                    e.pitches.append(dict(name=n, midi=k, dstep=ds, doct=do))
                else:
                    p = parse_pitch(n)
                    if not p:
                        sc.err(part.id, b, 'bad pitch %r in %r' % (n, t))
                        ok = False
                        continue
                    e.pitches.append(p)
            if not ok or not e.pitches:
                continue
        e.dur, e.baseu, e.basec, e.dots, e.trip = d['units'], d['baseu'], d['basec'], d['dots'], d['trip']
        e.tie_out = bool(m.group('tie')) and e.kind == 'note'
        if e.kind == 'note':
            e.arts = arts
            stop = False
            if wedge_open and (pend['stop'] or pend['dyn'] or pend['wedge']):
                stop = True
                wedge_open = False
            elif pend['stop'] and not wedge_open:
                sc.warn(part.id, b, '!end with no open wedge')
            e.wedge_stop = stop
            e.dyn = pend['dyn']
            if pend['wedge']:
                e.wedge = pend['wedge']
                wedge_open = True
            e.words = pend['words']
            pend = dict(dyn=None, wedge=None, stop=False, words=[])
            lt = m.group('lyric')
            if lt:
                raw = lt.replace('_', ' ')
                if raw.endswith('-'):
                    e.lyric = (raw[:-1], 'middle' if lyric_dash else 'begin')
                    lyric_dash = True
                else:
                    e.lyric = (raw, 'end' if lyric_dash else 'single')
                    lyric_dash = False
        cur.append(e)
    if cur:
        close_bar()
    if pend['dyn'] or pend['wedge'] or pend['words']:
        sc.warn(part.id, len(bars), 'dynamic/wedge/words at end of part with no following note')
    if wedge_open:
        sc.warn(part.id, len(bars), 'wedge never stopped; closed after the last note')
        part.wedge_open_end = True
    part.bars = bars


def resolve_ties(sc, part):
    flat = [e for bar in part.bars for e in bar]
    for i, e in enumerate(flat):
        if not e.tie_out:
            continue
        nxt = flat[i + 1] if i + 1 < len(flat) else None
        if nxt is None or nxt.kind != 'note':
            sc.err(part.id, e.bar, 'tie with no following note')
            continue
        a = sorted(p['midi'] if not part.perc else p['name'] for p in e.pitches)
        b = sorted(p['midi'] if not part.perc else p['name'] for p in nxt.pitches)
        if a != b:
            sc.err(part.id, e.bar, 'tie to a different pitch (next note in bar %d)' % nxt.bar)
            continue
        nxt.tie_in = True


def assign_tuplets(sc, part):
    for bar in part.bars:
        run = []
        for e in bar + [None]:
            if e is not None and e.trip:
                run.append(e)
                s = sum(x.dur for x in run)
                mb = max(x.baseu for x in run)
                if s % (2 * mb) == 0:
                    run[0].tup_start = True
                    run[-1].tup_stop = True
                    run = []
            elif run:
                sc.warn(part.id, run[0].bar, 'incomplete triplet group, bracket closed early')
                run[0].tup_start = True
                run[-1].tup_stop = True
                run = []


def parse_at(sc, rest, bar):
    items = []
    for tok in rest.split():
        if re.match(r'^\w+=', tok):
            k, v = tok.split('=', 1)
            items.append([k, v])
        elif items:
            items[-1][1] += ' ' + tok
        else:
            sc.err(None, bar, 'bad "at" directive text %r' % tok)
    d = sc.at.setdefault(bar, {})
    for k, v in items:
        try:
            if k == 'time':
                m = re.match(r'^(\d+)/(\d+)$', v)
                if not m or int(m.group(2)) not in (1, 2, 4, 8, 16, 32) or int(m.group(1)) < 1:
                    raise ValueError('bad time signature %r' % v)
                d['time'] = (int(m.group(1)), int(m.group(2)))
            elif k == 'tempo':
                m = re.match(r'^(\d+(?:\.\d+)?)(?:@(q\.|q|h|e))?$', v)
                if not m:
                    raise ValueError('bad tempo %r (want <bpm>@<q|q.|h|e>)' % v)
                d['tempo'] = (float(m.group(1)), m.group(2) or 'q')
            elif k == 'key':
                d['key'] = parse_key(v)
            elif k == 'mark':
                d['mark'] = v.replace('_', ' ')
            else:
                raise ValueError('unknown "at" key %r' % k)
        except ValueError as ex:
            sc.err(None, bar, str(ex))


def parse_part_line(sc, line, ln):
    try:
        tk = shlex.split(line)
        p = Part()
        p.id, p.name, p.abbr = tk[1], tk[2], tk[3]
        flags = set()
        for o in tk[4:]:
            if '=' in o:
                k, v = o.split('=', 1)
                if k == 'clef':
                    if v not in CLEFS:
                        raise ValueError('bad clef %r' % v)
                    p.clef = v
                elif k == 'program':
                    p.program = int(v)
                    if not 1 <= p.program <= 128:
                        raise ValueError('program out of 1-128')
                elif k in ('low', 'high'):
                    pp = parse_pitch(v)
                    if not pp:
                        raise ValueError('bad %s pitch %r' % (k, v))
                    setattr(p, k, pp)
                elif k == 'vol':
                    p.vol = int(v)
                    if not 0 <= p.vol <= 127:
                        raise ValueError('vol out of 0-127')
                elif k == 'pan':
                    p.pan = int(v)
                    if not -64 <= p.pan <= 63:
                        raise ValueError('pan out of -64..63')
                elif k == 'match':
                    p.match = v
                elif k == 'sound':
                    p.sound = v
                else:
                    raise ValueError('unknown part option %r' % k)
            elif o in ('harm', 'perc', 'ensemble'):
                flags.add(o)
            else:
                raise ValueError('unknown part option %r' % o)
        p.harm = 'harm' in flags
        p.perc = 'perc' in flags
        p.ensemble = 'ensemble' in flags
        if p.perc:
            p.clef = 'perc'
        if any(q.id == p.id for q in sc.parts):
            raise ValueError('duplicate part id %r' % p.id)
        sc.parts.append(p)
    except (IndexError, ValueError) as ex:
        sc.err(None, 0, 'line %d: bad part line (%s)' % (ln, ex))


def parse_file(path):
    sc = Score(path)
    try:
        with open(path, encoding='utf-8-sig') as f:
            lines = f.read().splitlines()
    except OSError as ex:
        sc.err(None, 0, 'cannot read: %s' % ex)
        return sc
    macros_raw = {}
    music = []
    for ln, raw in enumerate(lines, 1):
        line = COMMENT_RE.sub('', raw).strip()
        if not line:
            continue
        m = re.match(r'^(title|subtitle|composer|arranger|rights):\s*(.*)$', line)
        if m:
            setattr(sc, m.group(1), m.group(2).strip())
            continue
        if re.match(r'^part\s', line):
            parse_part_line(sc, line, ln)
            continue
        m = re.match(r'^at\s+(\d+)\s*:(.*)$', line)
        if m:
            parse_at(sc, m.group(2), int(m.group(1)))
            continue
        m = re.match(r'^chords\s+(\d+)\s*:(.*)$', line)
        if m:
            sc.chord_lines.append((int(m.group(1)), m.group(2), ln))
            continue
        m = re.match(r'^def\s+(\w+)\s*:(.*)$', line)
        if m:
            macros_raw[m.group(1)] = split_tokens(m.group(2))
            continue
        m = re.match(r'^(\w+)\s*:(.*)$', line)
        if m:
            music.append((m.group(1), split_tokens(m.group(2)), ln))
            continue
        sc.err(None, 0, 'line %d: unknown line %r' % (ln, line))

    byid = {p.id: p for p in sc.parts}
    for pid, toks, ln in music:
        if pid not in byid:
            sc.err(None, 0, 'line %d: music line for undeclared part %r' % (ln, pid))
            continue
        byid[pid].tokens.extend(expand(sc, pid, toks, macros_raw))

    a1 = sc.at.get(1, {})
    for k in ('time', 'tempo', 'key'):
        if k not in a1:
            sc.err(None, 1, 'missing bar-1 %s (use "at 1: ...")' % k)
    tm = sc.tm
    for p in sc.parts:
        parse_stream(sc, p, p.tokens, tm)
        resolve_ties(sc, p)
        assign_tuplets(sc, p)
    counts = set(len(p.bars) for p in sc.parts)
    if len(counts) > 1:
        sc.err(None, 0, 'parts have different bar counts: ' +
               ', '.join('%s=%d' % (p.id, len(p.bars)) for p in sc.parts))
    sc.nbars = max(counts) if counts else 0
    if not sc.parts:
        sc.err(None, 0, 'no parts declared')
    for b in sc.at:
        if b > sc.nbars:
            sc.warn(None, b, '"at" directive beyond the last bar (%d)' % sc.nbars)
    build_chords(sc)
    checks(sc)
    return sc


def bar_starts(sc):
    d = {}
    t = 0
    for b in range(1, sc.nbars + 1):
        d[b] = t
        t += sc.tm.barlen(b)
    return d


def build_chords(sc):
    tm = sc.tm
    starts = {}
    for sb, text, ln in sc.chord_lines:
        for i, bartxt in enumerate(text.split('|')):
            starts[sb + i] = (bartxt.split(), ln)
    entries = []
    prev = False
    for b in sorted(starts):
        syms, ln = starts[b]
        if not syms:
            sc.err(None, b, 'empty chord bar (line %d)' % ln)
            continue
        bl = tm.barlen(b)
        if bl % len(syms):
            sc.err(None, b, 'cannot split bar of %s quarters into %d chords' % (fq(bl), len(syms)))
            continue
        seg = bl // len(syms)
        for i, s in enumerate(syms):
            if s == '-':
                if not prev:
                    sc.err(None, b, '"-" with no previous chord')
                continue
            prev = True
            if s == 'NC':
                entries.append((b, i * seg, None, 'NC'))
                continue
            cs = parse_chord_symbol(s)
            if not cs:
                sc.err(None, b, 'bad chord symbol %r' % s)
                continue
            entries.append((b, i * seg, cs, s))
        if b > sc.nbars:
            sc.warn(None, b, 'chords beyond the last bar')
    st = bar_starts(sc)
    sc.chords = sorted(((st[b] + off, cs, b, off, s) for b, off, cs, s in entries if b in st),
                       key=lambda x: x[0])
    sc.chord_pos = [c[0] for c in sc.chords]


def checks(sc):
    tm = sc.tm
    bs = bar_starts(sc)
    for p in sc.parts:
        for bar in p.bars:
            for e in bar:
                if e.kind != 'note' or p.perc:
                    continue
                for q in e.pitches:
                    if (p.low and q['midi'] < p.low['midi']) or (p.high and q['midi'] > p.high['midi']):
                        sc.warn(p.id, e.bar, 'pitch %s outside range %s-%s' % (
                            q['name'], p.low['name'] if p.low else '-', p.high['name'] if p.high else '-'))
                if p.harm and not e.tie_in and sc.chords:
                    n, d = tm.eff(e.bar)['time']
                    unit = 36 if (d == 8 and n in (6, 9, 12)) else 12 if d == 8 else 6 if d == 16 else 24
                    if e.off % unit:
                        continue
                    i = bisect.bisect_right(sc.chord_pos, bs[e.bar] + e.off) - 1
                    if i < 0:
                        continue
                    cs, sym = sc.chords[i][1], sc.chords[i][4]
                    if cs is None:
                        continue
                    for q in e.pitches:
                        if q['midi'] % 12 not in cs['pcs']:
                            beat = e.off / float(unit) + 1
                            sc.warn(p.id, e.bar, 'beat %g: %s not in chord %s' % (beat, q['name'], sym))


# ------------------------------------------------------------------ velocity
def compute_vel(evs):
    n = len(evs)
    vel = [78] * n
    cur = 78
    wedge = None
    for i, ev in enumerate(evs):
        if wedge and i == wedge['e']:
            cur = wedge['target']
            wedge = None
        v = None
        d = ev.dyn
        if d in DYN_VEL:
            cur = DYN_VEL[d]
            v = cur
        elif d == 'sfz':
            v = 120
        elif d == 'fp':
            v = 92
            cur = 50
        if ev.wedge:
            e_idx = n
            for j in range(i + 1, n):
                if evs[j].wedge_stop:
                    e_idx = j
                    break
            target = None
            for j in range(i + 1, n):
                dj = evs[j].dyn
                if dj:
                    target = 120 if dj == 'sfz' else 92 if dj == 'fp' else DYN_VEL[dj]
                    break
            if target is None:
                target = max(1, min(127, cur + (16 if ev.wedge == 'cresc' else -16)))
            wedge = dict(s=i, e=e_idx, start=cur, target=target)
            if v is None:
                v = cur
        elif wedge:
            w = wedge
            v = int(round(w['start'] + (w['target'] - w['start']) * (i - w['s']) / float(w['e'] - w['s'])))
        if v is None:
            v = cur
        vel[i] = max(1, min(127, v))
    return vel


# ------------------------------------------------------------------ MusicXML
def sub(parent, tag, _t=None, **attrs):
    e = ET.SubElement(parent, tag, {k.replace('_', '-'): str(v) for k, v in attrs.items()})
    if _t is not None:
        e.text = str(_t)
    return e


def acc_name(alter):
    return {1: 'sharp', -1: 'flat', 0: 'natural', 2: 'double-sharp', -2: 'flat-flat'}[alter]


def gen_xml(sc, path):
    tm = sc.tm
    root = ET.Element('score-partwise', version='4.0')
    w = sub(root, 'work')
    sub(w, 'work-title', sc.title)
    if sc.subtitle:
        sub(root, 'movement-title', sc.subtitle)
    if sc.composer or sc.arranger or sc.rights:
        ident = sub(root, 'identification')
        if sc.composer:
            sub(ident, 'creator', sc.composer, type='composer')
        if sc.arranger:
            sub(ident, 'creator', sc.arranger, type='arranger')
        if sc.rights:
            sub(ident, 'rights', sc.rights)
    plist = sub(root, 'part-list')
    for pi, p in enumerate(sc.parts, 1):
        sp = sub(plist, 'score-part', id='P%d' % pi)
        sub(sp, 'part-name', p.match or p.name)
        if p.match:
            pnd = sub(sp, 'part-name-display')
            sub(pnd, 'display-text', p.name)
        sub(sp, 'part-abbreviation', p.abbr)
        vol = round(p.vol * 100 / 127.0, 2)
        pan = round(p.pan * 90 / 64.0 if p.pan < 0 else p.pan * 90 / 63.0, 2)
        if p.perc:
            used = []
            for bar in p.bars:
                for e in bar:
                    for q in e.pitches:
                        if q['name'] not in used:
                            used.append(q['name'])
            p.drum_ids = {}
            for k, n in enumerate(used, 1):   # all score-instruments first, then the MIDI ones (MusicXML order)
                iid = 'P%d-I%d' % (pi, k)
                p.drum_ids[n] = iid
                si = sub(sp, 'score-instrument', id=iid)
                sub(si, 'instrument-name', n)
                if n in DRUM_SOUND:
                    sub(si, 'instrument-sound', DRUM_SOUND[n])
            for n in used:
                mi = sub(sp, 'midi-instrument', id=p.drum_ids[n])
                sub(mi, 'midi-channel', 10)
                sub(mi, 'midi-unpitched', DRUMS[n][0] + 1)
                sub(mi, 'volume', vol)
                sub(mi, 'pan', pan)
        else:
            iid = 'P%d-I1' % pi
            si = sub(sp, 'score-instrument', id=iid)
            sub(si, 'instrument-name', p.match or p.name)   # MuseScore matches on this name first
            if p.sound:
                sub(si, 'instrument-sound', p.sound)
            if p.ensemble:
                sub(si, 'ensemble')
            mi = sub(sp, 'midi-instrument', id=iid)
            sub(mi, 'midi-channel', p.channel + 1)
            sub(mi, 'midi-program', p.program)
            sub(mi, 'volume', vol)
            sub(mi, 'pan', pan)

    for pi, p in enumerate(sc.parts, 1):
        first = pi == 1
        pe = sub(root, 'part', id='P%d' % pi)
        for b in range(1, sc.nbars + 1):
            me = sub(pe, 'measure', number=b)
            eff = tm.eff(b)
            pre = tm.eff(b - 1) if b > 1 else None
            chg_key = pre is None or eff['key'] != pre['key']
            chg_time = pre is None or eff['time'] != pre['time']
            if chg_key or chg_time:
                at = sub(me, 'attributes')
                if b == 1:
                    sub(at, 'divisions', 24)
                if chg_key:
                    k = sub(at, 'key')
                    sub(k, 'fifths', eff['key'][2])
                    sub(k, 'mode', eff['key'][1])
                if chg_time:
                    t = sub(at, 'time')
                    sub(t, 'beats', eff['time'][0])
                    sub(t, 'beat-type', eff['time'][1])
                if b == 1:
                    sign, line, oc = CLEFS[p.clef]
                    c = sub(at, 'clef')
                    sub(c, 'sign', sign)
                    if line:
                        sub(c, 'line', line)
                    if oc:
                        sub(c, 'clef-octave-change', oc)
            ad = sc.at.get(b, {})
            if first:
                if 'tempo' in ad:
                    bpm, beat = ad['tempo']
                    d = sub(me, 'direction', placement='above')
                    dt = sub(d, 'direction-type')
                    mt = sub(dt, 'metronome')
                    sub(mt, 'beat-unit', {'q': 'quarter', 'q.': 'quarter', 'h': 'half', 'e': 'eighth'}[beat])
                    if beat == 'q.':
                        sub(mt, 'beat-unit-dot')
                    sub(mt, 'per-minute', '%g' % bpm)
                    sub(d, 'sound', tempo='%g' % round(bpm * BEAT_UNITS[beat] / 24.0, 4))
                if 'mark' in ad:
                    d = sub(me, 'direction', placement='above')
                    sub(sub(d, 'direction-type'), 'rehearsal', ad['mark'])
            bar = p.bars[b - 1] if b - 1 < len(p.bars) else []
            state = {}
            kalt = key_alters(eff['key'][2])
            hs = [c for c in sc.chords if c[2] == b] if first else []
            hi = 0
            for e in bar:
                if first:
                    while hi < len(hs) and hs[hi][3] < e.off + max(e.dur, 1):
                        c = hs[hi]
                        emit_harmony(me, c[1], c[4], c[3] - e.off if c[3] > e.off else 0)
                        hi += 1
                emit_dirs(me, e)
                emit_event(me, p, e, state, kalt)
            if first:
                while hi < len(hs):
                    emit_harmony(me, hs[hi][1], hs[hi][4], 0)
                    hi += 1
            if b == sc.nbars:
                if p.wedge_open_end:
                    d = sub(me, 'direction', placement='below')
                    sub(sub(d, 'direction-type'), 'wedge', type='stop')
                bl = sub(me, 'barline', location='right')
                sub(bl, 'bar-style', 'light-heavy')
    ET.indent(root, space='  ')
    body = ET.tostring(root, encoding='unicode')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('<?xml version="1.0" encoding="UTF-8" standalone="no"?>\n')
        f.write('<!DOCTYPE score-partwise PUBLIC "-//Recordare//DTD MusicXML 4.0 Partwise//EN" '
                '"http://www.musicxml.org/dtds/partwise.dtd">\n')
        f.write(body + '\n')


def emit_harmony(me, cs, text, offset):
    h = sub(me, 'harmony')
    r = sub(h, 'root')
    if cs is None:
        sub(r, 'root-step', 'C')
        sub(h, 'kind', 'none', text='N.C.')
    else:
        sub(r, 'root-step', cs['root'][0])
        if cs['root'][1]:
            sub(r, 'root-alter', cs['root'][1])
        kind = CHORD_KIND.get(cs['q'], 'other')
        sub(h, 'kind', kind, text=cs['q'])
        if cs['bass']:
            bs = sub(h, 'bass')
            sub(bs, 'bass-step', cs['bass'][0])
            if cs['bass'][1]:
                sub(bs, 'bass-alter', cs['bass'][1])
    if offset:
        sub(h, 'offset', offset)


def emit_dirs(me, e):
    if e.kind != 'note':
        return
    if e.wedge_stop:
        d = sub(me, 'direction', placement='below')
        sub(sub(d, 'direction-type'), 'wedge', type='stop')
    if e.dyn:
        d = sub(me, 'direction', placement='below')
        sub(sub(sub(d, 'direction-type'), 'dynamics'), e.dyn)
    if e.wedge:
        d = sub(me, 'direction', placement='below')
        sub(sub(d, 'direction-type'), 'wedge', type='crescendo' if e.wedge == 'cresc' else 'diminuendo')
    for wtxt in e.words:
        d = sub(me, 'direction', placement='above')
        sub(sub(d, 'direction-type'), 'words', wtxt)


def emit_event(me, p, e, state, kalt):
    members = e.pitches if e.kind == 'note' else [None]
    for i, q in enumerate(members):
        n = sub(me, 'note')
        if i > 0:
            sub(n, 'chord')
        if e.kind == 'bar_rest':
            sub(n, 'rest', measure='yes')
        elif e.kind == 'rest':
            sub(n, 'rest')
        elif p.perc:
            u = sub(n, 'unpitched')
            sub(u, 'display-step', q['dstep'])
            sub(u, 'display-octave', q['doct'])
        else:
            pt = sub(n, 'pitch')
            sub(pt, 'step', q['step'])
            if q['alter']:
                sub(pt, 'alter', q['alter'])
            sub(pt, 'octave', q['oct'])
        sub(n, 'duration', e.dur)
        if e.tie_in:
            sub(n, 'tie', type='stop')
        if e.tie_out:
            sub(n, 'tie', type='start')
        if p.perc and q:
            sub(n, 'instrument', id=p.drum_ids[q['name']])
        sub(n, 'voice', 1)
        if e.kind != 'bar_rest':
            sub(n, 'type', TYPE_NAME[e.basec])
            for _ in range(e.dots):
                sub(n, 'dot')
        if q is not None and not p.perc:
            key = (q['step'], q['oct'])
            cur = state.get(key, kalt[q['step']])
            show = (q['acc'] == 'n' or q['alter'] != cur) and not e.tie_in
            state[key] = q['alter']
            if show:
                sub(n, 'accidental', acc_name(q['alter']))
        if e.trip:
            tmod = sub(n, 'time-modification')
            sub(tmod, 'actual-notes', 3)
            sub(tmod, 'normal-notes', 2)
        nt = ET.Element('notations')
        if e.tie_in:
            sub(nt, 'tied', type='stop')
        if e.tie_out:
            sub(nt, 'tied', type='start')
        if i == 0:
            if e.tup_stop:
                sub(nt, 'tuplet', type='stop', number=1)
            if e.tup_start:
                sub(nt, 'tuplet', type='start', number=1, bracket='yes')
            artic = [a for a in e.arts if a in ('acc', 'stacc', 'ten', 'marc')]
            if artic:
                ar = sub(nt, 'articulations')
                for a in artic:
                    sub(ar, {'acc': 'accent', 'stacc': 'staccato', 'ten': 'tenuto', 'marc': 'strong-accent'}[a])
            if 'trem' in e.arts:
                sub(sub(nt, 'ornaments'), 'tremolo', 3, type='single')
            if 'harm' in e.arts:
                sub(sub(sub(nt, 'technical'), 'harmonic'), 'natural')
            if 'ferm' in e.arts:
                sub(nt, 'fermata', type='upright')
        if len(nt):
            n.append(nt)
        if i == 0 and e.lyric:
            ly = sub(n, 'lyric', number=1)
            sub(ly, 'syllabic', e.lyric[1])
            sub(ly, 'text', e.lyric[0])


# ------------------------------------------------------------------ MIDI
def vlq(n):
    out = [n & 0x7f]
    n >>= 7
    while n:
        out.append((n & 0x7f) | 0x80)
        n >>= 7
    return bytes(reversed(out))


def meta(ttype, data):
    return b'\xff' + bytes([ttype]) + vlq(len(data)) + data


def track_bytes(events):
    events = sorted(events, key=lambda x: (x[0], x[1], x[2]))
    out = bytearray()
    t = 0
    for tick, _, _, data in events:
        out += vlq(tick - t) + data
        t = tick
    out += vlq(0) + meta(0x2f, b'')
    return b'MTrk' + struct.pack('>I', len(out)) + bytes(out)


def gen_midi(sc, path):
    tm = sc.tm
    bs = bar_starts(sc)
    seq = 0
    ev0 = []
    if sc.rights:
        ev0.append((0, 0, seq, meta(0x02, sc.rights.encode('utf-8'))))
        seq += 1
    if sc.title:
        ev0.append((0, 0, seq, meta(0x03, sc.title.encode('utf-8'))))
        seq += 1
    for b in range(1, sc.nbars + 1):
        tick = bs[b] * 20
        ad = sc.at.get(b, {})
        eff = tm.eff(b)
        if b == 1 or 'tempo' in ad:
            ev0.append((tick, 1, seq, meta(0x51, int(round(60000000 / eff['qbpm'])).to_bytes(3, 'big'))))
            seq += 1
        if b == 1 or 'time' in ad:
            n, d = eff['time']
            cc = 36 if (d == 8 and n % 3 == 0 and n > 3) else 24
            ev0.append((tick, 1, seq, meta(0x58, bytes([n, d.bit_length() - 1, cc, 8]))))
            seq += 1
        if b == 1 or 'key' in ad:
            kk = eff['key']
            ev0.append((tick, 1, seq, meta(0x59, struct.pack('>bB', kk[2], 1 if kk[1] in ('minor', 'aeolian') else 0))))
            seq += 1
        if 'mark' in ad:
            ev0.append((tick, 1, seq, meta(0x06, ad['mark'].encode('utf-8'))))
            seq += 1
    tracks = [track_bytes(ev0)]
    for p in sc.parts:
        ch = 9 if p.perc else p.channel
        ev = [(0, 0, 0, meta(0x03, p.name.encode('utf-8')))]
        if not p.perc:
            ev.append((0, 0, 1, bytes([0xC0 | ch, p.program - 1])))
        ev.append((0, 0, 2, bytes([0xB0 | ch, 7, p.vol])))
        ev.append((0, 0, 3, bytes([0xB0 | ch, 10, max(0, min(127, p.pan + 64))])))
        notes = [e for bar in p.bars for e in bar if e.kind == 'note']
        vel = compute_vel(notes)
        openn = {}
        s = 4
        for e, v in zip(notes, vel):
            start = (bs[e.bar] + e.off) * 20
            dur = e.dur * 20
            for q in e.pitches:
                k = q['midi']
                if k in openn:
                    rec = openn.pop(k)
                    rec[1] += dur
                else:
                    rec = [start, dur, k, v]
                if e.tie_out:
                    openn[k] = rec
                else:
                    ev.append((rec[0], 2, s, bytes([0x90 | ch, k, rec[3]])))
                    ev.append((rec[0] + rec[1], 1, s + 1, bytes([0x80 | ch, k, 0])))
                    s += 2
        tracks.append(track_bytes(ev))
    with open(path, 'wb') as f:
        f.write(b'MThd' + struct.pack('>IHHH', 6, 1, len(tracks), 480))
        for t in tracks:
            f.write(t)


# ------------------------------------------------------------------ report
def report(sc):
    print('== %s ==' % sc.file)
    for m in sc.msgs:
        print(m)
    if sc.title:
        print('title: %s' % sc.title)
    for p in sc.parts:
        evs = [e for bar in p.bars for e in bar if e.kind == 'note']
        nn = sum(1 for e in evs if not e.tie_in)
        members = sum(len(e.pitches) for e in evs if not e.tie_in)
        if p.perc:
            rng = 'drums: ' + ', '.join(sorted(set(q['name'] for e in evs for q in e.pitches)))
        else:
            ms = [(q['midi'], q['name']) for e in evs for q in e.pitches]
            rng = ('range %s-%s' % (min(ms)[1], max(ms)[1])) if ms else 'no notes'
        print('part %s (%s): notes=%d (pitches=%d, tied continuations not counted) %s' % (p.id, p.name, nn, members, rng))
    total = 0.0
    starts = {}
    for b in range(1, sc.nbars + 1):
        starts[b] = total
        total += sc.tm.barlen(b) / 24.0 * 60.0 / sc.tm.eff(b)['qbpm']
    print('total bars: %d   total seconds: %.1f (%d:%04.1f)' % (sc.nbars, total, int(total // 60), total % 60))
    for b in sorted(sc.at):
        if 'mark' in sc.at[b] and b in starts:
            t = starts[b]
            print('mark bar %d "%s" at %d:%04.1f' % (b, sc.at[b]['mark'], int(t // 60), t % 60))


def main(argv=None):
    ap = argparse.ArgumentParser(description='.score -> MusicXML + MIDI converter / validator')
    ap.add_argument('inputs', nargs='+')
    ap.add_argument('--out-dir')
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args(argv)
    if not a.out_dir and not a.check:
        print('ERROR: --out-dir is required unless --check')
        return 1
    if a.out_dir:
        here = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
        roots = {os.path.normcase(os.path.realpath(REPO_ROOT)), os.path.normcase(os.path.realpath(here))}
        od = os.path.normcase(os.path.realpath(a.out_dir))
        for r in roots:
            music = os.path.join(r, 'docs', 'music')
            if od == music or od.startswith(music + os.sep):
                continue  # the bonus sheet music lives in docs/music/sheets (her request, 2026-10-26)
            if od == r or od.startswith(r + os.sep):
                print('ERROR: --out-dir %s is inside the repo %s; refused (only docs/music/ is allowed)' % (a.out_dir, r))
                return 1
        if not a.check:
            os.makedirs(a.out_dir, exist_ok=True)
    bad = False
    for path in a.inputs:
        sc = parse_file(path)
        chans = [c for c in range(16) if c != 9]
        pc = 0
        for p in sc.parts:
            if not p.perc:
                if pc >= len(chans):
                    sc.warn(p.id, 0, 'more than 15 pitched parts: MIDI channel %d is shared' % (chans[pc % len(chans)] + 1))
                p.channel = chans[pc % len(chans)]
                pc += 1
        if sc.nerr == 0 and not a.check:
            stem = os.path.splitext(os.path.basename(path))[0]
            gen_xml(sc, os.path.join(a.out_dir, stem + '.musicxml'))
            gen_midi(sc, os.path.join(a.out_dir, stem + '.mid'))
        report(sc)
        if sc.nerr:
            bad = True
            print('RESULT: %d error(s), no output written' % sc.nerr)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
