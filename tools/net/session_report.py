"""Read paired serial logs without turning transport events into gameplay proof.

Usage: python tools/net/session_report.py --host HOST.log --guest GUEST.log
Writes JSON to stdout. Keep reports private: source logs can contain addresses.
Guest millisecond counters are local to each boot, not a shared wall clock.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import statistics


EVENT = re.compile(r'^NET ([AB]) (join|host|lost|ended|link lost): (.*)$')
TRAFFIC = re.compile(r'^NET ([AB]) ms=(\d+) rtt=(\d+) q=(\d+) txB/s (\d+) rxB/s (\d+) pkts (\d+) lost (\d+) late (\d+) dup (\d+) drop (\d+)(?: off (-?\d+) txp (\d+) refused (\d+) kt((?: \d+:\d+/\d+)*) kr((?: \d+:\d+/\d+)*))?$')
MATCH = re.compile(r'^NET ([AB]) match ms=(\d+) tick=(\d+) p0=(\S+) p1=(\S+) score=(-?\d+),(-?\d+) over=(\d+) end=(\d+) off=(-?\d+) fms=(\d+) ticks=(\d+) dpos=(-?[\d.]+) ddrop=(\d+)$')
KIND_NAMES = {0: 'OTHER', 1: 'HELLO', 2: 'WELCOME', 3: 'REJECT', 4: 'PING', 5: 'PONG', 6: 'BYE', 7: 'INPUT', 8: 'SNAP', 9: 'PREGAME', 10: 'DAMAGE', 11: 'DAMAGE_ACK', 12: 'ITEMS'}
UNDERRUN = re.compile(r'music underrun: poll gap (\d+) ms, the stream rides out (\d+) ms')


def kinds(text):
    out = {}
    for item in text.split():
        kind, rest = item.split(':')
        packets, size = rest.split('/')
        out[KIND_NAMES.get(int(kind), kind)] = [int(packets), int(size)]
    return out


def guest_to_host_offset(host, guest):
    """host_ms is about guest_ms + offset. Estimate from PING rows; None if absent."""
    samples = [r['offset_ms'] for r in guest['traffic_samples'] if r.get('offset_ms') and r['rtt_ms']]
    samples += [-r['offset_ms'] for r in host['traffic_samples'] if r.get('offset_ms') and r['rtt_ms']]
    return statistics.median(samples) if samples else None


def _flow(sender, receiver):
    sent = sum(v[0] for v in sender.get('tx_kinds', {}).values()) if sender else None
    got = sum(v[0] for v in receiver.get('rx_kinds', {}).values()) if receiver else None
    flag = ''
    if sender is None or receiver is None:
        flag = 'NO_ROW'
    elif sent >= 4 and got == 0:
        flag = 'GAP'
    elif sent >= 4 and got * 2 < sent:
        flag = 'LOSS'
    elif got >= 4 and got > sent * 2:
        flag = 'BURST'
    return dict(sent=sent, received=got, flag=flag,
                kinds_sent=sender.get('tx_kinds') if sender else None,
                kinds_received=receiver.get('rx_kinds') if receiver else None)


def timeline(host, guest):
    """One row per host second. Sent/received per direction; flags are hints, not verdicts."""
    offset = guest_to_host_offset(host, guest)
    if offset is None:
        return dict(offset_ms=None, rows=[], note='No PING clock offset in these logs; no alignment attempted.')
    a = {r['guest_ms'] // 1000: r for r in host['traffic_samples'] if 'tx_kinds' in r}
    b = {int(r['guest_ms'] + offset) // 1000: r for r in guest['traffic_samples'] if 'tx_kinds' in r}
    ma = {r['ms'] // 1000: r for r in host['match_samples']}
    mb = {int(r['ms'] + offset) // 1000: r for r in guest['match_samples']}
    rows = []
    for second in sorted(set(a) | set(b)):
        ha, gb = a.get(second), b.get(second)
        row = dict(host_second=second, host_to_guest=_flow(ha, gb), guest_to_host=_flow(gb, ha))
        for name, source in (('host', ha), ('guest', gb)):
            if source:
                row[name] = {k: source[k] for k in ('rtt_ms', 'lost', 'late', 'duplicate', 'drop', 'refused')}
        x, y = ma.get(second), mb.get(second)
        if x and y:
            row['disagree'] = dict(p0_distance=round(math.dist(x['p0'][:3], y['p0'][:3]), 2),
                                   p1_distance=round(math.dist(x['p1'][:3], y['p1'][:3]), 2),
                                   p0_vitality=[y['p0'][i] - x['p0'][i] for i in (3, 4)],
                                   p1_vitality=[y['p1'][i] - x['p1'][i] for i in (3, 4)],
                                   score_same=x['score'] == y['score'], tick_delta=y['tick'] - x['tick'])
        rows.append(row)
    return dict(offset_ms=offset, rows=rows,
                note='Alignment is an estimate within about half an RTT plus one row second. Flags are hints.')


def summarize(data, role):
    """Preserve line references and boot-local times; never infer absent events."""
    expected = {'host': 'A', 'guest': 'B'}[role]
    events, traffic, audio, phases, matches = [], [], [], [], []
    for number, line in enumerate(data.decode('utf-8', errors='replace').splitlines(), 1):
        line = line.strip()
        match = EVENT.fullmatch(line)
        if match:
            tag, kind, detail = match.groups()
            events.append(dict(line=number, tag=tag, kind=kind, detail=detail))
        match = TRAFFIC.fullmatch(line)
        if match:
            tag, *values = match.groups()
            row = dict(zip(('guest_ms', 'rtt_ms', 'quality', 'tx_bytes_s',
                            'rx_bytes_s', 'packets', 'lost', 'late', 'duplicate', 'drop'),
                           map(int, values[:10])))
            if values[10] is not None:
                row.update(offset_ms=int(values[10]), refused=int(values[12]),
                           tx_kinds=kinds(values[13]), rx_kinds=kinds(values[14]))
            traffic.append(dict(line=number, tag=tag, **row))
        match = MATCH.fullmatch(line)
        if match:
            g = match.groups()
            matches.append(dict(line=number, tag=g[0], ms=int(g[1]), tick=int(g[2]),
                                p0=[float(x) for x in g[3].split(',')],
                                p1=[float(x) for x in g[4].split(',')],
                                score=[int(g[5]), int(g[6])], over=int(g[7]), end=int(g[8]),
                                offset_ms=int(g[9]), frame_ms_max=int(g[10]),
                                ticks_per_frame_max=int(g[11]), dpos=float(g[12]),
                                damage_dropped=int(g[13])))
        match = UNDERRUN.search(line)
        if match:
            gap, allowance = map(int, match.groups())
            audio.append(dict(line=number, poll_gap_ms=gap, buffer_allowance_ms=allowance))
        if line.startswith('MPDATA '):
            phases.append(dict(line=number, text=line))
    joined = [e for e in events if e['tag'] == expected and e['kind'] == 'join'
              and e['detail'].startswith('in session with ')]
    tags = sorted({e['tag'] for e in events + traffic})
    return dict(role=role, sha256=hashlib.sha256(data).hexdigest(), bytes=len(data),
                empty=not bool(data.strip()), expected_tag=expected, observed_tags=tags,
                role_mismatch=any(t != expected for t in tags),
                join_events=len(joined), events=events, traffic_samples=traffic, match_samples=matches,
                data_phases=phases, audio_underruns=audio,
                max_music_poll_gap_ms=max((a['poll_gap_ms'] for a in audio), default=None))


def paired_report(host, guest):
    peers = [summarize(host, 'host'), summarize(guest, 'guest')]
    same = peers[0]['sha256'] == peers[1]['sha256']
    both = not same and all(p['join_events'] and not p['role_mismatch'] for p in peers)
    return dict(schema=2, peers=peers, identical_logs=same, timeline=timeline(*peers),
                evidence='both_roles_report_join' if both else 'incomplete_or_mismatched',
                acceptance='UNQUALIFIED',
                limits=['Never a gameplay PASS: traffic and state rows only.',
                        'Join lines alone do not prove the peers joined each other.',
                        'Events may span boots or sessions; no current connected state is inferred.',
                        'No build/map identity or packet correlation is inferred.',
                        'No gameplay, LAN, crossplay, WAN or hardware acceptance is inferred.',
                        'Guest timestamps are not synchronized; no cross-peer latency is calculated.',
                        'Missing or capped diagnostic rows do not prove absence of failures.'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', required=True, type=Path)
    parser.add_argument('--guest', required=True, type=Path)
    args = parser.parse_args()
    print(json.dumps(paired_report(args.host.read_bytes(), args.guest.read_bytes()), indent=2))


if __name__ == '__main__':
    main()
