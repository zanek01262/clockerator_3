/* =====================================================================
   ticks.cpp  —  The clock's ticking: rate, beat and stops (see ticks.h)
   ---------------------------------------------------------------------
   DETECTOR (per audio sample, inside soundService, integers only)
     d   = x - x[-1]                 first difference: clicks stand out,
                                     rumble and chime fundamentals don't
     e   = d^2, env = EMA(e) x16     energy envelope, ~0.8 ms
     floor: 2 ms block means, falls in ~0.13 s, rises in ~1 s
     candidate when env > floor * margin; its time is where env crossed
     HALF its peak (the 4 ms after the trigger), interpolated to 1/256
     sample — the same point on every tick whatever its loudness.
   TIME BASE
     The audio sample count, corrected for lost audio by soundService()
     (it counts the I2S DMA buffers, so the correction is exact). Its
     crystal error is measured against internet time (ticksTimeSynced).
   TRACKER (loop)
     search: a run of candidates evenly spaced by about the set beat (or
       twice it: tick-to-tock-to-tick), of similar loudness. 6 in a row
       (every beat) or 5 ticks + 3 tocks in between (a clock out of beat),
       or 5 ticks alone (only one of tick/tock is heard).
     lock: each beat is expected at the average prediction from the last
       4 heard beats; the candidate nearest that time (tick-like loudness
       preferred) inside a gate of ~3 sigma is the beat. Not heard: a
       chime or lost audio "masked" it, or it is a quiet miss. 10 s of
       quiet misses = the clock stopped; 2 min of misses = lost.
       12 beats heard with 70 % hit rate confirm a lock (only then is it
       logged), else back to searching.
     rates: every beat's offset from a perfect clock (phi) goes into a
       minute bucket. Rate = least-squares slope over the last 10 buckets
       (separate tick and tock offsets), and over up to 24 h from hourly
       anchors.
   Mirrored in Python (tools/ticks/ticks_model.py in the repository) and
   tested there on simulated clock audio: chimes, clicks, lost audio, stops,
   beat errors, 26 h runs. Change both together.
   ===================================================================== */
#include "ticks.h"
#include "config.h"
#include "settings.h"
#include "sound.h"
#include "sdcard.h"
#include <time.h>
#include <sys/time.h>

#define TK_M (TK_HIST - 1)

// =====================================================================
//  Detector  (soundService context)
// =====================================================================
static bool     d_on       = false;
static int64_t  d_idx      = 0;          // audio sample number (lost audio included)
static uint16_t d_lossSeq  = 0;
static int16_t  d_prev     = 0;
static int32_t  d_env      = 0;          // Q4
static int32_t  d_hist[TK_HIST];
static uint8_t  d_blkN     = 0;
static uint32_t d_blkSum   = 0;
static int32_t  d_floor    = 0;          // Q4
static int32_t  d_trig     = INT32_MAX;
static int32_t  d_kQ4      = 64;         // margin as an energy ratio x16
static uint8_t  d_state    = 0, d_left = 0;
static int32_t  d_peak     = 0;
static int64_t  d_peakIdx  = 0, d_trigIdx = -1000000, d_validFrom = 0;
static uint16_t d_warm     = 0;

struct Cand { int64_t tQ8; int32_t peak; int32_t floor; uint16_t lseq; };
static Cand     d_q[TK_CANDQ];
static uint8_t  d_qHead = 0, d_qTail = 0;
static uint32_t d_candN = 0;              // all candidates (diagnostics)

static void detReset() {
  d_prev = 0; d_env = 0; d_blkN = 0; d_blkSum = 0; d_floor = 0; d_trig = INT32_MAX;
  d_state = 0; d_warm = 0; d_trigIdx = d_idx - 1000000; d_validFrom = d_idx;
  d_qHead = d_qTail = 0;
}

void ticksJump(int32_t samples) {
  d_idx += samples;
  d_lossSeq++;
  d_state = 0;
  d_validFrom = d_idx;
}

