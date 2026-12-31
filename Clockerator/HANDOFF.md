# Clockerator 3.0 — Handoff

Everything needed to pick this project up cold: hardware, build, what the
firmware does, how to bring it up, the HTTP API and what is still unverified.

**Lineage.** Clockerator is the grandfather clock chime monitor that was called
"GrandfatherClock" up to firmware 4.0.0 (the first port to this hardware, never
run on it; before that, an analog LM393 sound sensor on a FORIOT board). Those
older builds live outside this repository. Clockerator restarts the numbering
at 3.0.0.

---

## 1. What it does

An ESP8266 listens to a grandfather clock through a calibrated digital
microphone (INMP441) and:

- **detects every strike** and logs it to the microSD card with a millisecond,
  NTP-referenced timestamp, its loudness (dB SPL) and its **pitch** (Hz);
- **groups strikes into chime events** ("7 strikes at 07:00:01, 13.1 s");
- **records every chime event as a WAV clip** (starting 250 ms before the first
  strike) and plays it back on the dashboard;
- shows a **live spectrum and scrolling spectrogram**;
- logs the room's sound level every second, plus a system log;
- follows the escapement's **ticks** (3.4.0, Timing view): the clock's rate in
  s/day (last 10 min and up to 24 h), tick/tock evenness (beat), and when it
  stops or starts; one row a minute in `/ticks`;
- serves a web dashboard in six views (Overview, Chimes, Timing, Sound,
  Records, Device; redesigned in 3.5.0): verdict on the clock, live plot,
  chimes + player, tuning, spectrum, microphone health, SD card status +
  speed test + file browser, Excel export.

### Why these features need the real microphone

The old LM393 "sound sensor" was read through A0 at 500 samples/s: far below a
chime's pitch, uncalibrated, and every reading landed at a random point of the
waveform. The INMP441 delivers the actual waveform (10 kHz after averaging, see
§6) with a known sensitivity, which is what makes recordings, pitch, spectrum,
dB SPL and onset detection possible.

---

## 2. Hardware (5×7 cm perfboard)

| Part | Details |
|---|---|
| MCU | Wemos/LOLIN **D1 mini** clone, ESP8266MOD (USB serial on board) |
| Mic | **INMP441** I2S MEMS mic, round breakout: `SD VDD GND SCK WS L/R` |
| SD | generic **microSD SPI module**: AMS1117-3.3 + 74LVC125A, header `GND VCC MISO MOSI SCK CS` |

### Wiring (summary — the full hardware guide is the repository's `README.md`; `wiring_diagram.svg` and `config.h` match it)

| Module pin | D1 mini | GPIO | Notes |
|---|---|---|---|
| SD `VCC` | `5V` | – | **Must be 5V** (AMS1117 needs ~1 V headroom). 5V is live only on USB or an external 5 V supply |
| SD `GND` | `G` | – | |
| SD `CS` | `D3` | 0 | boot pin, must be HIGH at boot; CS idles high, fine |
| SD `SCK` | `D1` | 5 | software SPI |
| SD `MOSI` | `D2` | 4 | software SPI |
| SD `MISO` | `D0` | 16 | software SPI; keep MISO off D3/D4/D8 (boot pins) |
| Mic `VDD` | `3V3` | – | 3.3 V only |
| Mic `GND` | `G` | – | |
| Mic `L/R` | `G` | – | left channel |
| Mic `SD` | `D6` | 12 | I2S data in (fixed in silicon) |
| Mic `SCK` | `D7` | 13 | I2S bit clock (fixed). **Not D8** — D8 is the I2S *output* clock |
| Mic `WS` | `D5` | 14 | I2S word select (fixed) |

Free: `A0`, `D8` (must be LOW at boot). `D4` is the onboard LED (status).
Leave `RX`/`TX` alone.

**Why:** the ESP8266's I2S receiver can only use GPIO12/13/14, which are also
its hardware SPI pins. So the mic owns D5–D7 and the card is bit-banged on
D0–D3 (`sdcard.cpp`, direct register writes; `Clockerator.ino.globals.h`
builds the bundled SdFat with `SPI_DRIVER_SELECT 3` so it uses that driver).
Never move the card onto D5–D8.

