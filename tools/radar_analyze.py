#!/usr/bin/env python3
"""radar_analyze.py - analyse a phase-1 radar SWEEP log.

Reads the serial log (SWEEP ... lines), averages RSSI per angle across turns,
fits a Gaussian lobe P(theta)=A*exp(-(theta-theta0)^2/2sigma^2)+C, and reports
the direction theta0 (+/- CI), beam width sigma, front-to-back and contrast.

Usage:  python radar_analyze.py <logfile> [--csv out.csv]
"""
import sys, re, argparse
import numpy as np
try:
    from scipy.optimize import curve_fit
    HAVE_SCIPY = True
except ImportError:
    HAVE_SCIPY = False

PAT = re.compile(r'SWEEP turn=(\d+) angle_deg=(\d+) rssi_dbm=(-?\d+) rssi_spread_db=([\d.]+)')

def parse(path):
    turns = {}  # turn -> {angle: rssi}
    for line in open(path, errors='ignore'):
        m = PAT.search(line)
        if m:
            t = int(m.group(1)); a = int(m.group(2)); r = int(m.group(3))
            turns.setdefault(t, {})[a] = r
    return turns

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('log')
    ap.add_argument('--csv')
    a = ap.parse_args()

    turns = parse(a.log)
    # keep only full turns (all angles present), to avoid aborted/reboot partials
    full = {t: d for t, d in turns.items() if len(d) >= 36}
    print(f"turns parsed: {len(turns)}, full turns used: {len(full)}")

    angles = np.array(sorted({ang for d in full.values() for ang in d}))
    stack = np.array([[d[ang] for ang in angles] for d in full.values()], float)  # [turn, angle]
    mean = stack.mean(axis=0)
    sem  = stack.std(axis=0, ddof=1) / np.sqrt(stack.shape[0]) if stack.shape[0] > 1 else np.zeros_like(mean)

    pk = int(np.argmax(mean)); dp = int(np.argmin(mean))
    print(f"peak : {angles[pk]:3d} deg  {mean[pk]:+.2f} dBm")
    print(f"dip  : {angles[dp]:3d} deg  {mean[dp]:+.2f} dBm")
    print(f"front-to-back (peak-dip): {mean[pk]-mean[dp]:.2f} dB")

    if HAVE_SCIPY:
        def gauss(x, A, mu, sig, C):
            return A*np.exp(-(x-mu)**2/(2*sig**2)) + C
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
            print(f"  A (reflector gain) = {A:.2f} dB")
            print(f"  C (leak+room base) = {C:.2f} dBm")
            print(f"  contrast A/|C|     = {abs(A/C):.3f}")
        except Exception as e:
            print("Gaussian fit failed:", e)

    if a.csv:
        import csv
        with open(a.csv, 'w', newline='') as f:
            w = csv.writer(f); w.writerow(['angle_deg','rssi_mean_dbm','sem_db','n_turns'])
            for i, ang in enumerate(angles):
                w.writerow([ang, f"{mean[i]:.2f}", f"{sem[i]:.2f}", stack.shape[0]])
        print(f"wrote {a.csv}")

    # print the averaged curve for pasting / plotting
    print("\nangle,mean_dbm")
    for i, ang in enumerate(angles):
        print(f"{ang},{mean[i]:.2f}")

if __name__ == '__main__':
    main()