void ticksSample(int16_t a) {
  if (!d_on) { d_idx++; return; }
  int32_t d = (int32_t)a - d_prev;
  d_prev = a;
  if (d > TK_DCLIP) d = TK_DCLIP; else if (d < -TK_DCLIP) d = -TK_DCLIP;
  int32_t e = d * d;                                   // <= 2^26
  d_env += ((e << 4) - d_env) >> 3;                    // Q4, ~8 samples
  int32_t env = d_env;
  int64_t i = d_idx;
  d_hist[i & TK_M] = env;

  d_blkSum += (uint32_t)e;
  if (++d_blkN >= TK_BLOCK) {
    int32_t bm = (int32_t)(d_blkSum / TK_BLOCK) << 4;
    d_blkSum = 0; d_blkN = 0;
    if (d_warm < 250) {                                // first 0.5 s: follow both ways
      d_warm++;
      d_floor += (bm - d_floor) >> 2;
    } else if (bm < d_floor) {
      d_floor -= (d_floor - bm) >> TK_FLOOR_DOWN;
    } else {
      d_floor += (bm - d_floor) >> TK_FLOOR_UP;
      if (bm > d_floor && ((bm - d_floor) >> TK_FLOOR_UP) == 0) d_floor++;
    }
    int64_t t = ((int64_t)d_floor * d_kQ4) >> 4;
    d_trig = t < INT32_MAX ? (int32_t)t : INT32_MAX;
  }

  if (d_state == 0) {
    if (d_warm >= 250 && env > d_trig && env > TK_ABS_MIN_Q4 && i - d_trigIdx >= TK_REFRACT) {
      d_state = 1; d_trigIdx = i; d_peak = env; d_peakIdx = i; d_left = TK_PEAK_N;
    }
  } else {
    if (env > d_peak) { d_peak = env; d_peakIdx = i; }
    if (--d_left == 0) {
      d_state = 0;
      // Half-peak crossing, walking back from the peak.
      int32_t half = d_peak >> 1;
      int64_t k  = d_peakIdx;
      int64_t lo = i - (TK_HIST - 2);
      if (lo < d_validFrom + 1) lo = d_validFrom + 1;
      while (k > lo && d_hist[(k - 1) & TK_M] >= half) k--;
      int32_t e0 = d_hist[(k - 1) & TK_M], e1 = d_hist[k & TK_M];
      int64_t tq8;
      if (e1 > e0 && k > lo) {
        int32_t frac = (int32_t)(((int64_t)(half - e0) << 8) / (e1 - e0));
        if (frac > 255) frac = 255;
        tq8 = ((k - 1) << 8) + frac;
      } else {
        tq8 = k << 8;
      }
      uint8_t next = (uint8_t)((d_qHead + 1) % TK_CANDQ);
      if (next != d_qTail) {
        d_q[d_qHead] = {tq8, d_peak, d_floor, d_lossSeq};
        d_qHead = next;
      } else {
        // loop() is held up (a long download): the beats meanwhile count as
        // masked, like lost audio, rather than as a clock that stopped.
        d_lossSeq++;
      }
      d_candN++;
    }
  }
  d_idx++;
}

// =====================================================================
//  Board clock vs internet time
// =====================================================================
// Points as offsets from the first one (24 h of frames and ms fit 32 bits).
struct CalPt { uint32_t frames; uint32_t ms; };
static CalPt    c_pts[TK_CAL_N];
static uint8_t  c_n = 0;
static uint64_t c_frames0 = 0;
static int64_t  c_ms0 = 0;
static double   c_liveEps = 0;  static float c_liveH = 0;
static uint32_t c_savedAt = 0;            // millis() of the last save (0 = none this boot)

static void calCompute() {
  c_liveH = 0;
  if (c_n < 2) return;
  double span = (c_pts[c_n - 1].ms - c_pts[0].ms) / 1000.0;
  c_liveH = (float)(span / 3600.0);
  if (span < TK_CAL_MIN_H * 3600.0) return;
  double mx = 0, my = 0;
  for (uint8_t i = 0; i < c_n; i++) { mx += c_pts[i].ms / 1000.0; my += (double)c_pts[i].frames; }
  mx /= c_n; my /= c_n;
  double sxx = 0, sxy = 0;
  for (uint8_t i = 0; i < c_n; i++) {
    double x = c_pts[i].ms / 1000.0 - mx;
    double y = (double)c_pts[i].frames - my;
    sxx += x * x; sxy += x * y;
  }
  if (sxx <= 0) return;
  double eps = (sxy / sxx) / (double)soundSampleRate() - 1.0;
  if (eps > 500e-6 || eps < -500e-6) return;           // not a crystal error: ignore
  c_liveEps = eps;
}

// The correction in use: this session's once it covers enough time, else
// the one saved from before, else none.
static double calEps(uint8_t* src = nullptr, float* hours = nullptr) {
  bool live = c_liveH >= TK_CAL_MIN_H && (c_liveH >= settings.tickCalH || c_liveH >= 12.0f);
  if (live) { if (src) *src = 1; if (hours) *hours = c_liveH; return c_liveEps; }
  if (settings.tickCalH > 0) { if (src) *src = 2; if (hours) *hours = settings.tickCalH; return settings.tickCalPpm * 1e-6; }
  if (src) *src = 0; if (hours) *hours = 0;
  return 0;
}

// The callback only sets a flag: it can run inside any yield(), and saving
// settings from there is not safe. Reading the time a little later costs
// nothing (gettimeofday runs on from the sync on the same crystal).
static bool c_syncPending = false;
void ticksTimeSynced() { c_syncPending = true; }

