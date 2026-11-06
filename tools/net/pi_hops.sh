#!/bin/bash
# Read-only: a DreamPi's packet counters every 5 s over ssh; nothing is written on the Pi. usage: pi_hops.sh SSH_HOST > hops.log
# Packets the modem delivered (ppp0 rx) against packets sent on WiFi (wlan0 tx, retries, failed) tell where a lost packet went. Read with ceiling_report.py --hops.
host=${1:?ssh host}
exec ssh -o BatchMode=yes -o ServerAliveInterval=5 "$host" 'while :; do
  s=$(sudo -n iw dev wlan0 station dump 2>/dev/null)
  r=$(echo "$s" | sed -n "s/.*tx retries:[^0-9]*\([0-9]*\).*/\1/p"); f=$(echo "$s" | sed -n "s/.*tx failed:[^0-9]*\([0-9]*\).*/\1/p")
  awk -v ms="$(date +%s)000" -v r="${r:-0}" -v f="${f:-0}" "/ppp0:|wlan0:/ { sub(/:/, \" \"); n=\$1; rx[n]=\$3; er[n]=\$4; tx[n]=\$11; dr[n]=\$13 }
    END { printf \"HOP ms=%s ppp0 rx %d err %d tx %d wlan0 rx %d tx %d drop %d retries %d failed %d\\n\", ms, rx[\"ppp0\"], er[\"ppp0\"], tx[\"ppp0\"], rx[\"wlan0\"], tx[\"wlan0\"], dr[\"wlan0\"], r, f }" /proc/net/dev
  sleep 5
done'
