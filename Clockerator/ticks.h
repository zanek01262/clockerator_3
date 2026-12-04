/* =====================================================================
   ticks.h  —  The clock's ticking: rate, beat and stops
   ---------------------------------------------------------------------
   The microphone hears the escapement tick and tock. Each tick is timed
   to ~0.1 ms against the audio sample count (a crystal clock that has no
   jitter, and whose own error is measured against internet time), and a
   tracker that knows the clock's beat follows the ticks through chimes,
   noises and lost audio. From that:

     rate      seconds per day gained (+) or lost (-), over the last
               10 minutes and over up to 24 hours
     beat      tick->tock and tock->tick intervals: a clock "in beat"
               has them equal
     stops     the ticking stopped (wound down) or started again, in
               the system log
     log       one row per minute in /ticks/YYYY-MM.csv

   Contexts. ticksSample() and ticksJump() run inside soundService(), once
   per audio sample; they only measure and queue candidate ticks.
   Everything else runs in loop() via ticksUpdate().
   ===================================================================== */
#ifndef TICKS_H
#define TICKS_H

#include <Arduino.h>

enum TickState : uint8_t {
  TK_OFF      = 0,   // turned off in settings
  TK_SEARCH   = 1,   // listening for a steady tick
  TK_LOCKING  = 2,   // found a rhythm, checking it holds
  TK_TICKING  = 3,   // following the clock
  TK_STOPPED  = 4    // was ticking, then went quiet: the clock stopped
};

struct TickStatus {
  uint8_t  state;          // TickState
  bool     one;            // only one of tick/tock is heard (beat not measurable)
  uint8_t  tickParity;     // which plot parity is the "tick" (the louder beat)
  uint32_t sinceEpoch;     // locked (TICKING) or stopped (STOPPED) at; 0 = unknown
  uint32_t lockSec;        // seconds the current run has been followed
  float    beatS;          // measured beat, s (NAN)
  float    tickMs, tockMs; // tick->tock and tock->tick intervals, ms (NAN); "tick" = the louder one
  float    diffMs;         // tickMs - tockMs (NAN)
  float    spreadMs;       // beat-to-beat variation (SD), ms (NAN)
  float    tickDb;         // how far ticks rise above the background, dB (NAN)
  float    rate;           // s/day over the last rateMin minutes (NAN)
  uint8_t  rateMin;
  float    rate24;         // s/day over the last rate24H hours (NAN)
  float    rate24H;
  float    gainS;          // seconds gained since this run began (NAN)
  float    candPerS;       // sounds the detector picks up per second
  float    loudDb;         // loudest of them lately, dB above background (NAN)
  uint16_t missedMin;      // beats not heard in the current minute
  float    calPpm;         // board clock correction in use, ppm
  float    calH;           // hours it was measured over (0 = not yet)
  uint8_t  calSrc;         // 0 none, 1 this session, 2 saved from before
  uint32_t jumps;          // times the audio time base was corrected (lost audio)
};

// One row per minute while ticking (SD log).
struct TickRow {
  uint32_t epoch;          // when the minute closed
  uint16_t beats, missed;
  float    rate, beatS, diffMs, spreadMs, tickDb, gainS;   // NAN = blank
};

void       ticksBegin();               // after loadSettings()
void       ticksSettingsChanged();     // tickOn / tickBeat / tickDb changed: start over
// soundService() context:
void       ticksSample(int16_t a);     // one audio sample (DC-blocked, ~10 kHz)
void       ticksJump(int32_t samples); // audio lost (+) or repeated (-) before the next sample
// loop():
void       ticksUpdate();
void       ticksTimeSynced();          // internet time was just set (settimeofday_cb)
TickStatus ticksStatus();

// Timing plot: one point per beat, how early (-) or late (+) it came
// compared with a perfect clock, ms. Points [seq - count, seq) are kept;
// `seg` changes when a new run starts (the page clears its plot).
uint32_t   ticksPlotSeq();
uint16_t   ticksPlotCount();
uint32_t   ticksPlotSeg();
bool       ticksPlotAt(uint32_t seq, uint8_t& parity, float& ms);   // false = beat not heard

bool       ticksPeekRow(TickRow& r);
void       ticksPopRow();
uint8_t    ticksRowsPending();
void       ticksClearRows();           // "Delete all data"

#endif // TICKS_H