static void calSyncNow() {
  struct timeval tv;
  if (gettimeofday(&tv, nullptr) != 0 || (uint32_t)tv.tv_sec < NTP_MIN_EPOCH) return;
  int64_t ms = (int64_t)tv.tv_sec * 1000LL + tv.tv_usec / 1000;
  uint64_t fr = soundCapturedFrames();
  if (fr == 0) return;                                 // mic not running
  if (c_n) {
    int64_t dms = ms - c_ms0, dfr = (int64_t)(fr - c_frames0);
    // Time stepped back, or the offsets would no longer fit: start over.
    if (dms < (int64_t)c_pts[c_n - 1].ms || fr < c_frames0 || dms > 0x7FFFFFFFLL || dfr > 0x7FFFFFFFLL) c_n = 0;
    else if (dms - c_pts[c_n - 1].ms < (int64_t)TK_CAL_GAP_MIN * 60000LL) return;
  }
  if (c_n >= TK_CAL_N) {                               // drop the oldest, re-base on the next
    CalPt b = c_pts[1];
    for (uint8_t i = 1; i < c_n; i++) c_pts[i - 1] = {c_pts[i].frames - b.frames, c_pts[i].ms - b.ms};
    c_frames0 += b.frames; c_ms0 += b.ms;
    c_n--;
  }
  if (c_n == 0) { c_frames0 = fr; c_ms0 = ms; }
  c_pts[c_n++] = {(uint32_t)(fr - c_frames0), (uint32_t)(ms - c_ms0)};
  calCompute();
  // Keep a good measurement for the next boot (at most every 6 h).
  if (c_liveH >= 6.0f && (c_liveH >= settings.tickCalH || c_savedAt == 0) &&
      (c_savedAt == 0 || millis() - c_savedAt >= 6UL * 3600000UL)) {
    settings.tickCalPpm = (float)(c_liveEps * 1e6);
    settings.tickCalH   = c_liveH;
    c_savedAt = millis() | 1;
    saveSettings();
  }
}

// =====================================================================
//  Tracker  (loop context; allocated while ticks are on)
// =====================================================================
struct SItem { int64_t tQ8; int32_t pk; int32_t fl; };
struct GItem { double t; float pk; float fl; uint16_t lseq; };
struct Bucket {
  uint16_t cnt[2]; double sn[2], sp[2], snn[2], snp[2];
  uint16_t na, nb; double sa, sa2, sb, sb2;
  uint16_t missQ, missM; float sumDb; uint16_t nDb;
};
struct MinSum { uint16_t cnt[2]; double sn[2], sp[2], snn[2], snp[2]; };
struct Anchor { double n, phi; };

struct Trk {
  SItem   s[TK_SEARCH_N]; uint8_t sN; uint16_t sSeq;
  bool    one, confirmed, wasStopped;
  double  a, b, tRef, pnom0, sigma, tPred, tLast, pLong, lastSlope; bool hasPLong, hasSlope;
  float   pk[2];
  int32_t nNext, lastAcc; uint32_t accN;
  uint16_t missRunQ, strays, coast, anchorSeq;
  int32_t recN[4]; double recT[4]; uint8_t recCnt, recHead;
  GItem   g[TK_GATE_N]; uint8_t gN;
  double  bucketEnd; bool bucketSet;
  Bucket  cur;
  MinSum  mins[TK_MINS]; uint8_t minsN, minsHead;
  double  lastN, lastPhi; bool haveLast;
  Anchor  anc[TK_ANCHORS]; uint8_t ancN, ancHead;
  float   rate, rate24, rate24H, gain, spread, tickDb, diffMin; uint8_t rateMin;
  uint32_t lockMs;
  int32_t plot[TK_PLOT_N];                 // 0.01 ms << 1 | parity; INT32_MIN = not heard
};

static Trk*     t_ = nullptr;
static uint8_t  t_state = TK_OFF;
static uint32_t t_seg = 0, t_plotSeq = 0;
static uint16_t t_plotN = 0;
static uint32_t t_sinceEpoch = 0;
static uint16_t t_missMin = 0;
static float    t_cps = 0, t_loud = NAN;
static uint32_t t_cpsAt = 0, t_cpsN = 0, t_loudAt = 0;
static uint32_t t_jumps = 0;
static uint16_t t_lossSeen = 0;

// Minute rows for the SD card.
static TickRow  r_q[TK_ROWQ];
static uint8_t  r_head = 0, r_tail = 0;

static double fsNom()  { return (double)soundAudioRate(); }
static double fsTrue() { return fsNom() * (1.0 + calEps()); }

static uint8_t par(int32_t n) { return t_->one ? 0 : (uint8_t)(n & 1); }

static bool similar(int32_t p, int32_t q) { return (int64_t)p * 5 > (int64_t)q * 2 && (int64_t)q * 5 > (int64_t)p * 2; }
static bool similar3(float p, float q)    { return p * 3 > q && q * 3 > p; }

static void logSys(const char* ev, const char* detail) { sdQueueSystem(ev, detail); }

static void nowHms(char* b, size_t n, int32_t agoMs) {
  b[0] = '\0';
  time_t now = time(nullptr);
  if ((uint32_t)now < NTP_MIN_EPOCH) return;
  now -= agoMs / 1000;
  struct tm tmv;
  localtime_r(&now, &tmv);
  strftime(b, n, "%H:%M:%S", &tmv);
}

