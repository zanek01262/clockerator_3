"""Audio-level test of the tick detector + tracker on synthetic clock audio."""
import sys, math, random, time
import numpy as np
sys.path.insert(0, __file__.rsplit('\\', 1)[0] if '\\' in __file__ else '.')
from ticks_model import Detector, Tracker, ST_LOCK, ST_STOPPED, ST_SEARCH

def run(seed=1, dur=600.0, eps=15e-6, gain_day=6.0, diff_ms=8.0, tick_amp=60.0,
        tock_amp=40.0, white=2.0, rumble=15.0, hum=10.0, chime_at=200.0,
        loss_at=150.0, loss_len=0.3, loss_err_ms=0.0, stop_at=400.0, resume_at=470.0,
        clicks_per_s=1/7., margin_db=6.0, jitter_ms=0.3, wheel_ms=0.8,
        one_sided=False, beat_nom=1.0, double_click=False, verbose=True):
    rng = np.random.default_rng(seed)
    random.seed(seed)
    fs = 10000.0
    fs_dev = fs * (1 + eps)            # device samples per true second
    n = int(dur * fs_dev)
    t = np.arange(n) / fs_dev          # true time of each device sample
    x = np.zeros(n)
    # background
    x += rng.normal(0, white, n)
    r = rng.normal(0, 1, n)
    # one-pole lowpass rumble ~ 80 Hz
    al = math.exp(-2 * math.pi * 80 / fs)
    from itertools import accumulate
    lp = np.empty(n); acc = 0.0
    for i in range(0, n, 100000):
        seg = r[i:i + 100000]
        out = np.empty(len(seg))
        for j, v in enumerate(seg):
            acc = al * acc + (1 - al) * v
            out[j] = acc
        lp[i:i + 100000] = out
    lp *= rumble / (lp.std() + 1e-9)
    x += lp
    x += hum * np.sin(2 * math.pi * 60 * t)

    P = beat_nom * 86400.0 / (86400.0 + gain_day)
    half = diff_ms / 2000.0
    truth = []                         # (true time, parity)
    tt = 0.3
    k = 0
    phase_shift = 0.0
    while tt < dur - 0.05:
        if stop_at is not None and stop_at <= tt < resume_at:
            tt += P; k += 1
            if tt >= resume_at:
                tt += 0.37 * P          # pendulum restarted at another phase
            continue
        par = k & 1
        tj = tt + (half if par else -half) + rng.normal(0, jitter_ms / 1000) \
            + wheel_ms / 1000 * math.sin(2 * math.pi * k / 60.0)
        if not (one_sided and par):
            truth.append((tj, par))
        tt += P; k += 1

    def burst(t0, amp, kind):
        i0 = int(math.ceil(t0 * fs_dev))
        i1 = min(n, i0 + int(0.04 * fs_dev))
        if i0 >= n: return
        tau = t[i0:i1] - t0
        if kind == 0:
            w = (np.exp(-tau / 0.0008) * np.sin(2 * math.pi * 3100 * tau)
                 + 0.7 * np.exp(-tau / 0.0015) * np.sin(2 * math.pi * 1900 * tau + 1)
                 + 0.5 * np.exp(-tau / 0.006) * np.sin(2 * math.pi * 700 * tau))
        elif kind == 1:
            w = (np.exp(-tau / 0.0007) * np.sin(2 * math.pi * 3500 * tau + 0.5)
                 + 0.6 * np.exp(-tau / 0.0018) * np.sin(2 * math.pi * 2200 * tau)
                 + 0.5 * np.exp(-tau / 0.006) * np.sin(2 * math.pi * 650 * tau))
        else:
            w = (np.exp(-tau / 0.002) * rng.normal(0, 1, len(tau)))
        x[i0:i1] += amp * w

    for (tj, par) in truth:
        a = (tock_amp if par else tick_amp) * (1 + rng.normal(0, 0.1))
        burst(tj, a, par)
        if double_click:
            burst(tj + 0.025, a * 0.5, par)
    # spurious clicks
    tc = 0.0
    nclick = 0
    while True:
        tc += rng.exponential(1 / clicks_per_s)
        if tc >= dur: break
        burst(tc, rng.uniform(10, 200), 2)
        nclick += 1
    # chime
    if chime_at is not None:
        for s in range(8):
            t0 = chime_at + 2 * s
            i0 = int(t0 * fs_dev)
            i1 = min(n, i0 + int(6 * fs_dev))
            tau = t[i0:i1] - t0
            env = 600 * np.exp(-tau / 1.5)
            x[i0:i1] += env * (np.sin(2 * math.pi * 523 * tau) + 0.5 * np.sin(2 * math.pi * 1250 * tau)
                               + 0.3 * np.sin(2 * math.pi * 2620 * tau))
    xi = np.clip(np.round(x), -32768, 32767).astype(np.int64).tolist()

    det = Detector(margin_db)
    trk = Tracker(beat_nom)
    trk.eps = eps
    loss_i0 = int(loss_at * fs_dev) if loss_at is not None else -1
    loss_n = int(loss_len * fs_dev)
    t0w = time.time()
    i = 0
    dev_of_true = {}
    while i < n:
        if i == loss_i0:
            est = loss_n + int(loss_err_ms / 1000 * fs)
            det.lost(est)
            i += loss_n
            continue
        det.sample(xi[i])
        i += 1
        if (i & 31) == 0:
            if det.cands:
                for c in det.cands:
                    trk.feed(c)
                det.cands = []
            trk.update(det.idx << 8, det)
    el = time.time() - t0w

    # ---- evaluation ----
    lock_beats = [p for p in trk.plot if p[2] is not None]
    rows = [r for r in trk.rows]
    if verbose:
        print('sim %.0f s in %.1f s; truth ticks %d, clicks %d' % (dur, el, len(truth), nclick))
        for e in trk.events:
            print('  event @%.1f s: %s' % e)
        print('  state', trk.st, 'seg', trk.seg)
        for r in rows:
            print('  min: beats %3d miss %2d ok=%s rate=%s diff=%s gain=%s' % (
                r['beats'], r['miss'], r['ok'],
                None if r['rate'] is None else '%+.2f' % r['rate'],
                None if r['diff_ms'] is None else '%+.2f' % r['diff_ms'],
                None if r['gain'] is None else '%+.4f' % r['gain']))
        if trk.st == ST_LOCK:
            print('  live: a %.3f ms b %.3f ms diff %.3f ms  beat %.6f s  sigma %.3f ms' % (
                trk.a / trk.fs_true() * 1000, trk.b / trk.fs_true() * 1000,
                (trk.a - trk.b) / trk.fs_true() * 1000, trk.beat_s(), trk.sigma / 10))
            print('  rate10 %s  rate24 %s  (truth gain %+.2f s/day)' % (trk.rate10(), trk.rate24(), gain_day))
    return trk

if __name__ == '__main__':
    run()
