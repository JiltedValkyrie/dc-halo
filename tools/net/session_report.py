"""Read paired serial logs without turning transport events into gameplay proof.

Usage: python tools/net/session_report.py --host HOST.log --guest GUEST.log
Writes JSON to stdout. Keep reports private: source logs can contain addresses.
Guest millisecond counters are local to each boot, not a shared wall clock.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re


EVENT = re.compile(r'^NET ([AB]) (join|host|lost|ended|link lost): (.*)$')
TRAFFIC = re.compile(r'^NET ([AB]) ms=(\d+) rtt=(\d+) q=(\d+) txB/s (\d+) rxB/s (\d+) pkts (\d+) lost (\d+) late (\d+) dup (\d+) drop (\d+)$')
UNDERRUN = re.compile(r'music underrun: poll gap (\d+) ms, the stream rides out (\d+) ms')


def summarize(data, role):
    """Preserve line references and boot-local times; never infer absent events."""
    expected = {'host': 'A', 'guest': 'B'}[role]
    events, traffic, audio, phases = [], [], [], []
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
                           map(int, values)))
            traffic.append(dict(line=number, tag=tag, **row))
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
                join_events=len(joined), events=events, traffic_samples=traffic,
                data_phases=phases, audio_underruns=audio,
                max_music_poll_gap_ms=max((a['poll_gap_ms'] for a in audio), default=None))


def paired_report(host, guest):
    peers = [summarize(host, 'host'), summarize(guest, 'guest')]
    same = peers[0]['sha256'] == peers[1]['sha256']
    both = not same and all(p['join_events'] and not p['role_mismatch'] for p in peers)
    return dict(schema=1, peers=peers, identical_logs=same,
                evidence='both_roles_report_join' if both else 'incomplete_or_mismatched',
                acceptance='UNQUALIFIED',
                limits=['Join lines alone do not prove the peers joined each other.',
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
