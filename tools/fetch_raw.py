#!/usr/bin/env python3
"""fetch_raw.py - copy the radar's raw 10-minute CSV files from the board to the PC.

The board (lab8_radar_phase2.cpp v8.10.8+) writes every router beacon to
/wifi_radar_YYYY-MM-DD_HHMM.csv in its 960 KB flash. That holds only ~20 min at
the raw rate, and the oldest files are deleted when it is full, so run this at
least every 10 minutes while measuring:

    python fetch_raw.py --host 192.168.32.53 --loop 600

It lists /files, downloads every file that is new or has grown (the file being
written is fetched again on the next round), one file per 6 s cycle so the
board's measuring windows are not disturbed, and saves them in --out-dir.

Analyse (the angle summary rows carry the SWEEP fields):
    python radar_analyze.py <out-dir>/wifi_radar_2026-12-14_1020.csv
    (or concatenate: type wifi_radar_*.csv > run.csv on Windows)
"""
import argparse
import json
import os
import sys
import time
import urllib.parse
import urllib.request
from datetime import datetime


def get(url, timeout=30):
    with urllib.request.urlopen(url, timeout=timeout) as r:
        return r.read()


def fetch_round(host, out_dir):
    listing = json.loads(get(f"http://{host}/files"))
    if not listing.get('ok'):
        print("board reports no CSV storage (LittleFS not mounted)", file=sys.stderr)
        return 0
    used, total = listing.get('used_bytes', 0), listing.get('total_bytes', 1)
    n = 0
    for f in listing['files']:
        name, size = f['name'], f['size']
        local = os.path.join(out_dir, name)
        if os.path.exists(local) and os.path.getsize(local) >= size:
            continue
        data = get(f"http://{host}/files?name={urllib.parse.quote(name)}")
        with open(local, 'wb') as fh:
            fh.write(data)
        n += 1
        print(f"  {name}: {len(data)} bytes")
        time.sleep(6)          # at most one download per 6 s cycle
    print(f"{datetime.now():%H:%M:%S} {n} file(s) fetched; board flash {used // 1024}/{total // 1024} KB")
    return n


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--host', default='lab8-radar.local')
    ap.add_argument('--out-dir', default='.')
    ap.add_argument('--loop', type=int, default=0, help='repeat every N seconds (0 = once); use <= 600')
    a = ap.parse_args()
    os.makedirs(a.out_dir, exist_ok=True)
    while True:
        try:
            fetch_round(a.host, a.out_dir)
        except (OSError, ValueError) as e:
            print(f"{datetime.now():%H:%M:%S} fetch failed: {e}", file=sys.stderr)
        if not a.loop:
            break
        time.sleep(a.loop)


if __name__ == '__main__':
    main()
