"""Python mirror of Clockerator/ticks.cpp (3.4.0). Keep the two in step.

sim_audio.py  10 min of synthetic clock audio: a chime, clicks, lost audio, a stop
sim_long.py   26 h at tick level with hourly NTP points: rates and calibration
scen.py       hard cases (quiet, one-sided, out of beat, no clock, ...)
Run any of them with Python 3 + numpy.

Per-sample detector: integer arithmetic exactly as the C++ will do it.
Tracker / rate / calibration: doubles, as in the C++ (ESP8266 soft double).
"""
import math

FS_NOM = 10000.0          # audio rate (frames / 2)

# ---- detector constants (config.h) ----
TK_BLOCK = 20             # samples per floor update (2 ms)
TK_HIST = 64              # envelope history (power of 2)
TK_PEAK_N = 40            # samples after the trigger to find the peak (4 ms)
TK_REFRACT = 500          # samples (50 ms) before the next trigger
TK_DCLIP = 8191           # first-difference clip
TK_ABS_MIN_Q4 = 256       # |d| ~ 4 counts
TK_FLOOR_DOWN = 6         # >> : fall (64 blocks = 128 ms)
TK_FLOOR_UP = 9           # >> : slow rise (512 blocks = 1 s)


class Detector:
    """Per-sample tick candidate detector (mirrors ticksSample())."""

    def __init__(self, margin_db=6.0):
        self.set_margin(margin_db)
        self.idx = 0               # uint64 sample counter (incl. lost estimate)
        self.loss_seq = 0
        self.prev = 0
        self.env = 0               # Q4 energy envelope
        self.hist = [0] * TK_HIST
        self.blk_n = 0
        self.blk_sum = 0
        self.floor = 0             # Q4
        self.trig = 1 << 30        # floor * K, recomputed per block
        self.state = 0             # 0 idle, 1 measuring peak
        self.peak = 0
        self.peak_idx = 0
        self.left = 0
        self.trig_idx = -10 ** 9
        self.warm = 0
        self.cands = []            # (tQ8, peakQ4, floorQ4, loss_seq)
        self.valid_from = 0

    def set_margin(self, db):
        # energy ratio in Q4 (x16)
        self.k_q4 = int(round(16 * 10 ** (db / 10.0)))

    def lost(self, n):
        self.idx += n
        self.loss_seq += 1
        self.state = 0
        self.valid_from = self.idx

    def sample(self, a):
        d = a - self.prev
        self.prev = a
        if d > TK_DCLIP:
            d = TK_DCLIP
        elif d < -TK_DCLIP:
            d = -TK_DCLIP
        e = d * d                                   # <= 2^26
        self.env += (((e << 4) - self.env) >> 3)    # Q4, tau 8 samples (int32 arithmetic shift)
        env = self.env
        i = self.idx
        self.hist[i & (TK_HIST - 1)] = env

        self.blk_sum += e
        self.blk_n += 1
        if self.blk_n >= TK_BLOCK:
            bm = (self.blk_sum // TK_BLOCK) << 4
            self.blk_sum = 0
            self.blk_n = 0
            if self.warm < 250:                       # first 0.5 s: follow both ways
                self.warm += 1
                self.floor += (bm - self.floor) >> 2
            elif bm < self.floor:
                self.floor -= (self.floor - bm) >> TK_FLOOR_DOWN
            else:
                self.floor += (bm - self.floor) >> TK_FLOOR_UP
                if bm > self.floor and (bm - self.floor) >> TK_FLOOR_UP == 0:
                    self.floor += 1
            t = (self.floor * self.k_q4) >> 4
            self.trig = t if t < 0x7FFFFFFF else 0x7FFFFFFF

        if self.state == 0:
            if (self.warm >= 250 and env > self.trig and env > TK_ABS_MIN_Q4
                    and i - self.trig_idx >= TK_REFRACT):
                self.state = 1
                self.trig_idx = i
                self.peak = env
                self.peak_idx = i
                self.left = TK_PEAK_N
        else:
            if env > self.peak:
                self.peak = env
                self.peak_idx = i
            self.left -= 1
            if self.left == 0:
                self.state = 0
                half = self.peak >> 1
                k = self.peak_idx
                lo = max(i - (TK_HIST - 2), self.valid_from + 1)
                while k > lo and self.hist[(k - 1) & (TK_HIST - 1)] >= half:
                    k -= 1
                e0 = self.hist[(k - 1) & (TK_HIST - 1)]
                e1 = self.hist[k & (TK_HIST - 1)]
                if e1 > e0 and k > lo:
                    frac = ((half - e0) << 8) // (e1 - e0)
                    if frac > 255:
                        frac = 255
                    tq8 = ((k - 1) << 8) + frac
                else:
                    tq8 = k << 8
                self.cands.append((tq8, self.peak, self.floor, self.loss_seq))
        self.idx += 1


# ---- tracker constants ----
BEAT_MIN = 0.25
BEAT_MAX = 2.0
SEARCH_N = 32
STOP_S = 10.0
COAST_S = 120.0

ST_OFF, ST_SEARCH, ST_LOCK, ST_STOPPED = 0, 1, 2, 3


class Bucket:
    def __init__(self):
        self.cnt = [0, 0]
        self.sum_n = [0.0, 0.0]
        self.sum_phi = [0.0, 0.0]
        self.sum_nn = [0.0, 0.0]
        self.sum_np = [0.0, 0.0]
        self.na = 0; self.sa = 0.0; self.sa2 = 0.0
        self.nb = 0; self.sb = 0.0; self.sb2 = 0.0
        self.miss_q = 0; self.miss_m = 0
        self.sum_db = 0.0; self.n_db = 0


class Tracker:
    k_lin = 10 ** 0.6          # detector margin (energy ratio), set by the sim

    def __init__(self, beat_nom=1.0, fs_nom=FS_NOM):
        self.fs_nom = fs_nom
        self.beat_nom = beat_nom
        self.eps = 0.0                 # board clock error (fs_true = fs_nom*(1+eps))
        self.reset(ST_SEARCH)
        self.events = []               # (now_s, text)
        self.rows = []                 # minute rows
        self.seg = 0

    # ---------------------------------------------------------------
    def reset(self, st):
        self.st = st
        self.search = []               # (t samples float, peak)
        self.corr = 0.0
        self.search_seq = 0
        self.last_slope = None
        self.plot = []
        self.rows_dummy = None
        self.gate_c = []               # candidates in the current gate

    def fs_true(self):
        return self.fs_nom * (1.0 + self.eps)

    def log(self, now, text):
        self.events.append((now / self.fs_nom, text))

    # ---------------------------------------------------------------
    def feed(self, cand):
        tq8, peak, floor, lseq = cand
        t = tq8 / 256.0 + self.corr
        if self.st in (ST_SEARCH, ST_STOPPED):
            if lseq != self.search_seq:          # time base jumped: start over
                self.search = []
                self.search_seq = lseq
            self.search_add(t, peak, floor, lseq)
        elif self.st == ST_LOCK:
            self.gate_c.append((t, peak, floor, lseq))

    # ---------------------------------------------------------------
    def search_add(self, t, peak, floor, lseq):
        s = self.search
        s.append((t, peak, floor))
        pn = self.beat_nom * self.fs_nom
        lim = 4.6 * 2 * pn
        while s and t - s[0][0] > lim:
            s.pop(0)
        if len(s) > SEARCH_N:
            s.pop(0)
        for j in range(len(s) - 2, -1, -1):
            dt = t - s[j][0]
            q = dt / pn
            if q > 2.3:
                break
            if abs(q - 1.0) <= 0.15:
                kind = 1                      # every beat
            elif abs(q - 2.0) <= 0.3:
                kind = 2                      # a full period (tick to tick)
            else:
                continue
            tol = 0.002 * self.fs_nom + 0.003 * dt
            need = 6 if kind == 1 else 5
            if not self.chain(t, dt, tol, need, peak, s[j][1], kind):
                continue
            if kind == 1:
                self.one = False
                self.lock(t, dt, dt, peak, floor, lseq)
                return
            # tick-to-tick chain: look for the tocks in between
            f = self.mid(t, dt, tol)
            if f is not None:
                self.one = False
                self.lock(t, f * dt, dt - f * dt, peak, floor, lseq)
            else:
                self.one = True
                self.lock(t, dt, dt, peak, floor, lseq)
            return

    @staticmethod
    def similar3(p, refs):
        return any(p * 3 > q and q * 3 > p for q in refs)

    @staticmethod
    def similar(p, q):
        return p * 5 > q * 2 and q * 5 > p * 2          # within 2.5x (4 dB)

    def chain(self, t, dt, tol, need, pk0, pk1, kind):
        for k in range(2, need):
            c = self.near(t - k * dt, tol)
            if c is None:
                return False
            ref = pk0 if (kind == 2 or k % 2 == 0) else pk1
            if not self.similar(c[1], ref):
                return False
        return True

    def mid(self, t, dt, tol):
        lo = t - dt
        for (tt, pk, fl) in self.search:
            f = (tt - lo) / dt
            if not (0.25 <= f <= 0.75):
                continue
            a = self.near(tt - dt, tol)
            b = self.near(tt - 2 * dt, tol)
            if a is not None and b is not None and self.similar(a[1], pk) and self.similar(b[1], pk):
                return f
        return None

    def near(self, t, tol):
        best = None
        for c in self.search:
            if abs(c[0] - t) <= tol and (best is None or abs(c[0] - t) < abs(best[0] - t)):
                best = c
        return best

    # ---------------------------------------------------------------
    def lock(self, t, a, b, peak, floor, lseq):
        was_stopped = self.st == ST_STOPPED
        self.st = ST_LOCK
        self.seg += 1
        self.search = []
        self.a = a; self.b = b
        self.t_last = t
        self.last_acc = 0
        self.t_ref = t
        mult = 2.0 if self.one else 1.0
        self.pnom0 = self.beat_nom * mult * self.fs_nom
        self.sigma = 0.004 * self.fs_nom
        self.acc_n = 0
        self.pk = [float(peak), float(peak)]
        self.miss_run_q = 0
        self.strays = 0
        self.p_long = None
        self.coast = 0
        self.anchor_seq = lseq
        self.gate_c = []
        self.n_next = 1
        self.recent = [(0, t)]
        self.t_pred = t + a
        self.bucket = Bucket()
        self.bucket_end = None
        self.mins = []
        self.anchors = []
        self.plot = []
        self.add_beat(0, t, None, peak, floor)
        self.confirmed = False
        self.was_stopped = was_stopped
        self.tries = 1

    def par(self, n):
        return 0 if self.one else (n & 1)

    def beat_s(self):
        return (self.a + self.b) / 2.0 / self.fs_true() / (2.0 if self.one else 1.0)

    def gate(self, det):
        g = 3.0 * self.sigma + 0.002 * self.fs_nom
        g = min(max(g, 0.004 * self.fs_nom), 0.025 * self.fs_nom)
        g += min(self.coast * 0.00005, 0.005) * self.fs_nom
        return g

    # ---------------------------------------------------------------
    def update(self, now_q8, det):
        """Finalize beats whose gate has closed. now_q8 = detector idx << 8."""
        if self.st != ST_LOCK:
            return
        while self.st == ST_LOCK:
            now = now_q8 / 256.0 + self.corr
            g = self.gate(det)
            if now < self.t_pred + g + 0.006 * self.fs_nom:
                break
            n = self.n_next
            best = None
            p = self.par(n)
            heard = False
            best_s = 0.0
            for c in self.gate_c:
                if abs(c[0] - self.t_pred) > g:
                    if c[0] < self.t_pred and self.similar3(c[1], self.pk):
                        self.strays += 1
                    continue
                heard = True
                # heard over a loud background (a chime): could not be a tick
                if c[2] * self.k_lin * 2 > self.pk[p]:
                    continue
                # while coasting, a stray click must not set the phase
                if self.coast and not self.similar3(c[1], [self.pk[p]]):
                    continue
                # nearest to the expected time, tick-like loudness preferred
                s = abs(c[0] - self.t_pred) / g + 0.25 * abs(math.log(max(c[1], 1) / self.pk[p]))
                if best is None or s < best_s:
                    best, best_s = c, s
            self.gate_c = [c for c in self.gate_c if c[0] > self.t_pred + g]
            if best is not None:
                t, pk, fl, lseq = best
                r = t - self.t_pred
                iv = None
                if lseq != self.anchor_seq:
                    # first beat after lost audio: the sample count is exact
                    # (DMA buffers are counted), so only the interval across
                    # the gap is left out.
                    self.anchor_seq = lseq
                else:
                    self.sigma += (1.25 * abs(r) - self.sigma) / 16.0
                    if self.last_acc == n - 1:
                        iv = t - self.t_last
                        w = 4.0 if self.acc_n < 16 else 16.0
                        if self.par(n - 1) == 0:
                            self.a += (iv - self.a) / w
                        else:
                            self.b += (iv - self.b) / w
                        if self.one:
                            self.b = self.a
                self.add_beat(n, t, iv, pk, fl)
                p = self.par(n)
                self.pk[p] += (pk - self.pk[p]) / 8.0
                self.t_last = t
                self.last_acc = n
                self.recent.append((n, t))
                if len(self.recent) > 4:
                    self.recent.pop(0)
                self.acc_n += 1
                self.miss_run_q = 0
                self.strays = 0
                self.coast = 0
                if not self.confirmed and self.acc_n >= 12:
                    if self.acc_n * 10 >= 7 * (n + 1) and self.sigma <= 0.005 * self.fs_nom:
                        self.confirmed = True
                        self.log(now, ('clock_started' if self.was_stopped else 'ticks_found')
                                 + ' beat %.4f s%s' % (self.beat_s(), ' one-sided' if self.one else ''))
                    else:
                        self.unlock(now)
                        return
            else:
                masked = heard or det.loss_seq != self.anchor_seq or det.trig * 2 > self.pk[p]
                if masked:
                    self.bucket.miss_m += 1
                else:
                    self.bucket.miss_q += 1
                    self.miss_run_q += 1
                self.coast += 1
                self.t_last = self.t_pred
                self.plot.append((n, p, None))
                if not self.confirmed and n >= 40:
                    self.unlock(now)
                    return
                if self.miss_run_q * self.beat_s() >= STOP_S:
                    if self.confirmed and self.strays * 2 < self.miss_run_q:
                        self.stop(now, ST_STOPPED)
                    elif self.confirmed:
                        self.stop(now, ST_SEARCH)     # still ticking, lost the beat
                    else:
                        self.unlock(now)
                    return
                if self.coast * self.beat_s() >= COAST_S:
                    self.stop(now, ST_SEARCH)
                    return
            self.n_next = n + 1
            self.t_pred = self.predict(n + 1)
            self.minute_tick(now)

    def unlock(self, now):
        """A lock that never confirmed: back to searching, nothing logged."""
        self.st = ST_STOPPED if self.was_stopped else ST_SEARCH
        self.search = []
        self.seg -= 1

    def span(self, n0, k):
        """Time of k beats starting at beat n0."""
        if self.coast and self.p_long is not None:
            d = (self.a - self.b) / 2.0
            a, b = self.p_long + d, self.p_long - d      # coasting: long-term period
        else:
            a, b = self.a, self.b
        if self.one:
            return k * a
        if self.par(n0) == 0:
            return ((k + 1) // 2) * a + (k // 2) * b
        return ((k + 1) // 2) * b + (k // 2) * a

    def predict(self, n):
        # average of the last few accepted beats, so one bad pick moves it little
        h = self.recent
        return sum(t + self.span(m, n - m) for (m, t) in h) / len(h)

    def stop(self, now, st):
        if st == ST_STOPPED:
            last = self.t_last_acc_time()
            self.log(now, 'clock_stopped last tick %.1f s' % (last / self.fs_nom))
        else:
            self.log(now, 'ticks_lost')
        self.close_bucket(now)
        self.st = st
        self.search = []

    def t_last_acc_time(self):
        return self.t_ref + self.last_acc * self.pnom0 + self.last_phi

    # ---------------------------------------------------------------
    def add_beat(self, n, t, iv, pk, fl):
        phi = t - (self.t_ref + n * self.pnom0)
        self.last_phi = phi
        p = self.par(n)
        b = self.bucket
        b.cnt[p] += 1
        b.sum_n[p] += n
        b.sum_phi[p] += phi
        b.sum_nn[p] += float(n) * n
        b.sum_np[p] += n * phi
        if fl > 0:
            b.sum_db += 10 * math.log10(max(pk, 1) / fl)
            b.n_db += 1
        if iv is not None:
            if self.par(n - 1) == 0:
                b.na += 1; b.sa += iv; b.sa2 += iv * iv
            else:
                b.nb += 1; b.sb += iv; b.sb2 += iv * iv
        self.plot.append((n, p, phi))
        if self.bucket_end is None:
            self.bucket_end = t + 60 * self.fs_nom

    def minute_tick(self, now):
        if self.bucket_end is not None and now >= self.bucket_end:
            self.close_bucket(now)
            self.bucket_end += 60 * self.fs_nom

    def close_bucket(self, now):
        b = self.bucket
        self.bucket = Bucket()
        tot = b.cnt[0] + b.cnt[1]
        if self.one:
            ok = b.cnt[0] >= 10
            nbar = b.sum_n[0] / b.cnt[0] if ok else 0
            phibar = b.sum_phi[0] / b.cnt[0] if ok else 0
        else:
            ok = b.cnt[0] >= 5 and b.cnt[1] >= 5
            if ok:
                nbar = (b.sum_n[0] / b.cnt[0] + b.sum_n[1] / b.cnt[1]) / 2
                phibar = (b.sum_phi[0] / b.cnt[0] + b.sum_phi[1] / b.cnt[1]) / 2
        m = dict(ok=ok, beats=tot, miss=b.miss_q + b.miss_m, now=now,
                 sums=(list(b.cnt), list(b.sum_n), list(b.sum_phi), list(b.sum_nn), list(b.sum_np)))
        if ok:
            m.update(n=nbar, phi=phibar)
            self.mins.append(m)
            if len(self.mins) > 12:
                self.mins.pop(0)
            if not self.anchors or nbar - self.anchors[-1]['n'] >= 3600 / (self.pnom0 / self.fs_nom) - 1:
                self.anchors.append(m)
                if len(self.anchors) > 25:
                    self.anchors.pop(0)
        fs = self.fs_true()
        diff = None
        if b.na >= 5 and b.nb >= 5:
            diff = (b.sa / b.na - b.sb / b.nb) / fs * 1000
        m['diff_ms'] = diff
        m['rate'] = self.rate10()
        if self.last_slope is not None:
            self.p_long = self.pnom0 + self.last_slope
        m['gain'] = self.gain()
        self.rows.append(m)

    # ---------------------------------------------------------------
    def slope_to_rate(self, s):
        # s = d(phi)/d(n) in nominal samples per beat
        p_s = self.pnom0 + s
        p_sec = p_s / self.fs_true()
        pnom_sec = self.pnom0 / self.fs_nom
        return 86400.0 * (pnom_sec - p_sec) / p_sec

    def rate10(self):
        # least squares over every beat of the last 10 minutes: common slope,
        # one intercept per parity (tick and tock sit at different offsets)
        pts = self.mins[-10:]
        if len(pts) < 3:
            return None
        sxx = sxy = 0.0
        tot = 0
        for p in (0, 1):
            c = sum(m['sums'][0][p] for m in pts)
            if c < 2:
                continue
            sn = sum(m['sums'][1][p] for m in pts)
            sp = sum(m['sums'][2][p] for m in pts)
            snn = sum(m['sums'][3][p] for m in pts)
            snp = sum(m['sums'][4][p] for m in pts)
            sxx += snn - sn * sn / c
            sxy += snp - sn * sp / c
            tot += c
        if tot < 100 or sxx <= 0:
            return None
        self.last_slope = sxy / sxx
        return self.slope_to_rate(sxy / sxx)

    def rate24(self):
        if not self.anchors or not self.mins:
            return None
        last = self.mins[-1]
        per_day = 86400 / (self.pnom0 / self.fs_nom)
        a0 = None
        for a in self.anchors:
            if last['n'] - a['n'] <= per_day * 1.01:
                a0 = a
                break
        if a0 is None or last['n'] - a0['n'] < 0.5 * 3600 / (self.pnom0 / self.fs_nom):
            return None
        return self.slope_to_rate((last['phi'] - a0['phi']) / (last['n'] - a0['n']))

    def gain(self):
        if not self.mins:
            return None
        m = self.mins[-1]
        pnom_sec = self.pnom0 / self.fs_nom
        return m['n'] * pnom_sec * self.eps / (1 + self.eps) - m['phi'] / self.fs_true()


class Calib:
    """Board clock vs NTP (mirrors ticksTimeSynced())."""

    def __init__(self):
        self.pts = []            # (samples, epoch_us)

    def sync(self, samples, epoch_us):
        if self.pts and epoch_us - self.pts[-1][1] < 1800e6:
            return                  # keep points >= 30 min apart
        self.pts.append((samples, epoch_us))
        if len(self.pts) > 25:
            self.pts.pop(0)

    def eps(self, fs_nom=FS_NOM):
        if len(self.pts) < 2:
            return None, 0.0
        # least squares samples = fs * t + c (t relative to the first point)
        t0 = self.pts[0][1]
        s0 = self.pts[0][0]
        xs = [(p[1] - t0) / 1e6 for p in self.pts]
        ys = [p[0] - s0 for p in self.pts]
        span = xs[-1] - xs[0]
        if span < 2 * 3600:
            return None, span / 3600
        k = len(xs)
        mx = sum(xs) / k; my = sum(ys) / k
        sxx = sum((x - mx) ** 2 for x in xs)
        sxy = sum((x - mx) * (y - my) for x, y in zip(xs, ys))
        fs = sxy / sxx
        return fs / fs_nom - 1.0, span / 3600