// ---------------------------------------------------------------------
static const SItem* searchNear(int64_t tQ8, int64_t tolQ8) {
  const SItem* best = nullptr; int64_t bd = 0;
  for (uint8_t i = 0; i < t_->sN; i++) {
    int64_t d = t_->s[i].tQ8 - tQ8; if (d < 0) d = -d;
    if (d <= tolQ8 && (!best || d < bd)) { best = &t_->s[i]; bd = d; }
  }
  return best;
}

static bool searchChain(int64_t t, int64_t dt, int64_t tol, uint8_t need, int32_t pk0, int32_t pk1, uint8_t kind) {
  for (uint8_t k = 2; k < need; k++) {
    const SItem* c = searchNear(t - k * dt, tol);
    if (!c) return false;
    int32_t ref = (kind == 2 || (k & 1) == 0) ? pk0 : pk1;
    if (!similar(c->pk, ref)) return false;
  }
  return true;
}

// Tocks between the ticks of a tick-to-tick run: where in the period.
static bool searchMid(int64_t t, int64_t dt, int64_t tol, double* f) {
  int64_t lo = t - dt;
  for (uint8_t i = 0; i < t_->sN; i++) {
    const SItem& c = t_->s[i];
    double fr = (double)(c.tQ8 - lo) / (double)dt;
    if (fr < 0.25 || fr > 0.75) continue;
    const SItem* x = searchNear(c.tQ8 - dt, tol);
    const SItem* y = searchNear(c.tQ8 - 2 * dt, tol);
    if (x && y && similar(x->pk, c.pk) && similar(y->pk, c.pk)) { *f = fr; return true; }
  }
  return false;
}

static void addBeat(int32_t n, double t, bool hasIv, double iv, float pk, float fl);
static void lockOn(double t, double a, double b, float pk, float fl, uint16_t lseq);

static void searchAdd(const Cand& c) {
  Trk& T = *t_;
  if (c.lseq != T.sSeq) { T.sN = 0; T.sSeq = c.lseq; }     // time base jumped
  int64_t pnQ8 = (int64_t)(settings.tickBeat * fsNom() * 256.0);
  int64_t lim  = pnQ8 * 92 / 10;                            // ~4.6 periods
  uint8_t drop = 0;
  while (drop < T.sN && c.tQ8 - T.s[drop].tQ8 > lim) drop++;
  if (T.sN >= TK_SEARCH_N && drop == 0) drop = 1;
  if (drop) { memmove(T.s, T.s + drop, sizeof(SItem) * (T.sN - drop)); T.sN -= drop; }
  T.s[T.sN++] = {c.tQ8, c.peak, c.floor};

  for (int j = (int)T.sN - 2; j >= 0; j--) {
    int64_t dt = c.tQ8 - T.s[j].tQ8;
    if (dt * 10 > pnQ8 * 23) break;                          // > 2.3 beats
    uint8_t kind;
    if (dt * 100 >= pnQ8 * 85 && dt * 100 <= pnQ8 * 115)      kind = 1;   // every beat
    else if (dt * 10 >= pnQ8 * 17 && dt * 10 <= pnQ8 * 23)    kind = 2;   // tick to tick
    else continue;
    int64_t tol = (int64_t)(0.002 * fsNom() * 256.0) + dt * 3 / 1000;
    uint8_t need = kind == 1 ? 6 : 5;
    if (!searchChain(c.tQ8, dt, tol, need, c.peak, T.s[j].pk, kind)) continue;
    double t = (double)c.tQ8 / 256.0, d = (double)dt / 256.0, f;
    if (kind == 1) {
      T.one = false;
      lockOn(t, d, d, (float)c.peak, (float)c.floor, c.lseq);
    } else if (searchMid(c.tQ8, dt, tol, &f)) {
      T.one = false;
      lockOn(t, f * d, d - f * d, (float)c.peak, (float)c.floor, c.lseq);
    } else {
      T.one = true;
      lockOn(t, d, d, (float)c.peak, (float)c.floor, c.lseq);
    }
    return;
  }
}

// ---------------------------------------------------------------------
static void lockOn(double t, double a, double b, float pk, float fl, uint16_t lseq) {
  Trk& T = *t_;
  T.wasStopped = (t_state == TK_STOPPED);
  t_state = TK_LOCKING;
  t_seg++;
  T.sN = 0;
  T.a = a; T.b = b;
  T.tLast = t; T.lastAcc = 0; T.tRef = t;
  T.pnom0 = settings.tickBeat * (T.one ? 2.0 : 1.0) * fsNom();
  T.sigma = 0.004 * fsNom();
  T.accN = 0;
  T.pk[0] = T.pk[1] = pk;
  T.missRunQ = T.strays = T.coast = 0;
  T.hasPLong = T.hasSlope = false;
  T.anchorSeq = lseq;
  T.gN = 0;
  T.nNext = 1;
  T.recN[0] = 0; T.recT[0] = t; T.recCnt = 1; T.recHead = 1;
  T.tPred = t + a;
  memset(&T.cur, 0, sizeof(T.cur));
  T.bucketSet = false;
  T.minsN = T.minsHead = 0; T.ancN = T.ancHead = 0; T.haveLast = false;
  T.rate = T.rate24 = T.gain = T.spread = T.tickDb = T.diffMin = NAN; T.rateMin = 0; T.rate24H = 0;
  T.lockMs = millis();
  T.confirmed = false;
  t_plotN = 0;
  addBeat(0, t, false, 0, pk, fl);
}

