"""Read browser gateway counter rows; separate transport trouble from game trouble.

Usage: python tools/net/gateway_report.py COUNTERS.jsonl [COUNTERS.jsonl.1 ...]
Rows come from HALO_GATEWAY_COUNTERS_FILE. Writes JSON to stdout, the same shape of
report as session_report.py, which reads the paired serial logs. Rows hold only
numbers and fixed codes. A clean row is not gameplay proof.
"""
import argparse
import json
from pathlib import Path

FIELDS = ('lease', 'role', 'connections', 'connected_ms', 'lifetime_ms', 'close_reason',
          'to_gateway_frames', 'to_gateway_bytes', 'to_browser_frames', 'to_browser_bytes',
          'heartbeat_pings', 'heartbeat_pongs', 'renewals', 'helper')


def verdict(row):
    """Which layer to look at first. Hints only, from this row alone."""
    helper = row.get('helper') or {}
    reason = row.get('close_reason')
    if not row.get('connections'):
        return 'browser_never_connected'
    if helper.get('failed') or reason in ('helper_exit', 'control_failure'):
        return 'gateway_helper_failed'
    if reason in ('send_timeout', 'protocol_error', 'client_disconnect'):
        return 'transport_lost'
    if row.get('heartbeat_pings', 0) > row.get('heartbeat_pongs', 0) + 1:
        return 'transport_not_answering'
    if not row.get('to_gateway_frames'):
        return 'guest_sent_nothing'
    if not helper.get('accepted') and helper:
        return 'gateway_refused_all_guest_traffic'
    if not row.get('to_browser_frames'):
        return 'no_reply_traffic'
    if helper.get('dropped'):
        return 'gateway_dropped_replies'
    return 'transport_carried_traffic_look_at_game'


def report(lines):
    rows, bad = [], 0
    for line in lines:
        try:
            row = json.loads(line)
            if not isinstance(row, dict) or row.get('schema') != 1:
                raise ValueError
        except ValueError:
            bad += 1
            continue
        rows.append(dict({key: row.get(key) for key in FIELDS}, verdict=verdict(row)))
    rows.sort(key=lambda row: row['lease'] or 0)
    return dict(schema=1, leases=rows, unreadable_rows=bad, acceptance='UNQUALIFIED')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('files', nargs='+', type=Path)
    args = parser.parse_args()
    lines = [line for path in args.files for line in path.read_text(encoding='ascii').splitlines()]
    print(json.dumps(report(lines), indent=2))


if __name__ == '__main__':
    main()