**Card formats (3.1.0):** the SD code uses SdFat's `SdFs` / `FsFile`, which
read FAT16, FAT32 and exFAT, so SDXC cards (64 GB and up, sold as exFAT) work
without reformatting. The FAT-only `SdFat32` / `File32` would save ~8 KB of
flash and 28 bytes per open file, but reject those cards.

**Wiring confirmed:** the mic's SCK was first soldered to D8; the board now
runs and the user reports it working well (2026-11-24), so it is on D7. If
the Sound view ever says "No data", check that first.

---

## 3. Build & flash (Arduino IDE)

- **Folder:** open `Clockerator/Clockerator.ino` (the folder name must match).
- **Board:** LOLIN(WEMOS) D1 R2 & mini, ESP8266 core **3.1.0 or newer**
  (3.1.2 tested). **Flash Size:** 4MB (FS:2MB OTA:~1019KB). **CPU:** 160 MHz
  recommended (80 MHz works).
- **Libraries:** none to install — WiFi, web server, mDNS, OTA, LittleFS and
  SdFat all ship with the ESP8266 core.
- **Compile check (CLI):**
  `arduino-cli compile --fqbn esp8266:esp8266:d1_mini:eesz=4M2M Clockerator`
  → 0 warnings at `--warnings all`; RAM 56,352 / 80,192 bytes; flash 50 %
  (3.3.1, 160 MHz).
- **Upload:** USB, or `http://clockerator.local/update` with a `.bin` from
  Sketch → Export Compiled Binary, or IDE OTA (network port `clockerator`).
  Both ask for the **update password** once one is set (Device view; user
  `admin` for `/update`).
- **After flashing any UI change, hard-refresh the browser (Ctrl+Shift+R).**

### Setup flow
1. No saved WiFi → SoftAP **`Clockerator-Setup`** (open), setup page at
   **http://192.168.4.1** (iPhone: turn Cellular Data off while on it).
2. Pick the network, enter the password → saved, reboots, joins. If the join
   fails it is back in setup mode, and the page says why (3.6.0): "wrong
   password" and "not found" come from `WiFi.status()`, noted while joining
   (`noteJoinStatus()`).
3. Dashboard at **http://clockerator.local** (or the IP in the serial log).
4. WiFi settings from an earlier GrandfatherClock firmware carry over
   (same `/config.json`); an analog-era threshold is replaced by the default.

---

## 4. Bring-up checklist (do these in order)

1. **Serial at 115200:** `[Clockerator] v3.0.0 booting`, `[SD] mounted: …`,
   `[MIC] I2S receive at 20000.0 Hz frames, audio 10000.0 Hz`.
2. **SD gate:** Records view → "Saving to the card"; press
   **Speed test**. Recording needs ~20 KB/s; it reports write/read KB/s and the
   slowest single write (the audio ring rides out stalls up to ~0.35 s). If
   it is too slow, options are 160 MHz CPU, a different card, or the
   C3-mini upgrade below.
3. **Mic gate:** Sound view → "Working well", level ~35–45 dB in a quiet
   room, jumps when you talk/clap. Note **Repeated frames** (Technical details) while there is
   sound (see §6). Whistle: in *What it hears* the
   peak should follow your pitch. Optional: set `MIC_SERIAL_PLOT 1` in
   `config.h` for an Arduino Serial Plotter trace.
4. **Recorder:** Chimes view → **Record 10 s test**; it plays back in the
   page when done. Check it sounds right (not chipmunked/slowed — that would
   mean the audio rate assumption in §6 is wrong).
5. **Detection:** let the clock strike. Tune the threshold to ~⅔ of the
   quietest strike's peak (the Chimes view says how far below it is); it goes to
   120 dB. Optional: **Learn from the next strike**, or **Learn this pitch**
   while a recording plays, + **Only this clock's pitch**. Then **Delete all
   data** (Device view) to start the logs clean.

---

## 5. Firmware layout