static double beatS() {
  return (t_->a + t_->b) / 2.0 / fsTrue() / (t_->one ? 2.0 : 1.0);
}

static double spanOf(int32_t n0, int32_t k) {
  Trk& T = *t_;
  double a = T.a, b = T.b;
  if (T.coast && T.hasPLong) { double d = (T.a - T.b) / 2.0; a = T.pLong + d; b = T.pLong - d; }
  if (T.one) return k * a;
  int32_t na = (k + 1) / 2, nb = k / 2;
  return par(n0) == 0 ? na * a + nb * b : na * b + nb * a;
}

static double predict(int32_t n) {
  Trk& T = *t_;
  double s = 0;
  for (uint8_t i = 0; i < T.recCnt; i++) s += T.recT[i] + spanOf(T.recN[i], n - T.recN[i]);
  return s / T.recCnt;
}

static double gate() {
  Trk& T = *t_;
  double fs = fsNom();
  double g = 3.0 * T.sigma + 0.002 * fs;
  if (g < 0.004 * fs) g = 0.004 * fs;
  if (g > 0.025 * fs) g = 0.025 * fs;
  double c = T.coast * 0.00005; if (c > 0.005) c = 0.005;
  return g + c * fs;
}

static void plotPush(int32_t n, uint8_t p, bool heard, double t) {
  int32_t v = INT32_MIN;
  if (heard) {
    // Offset from a perfect clock, calibrated: elapsed time minus n beats.
    double ms = ((t - t_->tRef) / fsTrue() - n * (t_->pnom0 / fsNom())) * 1000.0;
    double q = ms * 100.0;
    if (q > 1.0e9) q = 1.0e9; else if (q < -1.0e9) q = -1.0e9;
    v = (int32_t)lround(q) * 2 + p;
  }
  t_->plot[t_plotSeq % TK_PLOT_N] = v;
  t_plotSeq++;
  if (t_plotN < TK_PLOT_N) t_plotN++;
}

static void addBeat(int32_t n, double t, bool hasIv, double iv, float pk, float fl) {
  Trk& T = *t_;
  double phi = t - (T.tRef + n * T.pnom0);
  uint8_t p = par(n);
  Bucket& b = T.cur;
  b.cnt[p]++; b.sn[p] += n; b.sp[p] += phi; b.snn[p] += (double)n * n; b.snp[p] += n * phi;
  if (fl > 0) { b.sumDb += 10.0f * log10f((pk > 1 ? pk : 1) / fl); b.nDb++; }
  if (hasIv) {
    if (par(n - 1) == 0) { b.na++; b.sa += iv; b.sa2 += iv * iv; }
    else                 { b.nb++; b.sb += iv; b.sb2 += iv * iv; }
  }
  plotPush(n, p, true, t);
  if (!T.bucketSet) { T.bucketEnd = t + 60.0 * fsNom(); T.bucketSet = true; }
}

static double slopeToRate(double s) {
  double pS = t_->pnom0 + s;
  double pSec = pS / fsTrue();
  double pnomSec = t_->pnom0 / fsNom();
  return 86400.0 * (pnomSec - pSec) / pSec;
}

static void computeRates() {
  Trk& T = *t_;
  T.rate = NAN; T.rateMin = 0;
  if (T.minsN >= 3) {
    double sxx = 0, sxy = 0; uint32_t tot = 0;
    for (uint8_t p = 0; p < 2; p++) {
      double c = 0, sn = 0, sp = 0, snn = 0, snp = 0;
      for (uint8_t i = 0; i < T.minsN; i++) {
        const MinSum& m = T.mins[i];
        c += m.cnt[p]; sn += m.sn[p]; sp += m.sp[p]; snn += m.snn[p]; snp += m.snp[p];
      }
      if (c < 2) continue;
      sxx += snn - sn * sn / c;
      sxy += snp - sn * sp / c;
      tot += (uint32_t)c;
    }
    if (tot >= 100 && sxx > 0) {
      T.lastSlope = sxy / sxx; T.hasSlope = true;
      T.rate = (float)slopeToRate(T.lastSlope);
      T.rateMin = T.minsN;
      T.pLong = T.pnom0 + T.lastSlope; T.hasPLong = true;
    }
  }
  // Up to 24 h: from the oldest hourly anchor still within a day.
  T.rate24 = NAN; T.rate24H = 0;
  if (T.ancN && T.haveLast) {
    double beatSec = T.pnom0 / fsNom();
    double perDay = 86400.0 / beatSec;
    for (uint8_t i = 0; i < T.ancN; i++) {
      const Anchor& a = T.anc[(T.ancHead + TK_ANCHORS - T.ancN + i) % TK_ANCHORS];
      double dn = T.lastN - a.n;
      if (dn > perDay * 1.01) continue;
      if (dn >= 0.5 * 3600.0 / beatSec) {
        T.rate24  = (float)slopeToRate((T.lastPhi - a.phi) / dn);
        T.rate24H = (float)(dn * beatSec / 3600.0);
      }
      break;
    }
  }
  // Seconds gained since the run began.
  if (T.haveLast) {
    double eps = calEps();
    double pnomSec = T.pnom0 / fsNom();
    T.gain = (float)(T.lastN * pnomSec * eps / (1.0 + eps) - T.lastPhi / fsTrue());
  }
}

