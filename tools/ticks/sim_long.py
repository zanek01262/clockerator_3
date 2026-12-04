"""Event-level long run: tracker + rates + NTP calibration over ~26 h."""
import sys, math
import numpy as np
sys.path.insert(0, '.')
from ticks_model import Tracker, Calib, ST_LOCK

class Det:            # stub with what Tracker.update() reads
    def __init__(self):
        self.loss_seq = 0
        self.trig = 100

def run(hours=26.0, eps=18e-6, gain_day=4.0, gain_wobble=1.0, diff_ms=10.0,
        noise_per_s=0.3, ntp_err_ms=20.0, seed=3):
    rng = np.random.default_rng(seed)
    fs = 10000.0
    fs_dev = fs * (1 + eps)
    trk = Tracker(1.0)
    cal = Calib()
    det = Det()
    dur = hours * 3600
    t = 0.5
    k = 0
    half = diff_ms / 2000
    cands = []
    # true tick times with a slowly varying rate (daily temperature cycle)
    while t < dur:
        g = gain_day + gain_wobble * math.sin(2 * math.pi * t / 86400)
        P = 86400.0 / (86400.0 + g)
        tj = t + (half if k & 1 else -half) + rng.normal(0, 0.0003) + 0.0008 * math.sin(2 * math.pi * k / 60)
        # chimes mask 30 s every 15 min; losses of 0.5 s every 2 h
        in_chime = (t % 900) < 30
        if not in_chime:
            cands.append((tj, 1000 if k & 1 else 1600))
        t += P; k += 1
    tn = 0.0
    while tn < dur:
        tn += rng.exponential(1 / noise_per_s)
        cands.append((tn, rng.uniform(100, 3000)))
    cands.sort()
    ntp_next = 60.0
    loss_next = 7200.0
    eps_used = []
    ci = 0
    step = 0.05
    tt = 0.0
    lost_total = 0
    while tt < dur:
        tt += step
        if tt >= loss_next:
            det.loss_seq += 1
            loss_next += 7200.0
            # candidates inside the 0.5 s loss vanish
            while ci < len(cands) and cands[ci][0] < tt + 0.5:
                ci += 1
            tt += 0.5
        while ci < len(cands) and cands[ci][0] <= tt:
            tc, pk = cands[ci]; ci += 1
            # device sample index (exact count incl. lost samples), CFD noise
            idx = tc * fs_dev + rng.normal(0, 0.5)
            trk.feed((int(idx * 256), pk, 50, det.loss_seq))
        det.trig = 5000 if (tt % 900) < 32 else 100     # a chime lifts the background
        trk.update(int(tt * fs_dev * 256), det)
        if tt >= ntp_next:
            ntp_next += 3600.0
            cal.sync(tt * fs_dev, (tt + rng.normal(0, ntp_err_ms / 1000)) * 1e6)
            e, span = cal.eps()
            if e is not None:
                trk.eps = e
                eps_used.append((tt / 3600, e * 1e6, span))
    print('events:', trk.events[:6], '... total', len(trk.events))
    print('calibration (h, ppm, span h):', [(round(a, 1), round(b, 2), round(c, 1)) for a, b, c in eps_used[::4]], ' truth %.1f ppm' % (eps * 1e6))
    print('rate10 %.3f rate24 %s  truth now %.3f (mean over day %.3f)' % (
        trk.rate10() or float('nan'), trk.rate24(),
        gain_day + gain_wobble * math.sin(2 * math.pi * dur / 86400), gain_day))
    rows = trk.rows
    print('gain since lock %.3f s; rows %d; diff %s' % (trk.gain(), len(rows), rows[-1]['diff_ms']))
    for h in (2, 6, 12, 18, 24, 25):
        i = int(h * 60)
        if i < len(rows):
            r = rows[i]
            print('  h%-3d rate10 %s gain %.3f' % (h, None if r['rate'] is None else round(r['rate'], 3), r['gain']))
    return trk

if __name__ == '__main__':
    run()