```
Clockerator.ino   orchestration, HTTP routes, NTP/time zone, WiFi modes, LED, loop
config.h          pins, tunables, paths, FW_VERSION + version history
settings.*        persisted settings, hand-rolled JSON (no ArduinoJson)
storage.*         LittleFS mount (settings only), local-time formatting
sound.*           I2S drain, audio ring, detector (envelope/ambient/rise/tone),
                  strike notifications, pitch request, scope bins, 1 h history,
                  level log, mic telemetry (channel, repeats, gaps, clipping)
analysis.*        real FFT (1024 pts): strike pitch, live spectrum, learning;
                  Goertzel tone gate
events.*          strikes -> chime events (RAM ring + SD queue)
recorder.*        WAV clips: audio ring -> SD, pre-roll, extend per strike
ticks.*           the clock's ticks: per-sample detector, tracker, rates,
                  board-crystal calibration vs NTP, minute rows, timing plot
sdcard.*          bit-banged SPI driver, CSV logs, speed test, file serving
                  (HTTP Range for audio), listings
webpages.h        setup page + dashboard as PROGMEM raw strings
wiring_diagram.svg
```

**Design rules that matter**
- Hot API paths (`/api/state` ~5×/s) use `snprintf_P` into fixed buffers, never
  `String` concat. Big format strings live in flash (`PSTR`).
- Static RAM is the scarce resource: the FFT's 4 KB buffer is borrowed from
  the heap only while an analysis runs; the 1-hour plot history is one byte
  per second. `/api/state` reports `heap` and `maxBlock`.
- `soundService()` must run at least every ~20 ms (the I2S DMA holds 22 ms).
  It is called from loop, the SD driver, the FFT stages, long HTTP streams,
  and a 2 ms scheduled function. It never touches the SD card.
- `recPump()` runs in loop context only (and between chunks of SD downloads
  and CSV flushes) — never from inside `soundService()`.
- Canvas colours come from CSS variables (`--grid --trace --thresh --axis
  --heat0..3`).
- `ticksSample()` runs once per audio sample inside `soundService()`:
  integers only, no floats, no SD. The tick tracker (~2.7 KB) is on the heap
  and exists only while Ticks is on.

---

## 6. How the audio works

```
I2S DMA, 20 kHz frames, 16-bit slots (32 bit clocks per frame)
  -> half-word the mic talks on (auto: the one that varies / is quieter)
  -> DC blocker (~25 Hz)
  -> pairs averaged -> AUDIO RING: 4096 samples at 10 kHz (~410 ms)
       used by: tone gate, strike pitch FFT, live spectrum, recorder pre-roll
  -> 2 ms blocks: RMS envelope (10 ms), ambient floor (up 25 s / down 0.5 s)
  -> trigger: excess >= threshold AND refractory over AND rise >= riseDb
     (env vs the quietest env of the last 100 ms)
  -> [tone filter] -> strike accepted -> recorder + pitch (FFT of the
     102 ms starting 10 ms after the trigger)
  -> 400 ms peak window -> chime delivered -> event grouping + SD rows
```

**The 32-clock caveat (unverified on hardware).** The INMP441 datasheet wants
64 bit clocks per WS frame; the ESP8266's I2S can do 32 (16-bit) or 48
(24-bit), never 64. The mic's converter is clocked by SCK, so at 32 clocks per
frame it most likely produces a new sample every *other* frame (each value
sent twice) — an effective 10 kHz, which is exactly what the pair-averaged
audio ring assumes. **Repeated frames** in the Sound view measures this:
~50 % = values doubled (expected); ~0 % = every frame is new (then the pair
average is a mild low-pass; still fine). If audio is garbage or silent with
correct wiring, 24-bit mode (`i2s_set_bits(24)`, 48 clocks, one 32-bit DMA
word per channel, sample left-aligned) is the next thing to try — that needs
the drain loop in `sound.cpp` reworked to pair words instead of half-words.

Levels: 1 LSB of the 16-bit sample ≈ 0.00086 Pa; a quiet room is only a
couple of LSBs, so floor readings below ~40 dB are coarse. Chimes (70–90 dB)
are hundreds of LSBs.

**Onset rise** (`riseDb`, default 6 dB, 0 = off) fixes the old "a ringing
strike re-triggers after the refractory" problem. If soft or distant strikes
are missed, lower it.

### Ticks (3.4.0, `ticks.cpp`)