static void closeBucket() {
  Trk& T = *t_;
  Bucket b = T.cur;
  memset(&T.cur, 0, sizeof(T.cur));
  uint16_t tot = b.cnt[0] + b.cnt[1];
  bool ok; double nbar = 0, phibar = 0;
  if (T.one) {
    ok = b.cnt[0] >= 10;
    if (ok) { nbar = b.sn[0] / b.cnt[0]; phibar = b.sp[0] / b.cnt[0]; }
  } else {
    ok = b.cnt[0] >= 5 && b.cnt[1] >= 5;
    if (ok) {
      nbar   = (b.sn[0] / b.cnt[0] + b.sn[1] / b.cnt[1]) / 2.0;
      phibar = (b.sp[0] / b.cnt[0] + b.sp[1] / b.cnt[1]) / 2.0;
    }
  }
  if (ok) {
    MinSum& m = T.mins[T.minsHead];
    for (uint8_t p = 0; p < 2; p++) {
      m.cnt[p] = b.cnt[p]; m.sn[p] = b.sn[p]; m.sp[p] = b.sp[p]; m.snn[p] = b.snn[p]; m.snp[p] = b.snp[p];
    }
    T.minsHead = (uint8_t)((T.minsHead + 1) % TK_MINS);
    if (T.minsN < TK_MINS) T.minsN++;
    T.lastN = nbar; T.lastPhi = phibar; T.haveLast = true;
    double perHour = 3600.0 / (T.pnom0 / fsNom());
    if (T.ancN == 0 || nbar - T.anc[(T.ancHead + TK_ANCHORS - 1) % TK_ANCHORS].n >= perHour - 1) {
      T.anc[T.ancHead] = {nbar, phibar};
      T.ancHead = (uint8_t)((T.ancHead + 1) % TK_ANCHORS);
      if (T.ancN < TK_ANCHORS) T.ancN++;
    }
  }
  double fs = fsTrue();
  T.diffMin = (b.na >= 5 && b.nb >= 5) ? (float)((b.sa / b.na - b.sb / b.nb) / fs * 1000.0) : NAN;
  // Beat-to-beat spread: SD of each interval type around its own mean.
  uint16_t dof = 0; double ss = 0;
  if (b.na >= 2) { ss += b.sa2 - b.sa * b.sa / b.na; dof += b.na - 1; }
  if (b.nb >= 2) { ss += b.sb2 - b.sb * b.sb / b.nb; dof += b.nb - 1; }
  T.spread = (dof >= 5 && ss >= 0) ? (float)(sqrt(ss / dof) / fs * 1000.0) : NAN;
  T.tickDb = b.nDb ? b.sumDb / b.nDb : NAN;
  computeRates();
  t_missMin = 0;

  // Log row (only once the lock is confirmed and the time is known).
  time_t now = time(nullptr);
  if (T.confirmed && (uint32_t)now >= NTP_MIN_EPOCH) {
    uint8_t next = (uint8_t)((r_head + 1) % TK_ROWQ);
    if (next == r_tail) r_tail = (uint8_t)((r_tail + 1) % TK_ROWQ);   // card away: keep the newest
    TickRow& r = r_q[r_head];
    r.epoch = (uint32_t)now; r.beats = tot; r.missed = b.missQ + b.missM;
    r.rate = T.rate; r.beatS = (float)beatS();
    // Tick = the louder of the two (the display uses the same rule).
    float d = T.diffMin;
    if (!isnan(d) && T.pk[1] > T.pk[0]) d = -d;
    r.diffMs = T.one ? NAN : d;
    r.spreadMs = T.spread; r.tickDb = T.tickDb; r.gainS = T.gain;
    r_head = next;
  }
}

static void unlockQuiet() {          // a lock that never confirmed: nothing logged
  t_state = t_->wasStopped ? TK_STOPPED : TK_SEARCH;
  t_->sN = 0;
}

static void stopRun(uint8_t st) {
  Trk& T = *t_;
  char d[48], hms[12];
  if (st == TK_STOPPED) {
    double lastHeard = T.recT[(T.recHead + 3) % 4];       // newest beat actually heard
    int32_t ago = (int32_t)(((double)d_idx - lastHeard) / fsNom() * 1000.0);
    nowHms(hms, sizeof(hms), ago);
    snprintf(d, sizeof(d), "last tick %s", hms[0] ? hms : "?");
    logSys("clock_stopped", d);
    t_sinceEpoch = (uint32_t)time(nullptr) - (uint32_t)(ago / 1000);
  } else {
    logSys("ticks_lost", "still ticking; listening again");
    t_sinceEpoch = 0;
  }
  closeBucket();
  t_state = st;
  T.sN = 0;
}

