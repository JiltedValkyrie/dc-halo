# MP ELF memory (F-MP-MEMORY, 2026-11-07)

Flycast only, no console. Evidence image: QA tools, MP_OPENCE off, 2 humans + 3 bots, BBA link up on both ends through a test relay, Slayer, one run of 58 s. Gate: heap after load >= 2,048 KB, VRAM free >= 448 KB, UPFAIL 0.

| Map | Heap free host KB | Heap free guest KB | VRAM end of load KB | VRAM low host / guest KB | UPFAIL | Gate |
|---|---|---|---|---|---|---|
| beavercreek | 8555 | 8615 | 913 | 868 / not seen (host-only run; the pair run ended before the low row) | 0 | met |
| sidewinder | 6716 | 6800 | 780 | 697 / not seen (host-only run; the pair run ended before the low row) | 0 | met |
| damnation | 8028 | 8081 | 975 | 867 / not seen (host-only run; the pair run ended before the low row) | 0 | met |
| ratrace | 8706 | 8766 | 1040 | 948 / 979 | 0 | met |
| prisoner | 8550 | 8598 | 1121 | 1020 / not seen (host-only run; the pair run ended before the low row) | 0 | met |
| hangemhigh | 8644 | 8700 | 1131 | 1066 / not seen (host-only run; the pair run ended before the low row) | 0 | met |
| chillout | 8624 | 8664 | 1029 | 882 / 959 | 0 | met |
| carousel | 8580 | 8630 | 1055 | 922 / 952 | 0 | met |
| boardingaction | 7943 | 8000 | 1063 | 940 / 997 | 0 | met |
| bloodgulch | 7325 | 7372 | 701 | 578 / 614 | 0 | met |
| wizard | 8745 | 8801 | 1151 | 1035 / 1059 | 0 | met |
| putput | 8218 | 8231 | 1209 | 1162 / not seen (host-only run; the pair run ended before the low row) | 0 | met |
| longest | 9085 | 8906 | 1075 | 976 / 1002 | 0 | met |
| midship | 8112 | 8163 | 1240 | 1189 / not seen (host-only run; the pair run ended before the low row) | 0 | met |
| lockout | 7926 | 7967 | 1258 | 1144 / 1180 | 0 | met |
| cyclotron | 6409 | 6476 | 1101 | 989 / 1020 | 0 | met |

Lobby, link up: 9,566 KB free (NET link row, Blood Gulch run). The menu holds no VRAM ledger row.

## Link

Release flags against base 42c8435a: text 2,358,920 -> 2,618,680 B, data 16,908 -> 16,920 B, BSS 1,753,960 -> 1,096,724 B, _end 0x8c400d88 -> 0x8c3a0834 (-394,580 B). Largest growth: monocypher 47,493 B, menu_net 32,371 B, KOS TCP 16,052 B. Largest falls: level.o BSS -529,782 B, dialogue.o BSS -131,148 B.

Workers in a directory job (not in _end): three 32 KB stacks, one 16 KB setup stack, 16,384 B TLS input.

Not measured: MP_OPENCE image, publisher TLS during a match, modem; campaign, FIREFIGHT, OUTPOST on the MP ELF.

## Not in this record

- AICA and SFX: not measured in these runs. The review's size check found AICA unchanged against the base; no per-map row exists here.
- Crossplay ON images: no row. They stay parked until a PARITYTEST LOADRAM row exists (Blood Gulch, the smallest map and FIREFIGHT; heap at least 2,048 KB, VRAM at least 256 KB, UPFAIL 0).
- End of load outside match modes: no number.