```
audio sample (10 kHz) -> d = x - x[-1] -> e = d^2 -> env = EMA(e), ~0.8 ms
  background: 2 ms block means, falls ~0.13 s / rises ~1 s
  candidate: env > background x margin (tickDb, default 6 dB); its time =
    where env crossed HALF its peak (peak = max of the next 4 ms), 1/256 sample
loop: search -> lock -> track
  search: 6 candidates a beat apart (beat = tickBeat +-15 %), or 5 a period
    apart (+ 3 tocks between: out of beat; none: only one of tick/tock heard),
    similar loudness, within 2 ms + 0.3 %
  lock: next beat = average prediction from the last 4 heard; nearest
    candidate in a ~3-sigma gate (tick-like loudness preferred) is the beat.
    Confirmed after 12 heard with a 70 % hit rate (only then logged).
    Not heard = "masked" (a chime raised the background, audio lost, or a
    louder sound sat in the gate) or a quiet miss. 10 s of quiet misses =
    stopped (unless tick-loud sounds keep arriving out of step: lost);
    120 s of misses = lost. Coasting predicts with the long-term period.
  rates: phi = t - (t0 + n x nominal beat), into minute buckets.
    Rate now = least-squares slope over every beat of the last 10 buckets
    (separate tick/tock offsets). Over the day = slope between the newest
    bucket and the oldest hourly anchor within 24 h.
```

**Time base.** Ticks are timed by the audio sample count, not `micros()`
(the DMA hands over audio in 64-frame lumps, so arrival times jitter by
~3 ms; the sample count doesn't). Lost audio would shift that count, so
`sound.cpp` counts every finished DMA buffer in the I2S interrupt
(`i2s_rx_set_callback`). After a drain that emptied the queue, the newest
frame read is the last frame of the newest finished buffer, which pins the
count exactly; a difference is passed to `ticksJump()`. (The core's queue can
repeat a buffer when it overflows; that shows up as a small negative jump.)

**Board crystal.** The sample count runs on the ESP8266's crystal (±10–25 ppm
= up to ~2 s/day). Each SNTP sync (`settimeofday_cb`, about hourly) adds a
point (frames captured, epoch ms); a least-squares fit over up to 25 points
gives the error once they span 2 h. It is saved to `config.json`
(`tickCalPpm`, `tickCalH`) after 6 h and used on the next boot until this
session's measurement covers as long.

**Python model.** `tools/ticks/` mirrors the detector (bit-exact integers)
and the tracker. On simulated audio (chime, clicks, lost audio, a stop,
15 ppm crystal) the 10-minute rate came out within about ±0.15 s/day of
the truth (closer once a full 10 minutes are in); over 26 h at tick level with hourly NTP points the calibration
converged to the true 18 ppm and the day rate to within 0.01 s/day. Change
`ticks.cpp` and the model together.

---

## 7. Storage

| Where | File | Contents |
|---|---|---|
| flash | `/config.json` | WiFi, threshold, refractory, rise, tone filter, tz, channel, level log, recording settings, update password, ticks (`tickOn`, `tickBeat`, `tickDb`, `tickCalPpm`, `tickCalH`) |
| SD | `/chimes/YYYY-MM.csv` | `date,time,epoch_ms,sec_from_hour,peak_pa,peak_db,pitch_hz,strike` |
| SD | `/events/YYYY-MM.csv` | `date,time,epoch_ms,strikes,duration_s,max_db,pitch_hz,recording` |
| SD | `/recordings/YYYY-MM-DD/HH-MM-SS.wav` | 16-bit mono PCM, 10 kHz, ~20 KB/s; header padded to 512 bytes (JUNK chunk) so audio is sector-aligned; test clips end `_test` |
| SD | `/levels/YYYY-MM/YYYY-MM-DD.csv` | `date,time,max_db,leq_db` every `levelSec` s |
| SD | `/ticks/YYYY-MM.csv` | `date,time,beats,missed,rate_s_day,beat_s,diff_ms,spread_ms,tick_db,gain_s`, one row a minute while ticking (blank = not known yet) |
| SD | `/system.csv` | boots, SD mounts, WiFi drops, mic status, `ticks_found` / `clock_stopped` / `clock_started` / `ticks_lost` |

CSV rows are flushed every 30 s; clips are written live (sizes + directory
entry refreshed every 5 s). The LED is lit while either happens — don't pull
the card then. Card budget: ~10–40 MB/day of recordings depending on how
often the clock chimes; a 32 GB card lasts years. A full card shows as a
recording/write error in the Records view.