// Finalize every beat whose gate has closed.
static void track() {
  Trk& T = *t_;
  double fs = fsNom();
  float kLin = d_kQ4 / 16.0f;
  while (t_state == TK_LOCKING || t_state == TK_TICKING) {
    double now = (double)d_idx;
    double g = gate();
    if (now < T.tPred + g + 0.006 * fs) break;
    int32_t n = T.nNext;
    uint8_t p = par(n);
    int best = -1; double bestS = 0; bool heard = false;
    for (uint8_t i = 0; i < T.gN; i++) {
      const GItem& c = T.g[i];
      if (fabs(c.t - T.tPred) > g) {
        if (c.t < T.tPred && (similar3(c.pk, T.pk[0]) || similar3(c.pk, T.pk[1]))) T.strays++;
        continue;
      }
      heard = true;
      if (c.fl * kLin * 2.0f > T.pk[p]) continue;             // over a loud background
      if (T.coast && !similar3(c.pk, T.pk[p])) continue;      // coasting: tick-like only
      double s = fabs(c.t - T.tPred) / g + 0.25 * fabs(log((c.pk > 1 ? c.pk : 1) / T.pk[p]));
      if (best < 0 || s < bestS) { best = i; bestS = s; }
    }
    GItem pick = best >= 0 ? T.g[best] : GItem{0, 0, 0, 0};
    // Drop candidates up to the end of this gate.
    uint8_t k = 0;
    for (uint8_t i = 0; i < T.gN; i++) if (T.g[i].t > T.tPred + g) T.g[k++] = T.g[i];
    T.gN = k;

    if (best >= 0) {
      double t = pick.t, r = t - T.tPred, iv = 0; bool hasIv = false;
      if (pick.lseq != T.anchorSeq) {
        T.anchorSeq = pick.lseq;            // first beat after lost audio: no interval across it
      } else {
        T.sigma += (1.25 * fabs(r) - T.sigma) / 16.0;
        if (T.lastAcc == n - 1) {
          iv = t - T.tLast; hasIv = true;
          double w = T.accN < 16 ? 4.0 : 16.0;
          if (par(n - 1) == 0) T.a += (iv - T.a) / w; else T.b += (iv - T.b) / w;
          if (T.one) T.b = T.a;
        }
      }
      addBeat(n, t, hasIv, iv, pick.pk, pick.fl);
      T.pk[p] += (pick.pk - T.pk[p]) / 8.0f;
      T.tLast = t; T.lastAcc = n;
      T.recN[T.recHead] = n; T.recT[T.recHead] = t;
      T.recHead = (uint8_t)((T.recHead + 1) % 4);
      if (T.recCnt < 4) T.recCnt++;
      T.accN++;
      T.missRunQ = 0; T.strays = 0; T.coast = 0;
      if (!T.confirmed && T.accN >= TK_CONFIRM_N) {
        if (T.accN * 10 >= 7UL * (uint32_t)(n + 1) && T.sigma <= 0.005 * fs) {
          T.confirmed = true;
          t_state = TK_TICKING;
          t_sinceEpoch = (uint32_t)time(nullptr);
          char d[48];
          snprintf(d, sizeof(d), "beat %.4f s%s", beatS(), T.one ? ", only one of tick/tock heard" : "");
          logSys(T.wasStopped ? "clock_started" : "ticks_found", d);
        } else {
          unlockQuiet();
          return;
        }
      }
    } else {
      bool masked = heard || d_lossSeq != T.anchorSeq || (float)d_trig * 2.0f > T.pk[p];
      if (masked) T.cur.missM++; else { T.cur.missQ++; T.missRunQ++; }
      T.coast++;
      t_missMin++;
      T.tLast = T.tPred;
      plotPush(n, p, false, 0);
      if (!T.confirmed && n >= 40) { unlockQuiet(); return; }
      double bs = beatS();
      if (T.missRunQ * bs >= TK_STOP_S) {
        if (!T.confirmed) unlockQuiet();
        else stopRun(T.strays * 2 < T.missRunQ ? TK_STOPPED : TK_SEARCH);
        return;
      }
      if (T.coast * bs >= TK_COAST_S) { stopRun(TK_SEARCH); return; }
    }
    T.nNext = n + 1;
    T.tPred = predict(n + 1);
    if (T.bucketSet && now >= T.bucketEnd) {
      closeBucket();
      T.bucketEnd += 60.0 * fs;
      if (now >= T.bucketEnd) T.bucketEnd = now + 60.0 * fs;   // after a long stall
    }
  }
}

