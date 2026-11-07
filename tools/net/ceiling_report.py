#!/usr/bin/env python3
"""Read a NET_CEILING_AB session: per step and per rate, input loss, ping and bytes a second, from the host's serial log.

usage: ceiling_report.py HOST_LOG [--hops HOP_LOG]
HOP_LOG (tools/net/pi_hops.sh) adds the Pi's counters: packets from the modem (ppp0 rx) against packets to WiFi
(wlan0 tx). The log's lost counts INPUT that never reached the host. Line bytes add 28 B IP and UDP a packet.
A real line result needs a real console; a Flycast log only tests this reader.
"""
import argparse
import re
import statistics

STEP = re.compile(r'CEIL STEP (\d+) HZ (\d+\.\d) ms=(\d+)')
ROW = re.compile(r'NET [A-Z] ms=(\d+) rtt=(\d+) q=\d+ txB/s (\d+) rxB/s (\d+) pkts (\d+) lost (\d+).*?kt (.*?) kr (.*)')
HOP = re.compile(r'HOP ms=(\d+) ppp0 rx (\d+) err (\d+) tx (\d+) wlan0 rx (\d+) tx (\d+) drop (\d+) retries (\d+) failed (\d+)')
OVER = 28


def kinds(text):
    return {int(k): (int(n), int(b)) for k, n, b in re.findall(r'(\d+):(\d+)/(\d+)', text)}


def blank(index, hz, ms):
    return dict(step=index, hz=hz, ms0=ms, ms1=ms, lost=0, got=0, rtt=[], tx=0, rx=0, tp=0, rp=0, pings=0, pongs=0, gaps=0)


def read_steps(path):
    steps, cur, last, last_ms = [], None, None, None
    for line in open(path, errors='replace'):
        m = STEP.search(line)
        if m:
            index = int(m.group(1))
            if not cur or index != cur['step']:
                cur = blank(index, m.group(2), int(m.group(3)))
                steps.append(cur)
            continue
        m = ROW.search(line)
        if not m or not cur:
            continue
        ms, rtt, tx, rx, pkts, lost = map(int, m.groups()[:6])
        kt, kr = kinds(m.group(7)), kinds(m.group(8))
        if last is not None and pkts >= last[0]:
            cur['got'] += pkts-last[0]
            cur['lost'] += lost-last[1]
            if ms-last_ms > 2000:
                cur['gaps'] += 1
        last, last_ms = (pkts, lost), ms
        cur['ms1'] = ms
        cur['rtt'].append(rtt)
        cur['tx'] += tx
        cur['rx'] += rx
        cur['tp'] += sum(v[0] for v in kt.values())
        cur['rp'] += sum(v[0] for v in kr.values())
        cur['pings'] += kt.get(4, (0, 0))[0]
        cur['pongs'] += kr.get(5, (0, 0))[0]
    return steps


def line(label, steps):
    secs = max(1, sum(max(1, (s['ms1']-s['ms0'])//1000+1) for s in steps))
    lost, got = sum(s['lost'] for s in steps), sum(s['got'] for s in steps)
    rtts = [r for s in steps for r in s['rtt'] if r]
    p = sum(s['pings'] for s in steps)
    pong = sum(s['pongs'] for s in steps)
    down = (sum(s['tx'] for s in steps)+OVER*sum(s['tp'] for s in steps))/secs
    up = (sum(s['rx'] for s in steps)+OVER*sum(s['rp'] for s in steps))/secs
    print('%s secs %d up lost %d of %d (%.2f%%) ping median %d max %d pings lost %d of %d gaps %d down line %d B/s up line %d B/s' % (
        label, secs, lost, lost+got, 100*lost/max(1, lost+got), statistics.median(rtts) if rtts else 0, max(rtts) if rtts else 0,
        max(0, p-pong), p, sum(s['gaps'] for s in steps), down, up))


def hops(path):
    rows = [tuple(map(int, m.groups())) for m in (HOP.search(x) for x in open(path, errors='replace')) if m]
    if len(rows) < 2:
        print('hops: no rows')
        return
    a, b = rows[0], rows[-1]
    d = [y-x for x, y in zip(a, b)]
    print('hops over %d s: ppp0 rx %d err %d wlan0 tx %d retries %d failed %d' % (d[0]//1000, d[1], d[2], d[5], d[7], d[8]))
    print('Compare ppp0 rx with the relay row to_gateway_frames and host pkts; wlan0 tx also holds the sampler ssh.')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('log')
    ap.add_argument('--hops')
    a = ap.parse_args()
    steps = read_steps(a.log)
    if not steps:
        raise SystemExit('no CEIL STEP rows: is this a NET_CEILING_TEST host log?')
    for s in steps:
        line('step %d %s Hz' % (s['step'], s['hz']), [s])
    for hz in sorted({s['hz'] for s in steps}, key=float, reverse=True):
        line('ALL %s Hz' % hz, [s for s in steps if s['hz'] == hz])
    if a.hops:
        hops(a.hops)


if __name__ == '__main__':
    main()