No card is a normal state, not an error path: detection, events and the live
page run from RAM, and the CSV queues are bounded (48 strikes, oldest dropped
and counted as `chimesLost`). A missing card is re-mounted 30 s apart for 4
tries (`SD_RETRY_FAST_N`), then every 5 min (`SD_RETRY_SLOW_MS`); a write
error starts the fast tries over. The slow rate matters because a try with no
card can block `loop()` ~3 s (SdFat sends CMD0 10× with a 300 ms busy-wait
each when MISO floats low). `POST /api/sd/retry` ("Check now") tries at once.

**Delete all data (3.2.0)** (`sdWipeStart()` / `wipeService()` in
`sdcard.cpp`): empties `/chimes`, `/events`, `/levels`, `/recordings` (the
folders stay) and removes `/system.csv`, plus the RAM side (strike count,
events list, unsaved rows). SdFat has no recursive delete for exFAT, so it
walks the folders itself, up to 3 levels deep, with one open handle per level
on the heap (~370 B, freed when done). It runs in 40 ms slices from
`sdService()` so detection and the page carry on; no flushes or new clips
during it (chimes queue in RAM). Refused while a clip is recording. The new
`system.csv` starts with a `data_cleared` row giving the counts.

**Delete one event (3.3.0)** (✕ in the events list; `handleEventDelete()`,
`sdDeleteReady()` / `sdDeleteEvent()` / `delService()` in `sdcard.cpp`): the
RAM side is immediate: the event leaves the ring and the unsaved queue
(`eventsForget()`), its strikes come off `chimeCount` and `eventsTotal()`,
its strikes still queued for the card are dropped, and if it held the newest
strike the "last chime" readings fall back to the event before it. The card
side runs in 40 ms slices like Delete all data (rows wait in RAM meanwhile;
up to `SD_DEL_MAX` = 4 deletes queue): `/events/YYYY-MM.csv` minus rows whose
`epoch_ms` equals the event's (an event only on the card is learned from that
row), then `/chimes/YYYY-MM.csv` (and the next month's, if its last strike
crossed the month end) minus rows from its first strike to its last + 500 ms
(events are ≥ 3 s apart), then the WAV and its day folder if now empty. A row
can't be cut in place, so each file is copied without the rows to `del.tmp`
in the same folder, which then replaces it (remove + rename in one `loop()`
pass). The copy reads and writes whole 512-byte sectors, which bypass SdFat's
one-sector cache (row-by-row writes to one file while reading another would
re-read a sector per row). The clip is kept if another event (RAM, or any row
of that month's events file) names it, and waited for (30 s max) if it is
still recording. Refused for the event in progress and events without a time
(they can't be found on the card). Heap while running ~1.8 KB. Result in
`/api/events` `delMsg`, and an `event_deleted` row in `system.csv`. An event
longer than `recMaxSec` continues into clips no event names; those stay.

**Network (3.3.1):** `WiFi.setSleepMode(WIFI_NONE_SLEEP)` in STA mode: with
modem sleep a request could wait 100+ ms for the radio, which made the live
plot stutter (~50 mA more; the device is mains-powered). The **update
password** (`settings.updPass`, in `config.json`) guards `/update` (basic auth,
user `UPD_USER` = `admin`, via `httpUpdater.updateCredentials()`, takes effect
at once) and ArduinoOTA. ArduinoOTA only accepts a password while it has none,
so setting a first one restarts it (`end()` / `setPassword()` / `begin(false)`);
a changed or removed one reaches IDE uploads at the next restart, the old one
holding meanwhile. ArduinoOTA starts with `begin(false)` and the sketch
announces it (`MDNS.enableArduino`), because `ArduinoOTA.end()` would
otherwise stop mDNS too. Forgotten password: USB upload with "Erase Flash:
All Flash Contents".

**Plot range (3.2.0):** the 25 ms scope ring stores dB × 100 per bin (was
Pa × 10000, which capped at 6.55 Pa = 110 dB); `/api/history` values are
32-bit. Both now cover the mic's full ~123 dB, so a 120 dB threshold plots.

---

## 8. HTTP API (STA mode)

| Route | Method | Purpose |
|---|---|---|
| `/` | GET | dashboard |
| `/api/state?since=<bin>` | GET | level, ambient, threshold, chimes, lastChime, lastPeak, lastHz, rec, evStrikes, events, heap, maxBlock, rssi (dBm), up (seconds since boot), fw, scope bins |
| `/api/config` | GET/POST | threshold, refractoryMs, riseDb, toneEnabled, toneRatio, tz, micChannel, levelSec, recEnabled, recMaxSec, eventGapSec, tickOn, tickBeat (0.25–2 s), tickDb (3–15); changing a tick setting restarts the search |
| `/api/ticks?seg=&since=` | GET | Timing view: `st` (0 off, 1 searching, 2 checking, 3 ticking, 4 stopped), `one`, `tp` (plot parity of the louder beat), `since`, `lockS`, `beat`, `tick`/`tock`/`diff` (ms), `spread`, `lvl` (dB), `rate`+`rateMin`, `r24`+`r24H`, `gain`, `cps`/`loud` (search diagnostics), `miss`, `cal`/`calH`/`calSrc`, `jumps`; plus up to 40 new plot points `pts` (`[parity, ms]` or null) from `from` of `seq` in run `seg` |
| `/api/ticks/log?months=N&tail=B` | GET | tick CSV from SD. On all three logs `months` limits it to the newest N files, `tail` to about the last B bytes (whole rows; 0 or absent: everything) |
| `/api/mic` | GET | status, advice, channel, loDb/hiDb, levelDb, ambientDb, clip, sps, rate, audioRate, gapMs, lostMs, repeatPct |
| `/api/spectrum` | GET | sr, n, peakHz, peakDb, levelDb, db[512] (dB SPL per 9.8 Hz bin) |
| `/api/events` | GET | total, open (in progress), list (since boot, newest first), del (single-event deletes still running on the card), delMsg (the last one's result) |
| `/api/events/log?months=N&tail=B` | GET | event CSV from SD |
| `/api/events/delete?t=<sec>&ms=<ms>` | POST | delete one closed event (RAM at once, card in the background); returns `card` (0 = no card, RAM only) or msg |
| `/api/rec` | GET | recorder status (active, path, seconds, clips, lostMs, errors, maxStallMs) |
| `/api/rec/test?sec=N` | POST | manual clip (default 10 s) |
| `/api/rec/list[?d=YYYY-MM-DD]` | GET | recording day folders / that day's clips (unsorted) |
| `/api/log?months=N&tail=B` | GET | chime CSV |
| `/api/logstat` | GET | why the chime log is empty |
| `/api/learn/start` | POST | arm "Learn from the next strike" (next strike's pitch, 60 s) |
| `/api/learn/clip?f=<wav>` | POST | learn from a recording under `/recordings`: first strike found (first 12.8 ms block within 12 dB of the loudest in the first 3 s), measured like a live one; returns f1, f2, rel2, at (s) or msg |
| `/api/learn/status` | GET | armed, valid, f1, f2, saved1, saved2, enabled, ratio |
| `/api/history?n=` | GET | 1 s plot history |
| `/api/sd` | GET | card status and counters; `retryIn` = seconds to the next mount try when there is no card; `wipe`, `wipeFiles`, `wipeFailed` = Delete all data progress |
| `/api/data/clear` | POST | Delete all data (returns `card`: 0 = only RAM cleared); refused while recording |
| `/api/sd/retry` | POST | try to mount a missing card now ("Check now") |
| `/api/sd/bench` | POST | 256 KB write/read speed test |
| `/api/sd/files[?m=YYYY-MM]` | GET | CSV listing |
| `/api/sd/get?f=<path>[&dl=1]` | GET | a file; WAV inline with Range support (Safari needs it) |
| `/api/reset` | **POST** | forget WiFi, reboot to setup (was GET before); keeps the update password |
| `/api/updpass` | POST | `old`, `new` (body; `new` = "" removes): firmware-update password. Needs the `X-Clockerator` header and, once one is set, the current password. Returns `set`, `ide` (0 = IDE uploads switch at the next restart). `/api/config` GET shows only `updPass`: 0/1 |
| `/update` | GET/POST | browser firmware upload |

AP mode: `/`, `/scan` (cached list: ssid, rssi, lock), `/rescan`, `/save`
(POST `ssid`, `pass`), `/joinfail` (`ssid` = the saved network that couldn't be
joined, "" on first setup; `why` = "pass", "gone" or "" = not known).

---

## 9. Verified vs not

**Verified (this PC, no hardware):**
- Compiles clean (0 warnings, `-Wall`) at 80 and 160 MHz; no hardware SPI linked.
- FFT/pitch code: a float32 line-by-line Python mirror of `analysis.cpp`
  matches numpy (1e-6), pitch within 0.15 Hz from 165 Hz to 3.2 kHz, levels
  within the Hann window's scalloping loss.
- Dashboard JS passes `node --check`; the page was driven in a browser against
  a mock device: events list, player, test-clip flow, spectrum/spectrogram,
  recordings browser, speed test, phone width (375 px, no horizontal scroll).
  3.2.0: Delete all data (confirm, progress, summary, events cleared),
  Learn chime from this (success and "no strike found"), 120 dB slider.
  3.3.0: ✕ on an event (confirm text, row removed, "Deleting from the SD
  card…" then the device's result, a refused delete puts the row back, an
  event from Load history), phone width.
  3.3.1: update password (first set, too short, wrong current password,
  change, remove, a request without the `X-Clockerator` header refused),
  version badge, phone width.
  3.4.0: Clock panel against a simulated clock: searching, checking,
  ticking, stopped, only one of tick/tock heard; the timing plot; settings
  (beat, sensitivity, off) saved and the plot restarting; Clock rate (Excel);
  tick files in Browse files; help tips; phone width (no horizontal scroll,
  no cut-off notes).
  3.5.0 (the new page): every view at 1280, 820 and 375 px (no horizontal
  scroll, no control under 40 px high) in light, dark and brass; ticking,
  stopped, one-sided, no card, no connection and back; play, learn, delete,
  test clip, threshold save/undo, update password, all three Excel exports,
  file browser, speed test, Delete all data, Forget the WiFi; requests
  counted per view. `?tail=` was checked against a Python mirror on 20,000
  random sets of files.
  3.6.0 (setup page), against a mock that escapes names the way the firmware
  does: names holding HTML, quotes, backslashes, control characters and
  emoji are shown as text and saved unchanged; phone dropped for 4 s during
  a rescan; choice and typed password kept; refused save; hidden and open
  networks; all three reasons for a failed join; 320 to 1280 px, light and
  dark.
- Ticks: the Python model in `tools/ticks/` (see §6) on simulated audio and
  26 h tick-level runs: no false locks with no clock or too-quiet ticks;
  stops found 10 s after the last tick; chimes, lost audio and clicks ridden
  through. The C++ was checked line by line against it (no host compiler
  here to run both).
- Single-event delete: a Python mirror of the sector-buffered row filter
  (`delPump` / `delLine` / `rowGoes`) is byte-exact against a plain line
  filter on a month of real-looking rows and 400 random files (CRLF, lines
  longer than the 160-byte buffer, no final newline, duplicate rows); learns
  strikes/length/clip from the row; notices a clip another event names,
  before or after it.
- Learning from a recording: a Python mirror of the WAV parse, strike finder
  and peak pick finds the first strike (also when a later one is louder),
  rejects noise-only clips, and reads a clip whose data size was never
  finalised.
  A WAV with the firmware's exact 512-byte header played with the right length.

**On the board:** the user reports 3.0.0 running and working well
(2026-11-24). The specific figures below haven't been reported yet. exFAT
(3.1.0) compiles but hasn't been tried with an exFAT card. 3.2.0's Delete
all data and learning from a recording haven't run on a real card yet
(delete speed per file is unknown; expect seconds to a few minutes for a
full card). 3.3.0's single-event delete hasn't run on a card either: how
long rewriting a large month of strikes takes is unknown (each file is read
and written once, sector by sector).

**Not verified — needs the real board:**
- 3.6.0: whether the chip reports a wrong password as such within the 15 s
  join (else the page shows its general text), and joining a hidden network.
- I2S framing with 32 clocks/frame (§6), channel auto-pick, the repeats figure.
- Bit-banged SD throughput and stall lengths on the actual card.
- Detector thresholds/rise on real strikes; pitch on a real gong/rod.
- Heap headroom under WiFi load (watch `heap`/`maxBlock` in `/api/state`);
  3.4.0 takes ~1.6 KB more static RAM and ~2.7 KB of heap with Ticks on.
- Ticks (3.4.0): detection on a real clock's ticks (levels, default 6 dB
  margin); the DMA buffer count (`i2s_rx_set_callback`) on hardware — the
  `jumps` in `/api/ticks` should stay near 0 in normal use; the crystal
  calibration against real SNTP syncs.

---

## 10. Hard-won lessons (do not relearn these)

1. **Never trust vendor pinouts** (an earlier OLED had SDA/SCL reversed).
2. **I2S input pins are fixed** (GPIO12/13/14) and are also the HSPI pins.
3. **Blocking WiFi scans drop AP clients** — scan before raising the AP.
4. **Never `delay()`/`ESP.restart()` inside an HTTP handler** — defer to loop.
5. **No external resources on the AP setup page.** On the dashboard they
   must not block rendering: the Google Fonts stylesheet loads with
   `media="print" onload="this.media='all'"` (3.3.1), because with the
   internet down a plain stylesheet link held the page blank until it timed out.
   Network names on the setup page are untrusted text (anyone nearby picks
   one): `textContent`, never `innerHTML`, and `addJsonText()` in the JSON.
6. **Anything that blocks loop() > ~20 ms loses audio** — service the mic.
7. **String concat in hot paths fragments the heap.**
8. **A cached page looks like a frozen device** — hard-refresh after flashing.
9. **`configTime(offset, …)` has no DST** — use a POSIX TZ rule.
10. **Validate detector changes on the device**, not just in simulation.
11. **Anything that keeps loop() from returning for ~3 s resets the board**
    (software watchdog). The SD driver yields while the card is busy
    (`cardWait()` in `sdcard.cpp`); keep it that way for any new long job.

---

## 11. Known open items

- No update password by default (set one in the Device view). The other
  POST routes (Delete all data, delete event, config, Reset WiFi) take no
  `X-Clockerator` check yet, so another web page open in a browser on the
  LAN could send them. The setup network `Clockerator-Setup` is open.
- Nothing is detected in setup (AP) mode, and nothing is logged or recorded
  until NTP time is valid: after a power cut, the minutes the router takes to
  come back are lost.
- No free-space check: a full card stops recording and logging.
- A strike during a long blocking request (whole-history CSV/Excel export, a
  WAV download) gets no pitch: it is measured only in `soundUpdate()` and the
  audio ring holds ~0.4 s.
- `config.json` rewrites are safe: LittleFS is copy-on-write and commits a
  file at close, so a power cut mid-save leaves the previous settings.
- Westminster quarter melodies: notes ~0.5 s apart are partly swallowed by the
  1200 ms refractory, and a quarter + hour strike form one event, so an
  event's strike count isn't the hour then.
- A recording started while the SD speed test runs loses its pre-roll.
- Ticks: when the tracker loses the beat and finds it again, it starts a new
  run, so "Over the day" and "gained" start over (it doesn't yet re-join the
  old run when the beat count can be resolved). The beat setting must match
  the clock (ticks are only looked for near it). Another ticking clock in the
  room can be followed instead.
- The dashboard is ~112 KB, sent uncompressed (38 KB gzipped). Each view
  polls only what it shows: per 10 s about 50 requests on Overview and
  Chimes (the live plot), 70 on Sound while it listens, 10–25 on the others.
- The device deletes nothing on its own: the card only shrinks via **Delete
  all data** (everything at once) or by deleting one chime (3.3.0). No age-based
  cleanup.
- **Upgrade path** if bit-banged SD proves too slow: a LOLIN C3 mini
  (ESP32-C3) fits D1-mini shields and can put I2S (with 64 clocks) and
  hardware SPI on any pins — but the pin labels differ, so the wiring needs
  redoing. Ask before going there.

---

## 12. Working agreement

- **Semver:** MAJOR = breaking hardware/storage/feature removal, MINOR =
  features, PATCH = fixes. `FW_VERSION` is in `config.h`, printed at boot and
  returned as `fw` by `/api/state` (that's how to confirm an update took).
- This file is the single project summary; keep it current.