// =====================================================================
//  Public
// =====================================================================
static void applySettings() {
  d_kQ4 = (int32_t)lroundf(16.0f * powf(10.0f, settings.tickDb / 10.0f));
  bool on = settings.tickOn != 0;
  if (on && !t_) {
    t_ = (Trk*)calloc(1, sizeof(Trk));
    if (!t_) { Serial.println(F("[TICK] no memory")); on = false; }
  }
  if (!on && t_) { free(t_); t_ = nullptr; }
  t_state = on ? TK_SEARCH : TK_OFF;
  t_sinceEpoch = 0; t_plotN = 0; t_seg++;
  detReset();
  d_on = on;
}

void ticksBegin()           { applySettings(); }
void ticksSettingsChanged() { applySettings(); }

void ticksUpdate() {
  // Candidates per second, and the loudest lately (diagnostics while searching).
  uint32_t ms = millis();
  if (ms - t_cpsAt >= 5000) {
    float cps = (d_candN - t_cpsN) * 1000.0f / (ms - t_cpsAt);
    t_cps = t_cpsAt ? t_cps + 0.5f * (cps - t_cps) : cps;
    t_cpsN = d_candN; t_cpsAt = ms;
  }
  if (ms - t_loudAt > 15000) t_loud = NAN;
  if (d_lossSeq != t_lossSeen) { t_jumps += (uint16_t)(d_lossSeq - t_lossSeen); t_lossSeen = d_lossSeq; }
  if (c_syncPending) { c_syncPending = false; calSyncNow(); }   // also while ticks are off
  if (!t_) { d_qTail = d_qHead; return; }

  while (d_qTail != d_qHead) {
    Cand c = d_q[d_qTail];
    d_qTail = (uint8_t)((d_qTail + 1) % TK_CANDQ);
    if (c.floor > 0) {
      float db = 10.0f * log10f((float)c.peak / (float)c.floor);
      if (isnan(t_loud) || db > t_loud || ms - t_loudAt > 15000) { t_loud = db; t_loudAt = ms; }
    }
    if (t_state == TK_SEARCH || t_state == TK_STOPPED) {
      searchAdd(c);
    } else if (t_state == TK_LOCKING || t_state == TK_TICKING) {
      if (t_->gN < TK_GATE_N)
        t_->g[t_->gN++] = {(double)c.tQ8 / 256.0, (float)c.peak, (float)c.floor, c.lseq};
    }
  }
  if (t_state == TK_LOCKING || t_state == TK_TICKING) track();
}

TickStatus ticksStatus() {
  TickStatus s;
  s.state = t_state;
  s.one = t_ && t_->one && (t_state == TK_LOCKING || t_state == TK_TICKING);
  s.tickParity = (t_ && !t_->one && t_->pk[1] > t_->pk[0]) ? 1 : 0;
  s.sinceEpoch = t_sinceEpoch;
  s.calPpm = (float)(calEps(&s.calSrc, &s.calH) * 1e6);
  s.candPerS = t_cps; s.loudDb = t_loud; s.missedMin = t_missMin; s.jumps = t_jumps;
  s.lockSec = 0; s.beatS = s.tickMs = s.tockMs = s.diffMs = s.spreadMs = s.tickDb = NAN;
  s.rate = s.rate24 = s.gainS = NAN; s.rateMin = 0; s.rate24H = 0;
  if (t_ && (t_state == TK_LOCKING || t_state == TK_TICKING)) {
    Trk& T = *t_;
    double fs = fsTrue();
    s.lockSec = (millis() - T.lockMs) / 1000;
    s.beatS = (float)beatS();
    if (!T.one) {
      float a = (float)(T.a / fs * 1000.0), b = (float)(T.b / fs * 1000.0);
      bool swap = T.pk[1] > T.pk[0];          // "tick" = the louder beat
      s.tickMs = swap ? b : a; s.tockMs = swap ? a : b;
      s.diffMs = s.tickMs - s.tockMs;
    }
    s.spreadMs = T.spread; s.tickDb = T.tickDb;
    s.rate = T.rate; s.rateMin = T.rateMin; s.rate24 = T.rate24; s.rate24H = T.rate24H; s.gainS = T.gain;
  }
  return s;
}

uint32_t ticksPlotSeq()   { return t_plotSeq; }
uint16_t ticksPlotCount() { return t_plotN; }
uint32_t ticksPlotSeg()   { return t_seg; }
bool ticksPlotAt(uint32_t seq, uint8_t& parity, float& ms) {
  if (!t_) return false;
  int32_t v = t_->plot[seq % TK_PLOT_N];
  if (v == INT32_MIN) return false;
  parity = (uint8_t)(v & 1);
  ms = (float)((v - (int32_t)parity) / 2) / 100.0f;
  return true;
}

bool ticksPeekRow(TickRow& r) {
  if (r_tail == r_head) return false;
  r = r_q[r_tail];
  return true;
}
void    ticksPopRow()      { if (r_tail != r_head) r_tail = (uint8_t)((r_tail + 1) % TK_ROWQ); }
uint8_t ticksRowsPending() { return (uint8_t)((r_head + TK_ROWQ - r_tail) % TK_ROWQ); }
void    ticksClearRows()   { r_tail = r_head; }
