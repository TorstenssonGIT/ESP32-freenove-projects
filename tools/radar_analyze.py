#!/usr/bin/env python3
"""radar_analyze.py - analyse a phase-1 radar SWEEP log.

Reads the serial log (SWEEP ... lines), averages RSSI per angle across turns,
fits a Gaussian lobe P(theta)=A*exp(-(theta-theta0)^2/2sigma^2)+C, and reports
the direction theta0 (+/- CI), beam width sigma, front-to-back and contrast.

Works for phase 1 (36 angles, median only) and phase 2 (lab8_radar_phase2.cpp:
any angle step, rssi_mean_dbm, ch_flag, at_rest; log from Serial or /log.txt).
From v8.10.10 the lines carry step_deg, n_target and cycle_ms (the cycle length
follows from the angle step and beacons per angle); older phase-2 lines are
6 s cycles.
Phase 2: uses the beacon MEAN (sub-dB) when present, drops cycles with
ch_flag=1 or at_rest=0, and wraps theta - theta0 to +-180 deg in the fit.

Usage:  python radar_analyze.py <log/csv files, globs or folders ...> [--csv out.csv] [--label LABEL]
                                   [--after "YYYY-MM-DD HH:MM"] [--derotate] [--humidity]
"""
import sys, re, argparse
import numpy as np
try:
    from scipy.optimize import curve_fit
    HAVE_SCIPY = True
except ImportError:
    HAVE_SCIPY = False

PAT = re.compile(r'SWEEP turn=(\d+) angle_deg=(\d+) rssi_dbm=(-?\d+) rssi_spread_db=([\d.]+)')

KV = re.compile(r'(\w+)=(\S+)')
LEGACY_CYCLE_MS = 6000   # phase-2 lines before v8.10.10 (no cycle_ms=)

def expand_paths(items):
    """Files, globs (also on Windows cmd/PowerShell) and folders (*.csv, *.log, *.txt)."""
    import glob, os
    out = []
    for it in items:
        if os.path.isdir(it):
            for ext in ('*.csv', '*.log', '*.txt'):
                out += sorted(glob.glob(os.path.join(it, ext)))
        elif any(c in it for c in '*?['):
            out += sorted(glob.glob(it))
        else:
            out.append(it)
    seen, res = set(), []
    for f in out:
        k = os.path.abspath(f)
        if k not in seen:
            seen.add(k); res.append(f)
    return res

def _lines(paths):
    for path in paths:
        with open(path, errors='ignore') as fh:
            yield from fh

