"""Hard cases for the tick detector and tracker (ticks_model.py).
Usage: python scen.py [name ...]   (all when none given)"""
from sim_audio import run
import sys
S = {
 'quiet':      dict(tick_amp=15, tock_amp=10),
 'very_quiet': dict(tick_amp=8, tock_amp=6),
 'one_sided':  dict(one_sided=True),
 'double':     dict(double_click=True),
 'out_of_beat':dict(diff_ms=80),
 'no_clock':   dict(tick_amp=0, tock_amp=0, clicks_per_s=1.0),
 'busy_room':  dict(clicks_per_s=3.0, rumble=40),
 'margin4':    dict(tick_amp=15, tock_amp=10, margin_db=4),
 'margin10':   dict(margin_db=10),
 'beat_half':  dict(beat_nom=0.5),
}
names = sys.argv[1:] or list(S)
for k in names:
    trk = run(dur=420, chime_at=200.0, loss_at=150.0, stop_at=None, verbose=False, **S[k])
    acc = sum(1 for p in trk.plot if p[2] is not None)
    miss = sum(1 for p in trk.plot if p[2] is None)
    rates = [round(r['rate'],2) for r in trk.rows if r['rate'] is not None]
    diffs = [round(r['diff_ms'],1) for r in trk.rows if r['diff_ms'] is not None]
    print('%-11s events=%s' % (k, [(round(e[0],1), e[1]) for e in trk.events]))
    print('            acc=%d miss=%d rates=%s diffs=%s one=%s' % (acc, miss, rates, diffs[:3], getattr(trk,'one',None)))