def parse(path, label=None, min_ms=None):
    """Return {key: (sweep, angle, value)} and drop counters.

    Phase 2 lines carry cycle=<n> and cycle_ms (UTC ms / cycle_ms): the cycle start
    time cycle * cycle_ms (UTC ms) is unique, so it is the key (merged or
    overlapping downloads count each cycle once), and sweep = cycle // n_angles
    (n_angles = 360 / step_deg) is an absolute sweep number that survives reboots.
    Phase 1 lines have no cycle: the key is (turn, angle).
    """
    recs, drop = {}, {}
    meta = {}    # phase-2 key -> (cycle, cycle_ms, step_deg or None, n_target or None)
    extra = {}   # key -> (rh, temp_c, heater, label) when the line has them (v8.10.7+)
    def dropped(why):
        drop[why] = drop.get(why, 0) + 1
    paths = [path] if isinstance(path, str) else list(path)
    for line in _lines(paths):
        m = PAT.search(line)
        if not m:
            continue
        kv = dict(KV.findall(line[m.start():]))
        if label is not None and kv.get('label') != label:
            dropped('other label'); continue
        if kv.get('ch_flag') == '1':
            dropped('channel change (ch_flag=1)'); continue
        if kv.get('at_rest') == '0':
            dropped('motor late (at_rest=0)'); continue
        if kv.get('n') == '0':
            dropped('no beacons (n=0)'); continue
        a = int(m.group(2))
        r = float(kv['rssi_mean_dbm']) if 'rssi_mean_dbm' in kv else int(m.group(3))
        if 'cycle' in kv:
            cyc = int(kv['cycle'])
            cms = int(kv.get('cycle_ms', LEGACY_CYCLE_MS))
            key, sweep = cyc * cms, None
            if min_ms is not None and key < min_ms:
                dropped('before --after'); continue
            meta[key] = (cyc, cms, int(kv['step_deg']) if 'step_deg' in kv else None,
                         int(kv['n_target']) if 'n_target' in kv else None)
        else:
            key, sweep = (int(m.group(1)), a), int(m.group(1))
        if key in recs and sweep is None:
            dropped('duplicate (overlapping downloads)'); continue
        recs[key] = (sweep, a, r)      # phase 1: a later start overwrites, as before
        if 'rh' in kv and kv['rh'] != 'nan':
            extra[key] = (float(kv['rh']), float(kv.get('temp_c', 'nan')),
                          kv.get('heater') == '1', kv.get('label', ''))
    # absolute sweep number for phase 2 records: angles per turn from step_deg, or
    # for older lines from the angle step (gcd; not from the angles present: some
    # may be missing)
    from math import gcd
    from functools import reduce
    legacy = {recs[k][1] for k in meta if meta[k][2] is None}
    legacy_step = reduce(gcd, legacy | {360}) if legacy else 360
    for k, (sw, a, r) in list(recs.items()):
        if sw is None:
            cyc, cms, st, _ = meta[k]
            recs[k] = (cyc // (360 // (st or legacy_step)), a, r)
    parse.extra = extra
    parse.meta = meta
    return recs, drop

def _interp_circ(prof, step, shift):
    """Value of a circular per-angle profile (dict angle->value) at angle+shift."""
    xs = np.array(sorted(prof)); ys = np.array([prof[x] for x in xs])
    xx = np.concatenate([xs - 360, xs, xs + 360]); yy = np.concatenate([ys, ys, ys])
    return lambda ang: np.interp((ang + shift) % 360, xx, yy)

def derotate(per_turn, angles, nominal):
    """Open loop without index: the angle scale can drift a constant amount per
    turn (lost steps, or steps per turn not 4076). Find the drift rate r (deg per
    turn) that makes the turns agree best, shift every turn back by r*turn, and
    average. Direction is then relative to the plate position in the first turn."""
    turns = sorted(t for t in per_turn if len(per_turn[t]) >= 0.6 * len(angles))
    t0 = turns[0]
    funcs = {t: _interp_circ(per_turn[t], 15, 0) for t in turns}
    grid = np.arange(0, 360, 5.0)
    def stack(rate):
        rows = []
        for t in turns:
            f = _interp_circ(per_turn[t], 15, rate * (t - t0))
            r = f(grid); rows.append(r - r.mean())
        return np.array(rows)
    best = None
    for rate in np.arange(-10, 10.001, 0.05):
        S = stack(rate)
        score = np.var(S.mean(axis=0))                    # variance of the mean curve
        if best is None or score > best[0]:
            best = (score, rate)
    rate = best[1]
    steps = nominal * 360.0 / (360.0 - rate)
    print(f"derotate: drift {rate:+.2f} deg/turn over {len(turns)} turns "
          f"(= {steps:.0f} half steps per real turn if the drift is systematic; nominal {nominal})")
    # re-average on the original angle grid after shifting each turn
    vals = {x: [] for x in angles}
    for t in turns:
        f = _interp_circ(per_turn[t], 15, rate * (t - t0))
        for x in angles:
            vals[x].append(float(f(x)))
    mean = np.array([np.mean(vals[x]) for x in angles])
    cnt = np.array([len(vals[x]) for x in angles])
    sem = np.array([np.std(vals[x], ddof=1) / np.sqrt(len(vals[x])) if len(vals[x]) > 1 else 0.0
                    for x in angles])
    return mean, sem, cnt

def humidity_report(recs, extra, angles, mean):
    """RSSI against relative humidity (SHT31-D), for the steam test (8.6b).
    The reflector pattern is removed first: residual = RSSI - mean RSSI at that
    angle, so only changes that do not depend on the angle remain."""
    ang_mean = {int(x): m for x, m in zip(angles, mean)}
    rows = [(extra[k][0], extra[k][1], extra[k][2], extra[k][3], r - ang_mean[int(a_)])
            for k, (sw, a_, r) in recs.items() if k in extra and int(a_) in ang_mean]
    if len(rows) < 10:
        print("humidity: fewer than 10 lines with rh= (SHT31-D missing or old firmware)"); return
    rh = np.array([x[0] for x in rows]); res = np.array([x[4] for x in rows])
    heat = np.array([x[2] for x in rows])
    m = ~heat & np.isfinite(rh)
    if m.sum() >= 10 and np.ptp(rh[m]) > 1:
        slope, icpt = np.polyfit(rh[m], res[m], 1)
        r = np.corrcoef(rh[m], res[m])[0, 1]
        print(f"humidity: {m.sum()} cycles (heater off), RH {rh[m].min():.1f}..{rh[m].max():.1f} %, "
              f"RSSI residual vs RH: {slope:+.3f} dB per %RH, r = {r:+.2f}")
    else:
        print(f"humidity: RH range too small for a slope ({np.nanmin(rh):.1f}..{np.nanmax(rh):.1f} %)")
    print("label            cycles   RH %    T C   residual dB (mean +/- sem)  heater")
    for lab in dict.fromkeys(x[3] for x in rows):
        sel = [x for x in rows if x[3] == lab]
        rr = np.array([x[4] for x in sel])
        sem_ = rr.std(ddof=1) / np.sqrt(len(rr)) if len(rr) > 1 else 0.0
        print(f"{lab:16s} {len(sel):6d} {np.nanmean([x[0] for x in sel]):6.1f} "
              f"{np.nanmean([x[1] for x in sel]):6.1f}   {rr.mean():+6.2f} +/- {sem_:.2f}"
              f"            {sum(x[2] for x in sel)}")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('log', nargs='+', help='log/CSV files, globs or folders; merged, '
                    'each phase-2 cycle counted once (by its start time)')
    ap.add_argument('--csv')
    ap.add_argument('--label', help='only lines with this label= (phase 2)')
    ap.add_argument('--derotate', action='store_true',
                    help='open loop: estimate a constant angle drift per turn and undo it')
    ap.add_argument('--steps-per-turn', type=float, default=4076,
                    help='half steps per turn the firmware assumed (for the derotate report)')
    ap.add_argument('--humidity', action='store_true',
                    help='relate RSSI to the SHT31-D humidity (steam test), per label')
    ap.add_argument('--after', help='phase 2: only cycles after this local time, '
                    'e.g. "2026-12-13 22:55" (Europe/Stockholm)')
    a = ap.parse_args()

    min_ms = None
    if a.after:
        from datetime import datetime
        from zoneinfo import ZoneInfo
        t = datetime.strptime(a.after, '%Y-%m-%d %H:%M').replace(tzinfo=ZoneInfo('Europe/Stockholm'))
        min_ms = int(t.timestamp()) * 1000

    files = expand_paths(a.log)
    if not files:
        print("no files match", " ".join(a.log)); return
    print(f"files: {len(files)}" + (f" ({files[0]} .. {files[-1]})" if len(files) > 1 else f" ({files[0]})"))
    recs, drop = parse(files, a.label, min_ms)
    if not recs:
        print("no usable SWEEP lines in the log"); return

    # Coverage (phase 2): time span and gaps, from the cycle start times (UTC ms).
    meta = getattr(parse, 'meta', {})
    starts = sorted(k for k in recs if isinstance(k, int))
    if starts:
        from datetime import datetime
        from zoneinfo import ZoneInfo
        tz = ZoneInfo('Europe/Stockholm')
        t0 = datetime.fromtimestamp(starts[0] / 1000, tz)
        t1 = datetime.fromtimestamp(starts[-1] / 1000, tz)
        expected = 1 + sum(max(1, round((b - a_) / meta[a_][1])) for a_, b in zip(starts, starts[1:]))
        biggest = max((b - a_ for a_, b in zip(starts, starts[1:])), default=0)
        print(f"span : {t0:%Y-%m-%d %H:%M} .. {t1:%Y-%m-%d %H:%M}, "
              f"{len(starts)} cycles used of {expected} in the span; "
              f"largest gap {biggest / 60000:.1f} min")
        plans = {}
        for k in starts:
            _, cms, st, nt = meta[k]
            plans[(st, nt, cms)] = plans.get((st, nt, cms), 0) + 1
        for (st, nt, cms), n in sorted(plans.items(), key=lambda x: -x[1]):
            st_s = f"{st} deg" if st else "15 deg (pre-v8.10.10)"
            nt_s = f"{nt} beacons/angle" if nt else "4 s window"
            turn_s = (360 // st) * cms / 1000 if st else None
            print(f"plan : {st_s}, {nt_s}, cycle {cms / 1000:.1f} s"
                  + (f", one turn {turn_s:.1f} s" if turn_s else "") + f"  ({n} cycles)")
        if len(plans) > 1:
            print("NOTE: the log mixes several plans; turn-to-turn checks and --derotate assume one "
                  "(use --after or --label to pick one)")
    for why, n in sorted(drop.items(), key=lambda x: -x[1]):
        print(f"dropped: {n:5d}  {why}")

    # Average every valid cycle per angle (a turn need not be complete).
    by_angle, by_sweep = {}, {}
    for (sw, ang, r) in recs.values():
        by_angle.setdefault(ang, []).append(r)
        by_sweep.setdefault(sw, set()).add(ang)
    angles = np.array(sorted(by_angle))
    n_ang = len(angles)
    full = sum(1 for v in by_sweep.values() if len(v) == n_ang)
    mean = np.array([np.mean(by_angle[x]) for x in angles])
    cnt  = np.array([len(by_angle[x]) for x in angles])
    sem  = np.array([np.std(by_angle[x], ddof=1) / np.sqrt(len(by_angle[x]))
                     if len(by_angle[x]) > 1 else 0.0 for x in angles])
    print(f"turns parsed: {len(by_sweep)}, complete turns: {full}, "
          f"values per angle: {cnt.min()}..{cnt.max()} (all valid cycles are averaged)")

    # Angles of the turn that are missing or rare (e.g. cycles skipped by the board).
    present = {int(x): int(n) for x, n in zip(angles, cnt)}
    rare = [x for x in range(0, 360, int(min(np.diff(angles))) if len(angles) > 1 else 360)
            if present.get(x, 0) < 0.2 * cnt.max()]
    if rare:
        print(f"WARNING: angles missing or rare: {rare} (deg) - cycles skipped by the firmware?")

    # Does the pattern repeat from turn to turn? (No repeat = the plate did not
    # turn, or the reflector has no effect.) Uses angles present in most turns.
    per_turn = {}
    for (sw, ang, r) in recs.values():
        per_turn.setdefault(sw, {})[ang] = r
    common = [x for x in angles if cnt[list(angles).index(x)] >= 0.8 * cnt.max()]
    rows = [[d[x] for x in common] for d in per_turn.values() if all(x in d for x in common)]
    if len(rows) >= 3 and len(common) >= 6:
        M = np.array(rows); M = M - M.mean(axis=1, keepdims=True)
        C = np.corrcoef(M); iu = np.triu_indices(len(M), 1)
        rc = float(np.nanmean(C[iu]))                       # all pairs of turns
        rn = float(np.nanmean(np.diag(C, 1)))               # neighbouring turns
        if rc > 0.3:
            verdict = "pattern repeats"
        elif rn > 0.5:
            verdict = "pattern repeats but DRIFTS in angle: lost steps or wrong steps/turn, try --derotate"
        else:
            verdict = "NO repeat: is the plate turning?"
        print(f"turn-to-turn correlation: all pairs {rc:.2f}, neighbours {rn:.2f}, "
              f"{len(M)} turns ({verdict})")

    if a.derotate and len(per_turn) >= 3:
        mean, sem, cnt = derotate(per_turn, angles, a.steps_per_turn)

    pk = int(np.argmax(mean)); dp = int(np.argmin(mean))
    print(f"peak : {angles[pk]:3d} deg  {mean[pk]:+.2f} dBm")
    print(f"dip  : {angles[dp]:3d} deg  {mean[dp]:+.2f} dBm")
    print(f"peak-to-null (peak - deepest dip): {mean[pk]-mean[dp]:.2f} dB"
          "   (phase 1's 7.0 dB used this definition: strongest - weakest)")
    back = (float(angles[pk]) + 180.0) % 360.0
    xx = np.concatenate([angles - 360, angles, angles + 360]); yy = np.concatenate([mean, mean, mean])
    p_back = float(np.interp(back, xx, yy))
    print(f"front-to-back (peak vs peak+180 deg): {mean[pk]-p_back:.2f} dB"
          f"   (at {back:.0f} deg: {p_back:+.2f} dBm)")
    if a.humidity:
        humidity_report(recs, parse.extra, angles, mean)

    if HAVE_SCIPY:
        def gauss(x, A, mu, sig, C):
            d = (x - mu + 180.0) % 360.0 - 180.0          # wrap to +-180 deg
            return A*np.exp(-d**2/(2*sig**2)) + C
        p0 = [mean[pk]-mean.min(), float(angles[pk]), 40.0, float(mean.min())]
        try:
            popt, pcov = curve_fit(gauss, angles, mean, p0=p0,
                                   sigma=np.where(sem>0, sem, 0.5), absolute_sigma=True, maxfev=20000)
            perr = np.sqrt(np.diag(pcov))
            A, mu, sig, C = popt
            mu %= 360
            print(f"Gaussian fit:")
            print(f"  theta0 (direction) = {mu:.1f} +/- {perr[1]:.1f} deg")
            print(f"  sigma  (beam width)= {abs(sig):.1f} deg   (FWHM {2.355*abs(sig):.0f} deg)")
            print(f"  peak (A, lobe above floor) = {A:.2f} dB")
            print(f"  floor (C, leak + room)     = {C:.2f} dBm")
            print(f"  contrast peak/|floor|      = {abs(A/C):.3f}")
        except Exception as e:
            print("Gaussian fit failed:", e)

    if a.csv:
        import csv
        with open(a.csv, 'w', newline='') as f:
            w = csv.writer(f); w.writerow(['angle_deg','rssi_mean_dbm','sem_db','n_values'])
            for i, ang in enumerate(angles):
                w.writerow([ang, f"{mean[i]:.2f}", f"{sem[i]:.2f}", cnt[i]])
        print(f"wrote {a.csv}")

    # print the averaged curve for pasting / plotting
    print("\nangle,mean_dbm")
    for i, ang in enumerate(angles):
        print(f"{ang},{mean[i]:.2f}")

if __name__ == '__main__':
    main()
