import numpy as np, scipy.io.wavfile as wf, json, sys, re
D = sys.argv[1]; REF = sys.argv[2]   # REF: StudioPulse host result (core-equal) text
cases = {c["name"]: c for c in json.load(open(f"{D}/cases.json"))}
def rd(p):
    sr, x = wf.read(p); return sr, x[:, 0].astype(np.float64) if x.ndim > 1 else x.astype(np.float64)
def tone(x, f, sr, start, n):
    t = np.arange(n) / sr; return 2 * abs(np.sum(x[start:start+n] * np.exp(-2j*np.pi*f*t))) / n
db = lambda v: 20*np.log10(max(v, 1e-12))
def thd(x, f, sr):
    n = int(np.floor(0.5*f)/f*sr); s = len(x) - n - int(0.05*sr)
    h = [tone(x, k*f, sr, s, n) if k*f < sr/2 else 0 for k in range(1, 10)]
    return db(h[0]/np.sqrt(2)), 100*np.sqrt(sum(v*v for v in h[1:]))/h[0], db(h[1]/h[0]), db(h[2]/h[0])

ref = open(REF).read()
refL = {(int(m[0]), int(m[1])): (float(m[2]), float(m[3])) for m in re.findall(r"(\d+)Hz\s+([+-]\d+)dBFS \|\s+([+-][\d.]+) dBFS\s+([\d.]+)%", ref)}
refE = {int(m[0]): float(m[1]) for m in re.findall(r"\s(\d+) Hz: StudioPulse\s+([+-][\d.]+) dB", ref)}
refG = {int(m[0]): (float(m[1]), float(m[2])) for m in re.findall(r"GAIN\s+([+-]\d+) dB -> out\s+([+-][\d.]+) dBFS, THD\s+([\d.]+)%", ref)}
fails = []
def check(ok, msg):
    if not ok: fails.append(msg)

print("[A] alignment (REAPER delay compensation) and flat response")
for name in ("flat48", "flat44", "flat96"):
    sr, y = rd(f"{D}/out/{name}.wav"); _, x = rd(cases[name]["inp"])
    n = min(len(x), len(y)); mid = slice(n//3, n//3 + sr//2)
    lags = range(-100, 101)
    c = [np.dot(x[mid], np.roll(y, -l)[mid]) for l in lags]; lag = list(lags)[int(np.argmax(c))]
    lv = [db(tone(y, f, sr, n//3, sr//2)/tone(x, f, sr, n//3, sr//2)) for f in (97, 1000, 7001)]
    print(f"  {name}: {sr} Hz, offset {lag:+d} samples, level change 97 Hz {lv[0]:+.2f} / 1 kHz {lv[1]:+.2f} / 7 kHz {lv[2]:+.2f} dB")
    check(lag == 0, f"{name} misaligned by {lag}"); check(max(map(abs, lv)) < 0.5, f"{name} not flat")
    head = np.max(np.abs(y[:100]))
    print(f"           first 100 samples peak {head:.4f} (start of file)")

print("\n[B] level sweep, GAIN 0: REAPER vs StudioPulse host")
for f in (40, 100, 1000):
    for lv in (-18, -6, 0, 3, 6):
        sr, y = rd(f"{D}/out/lvl_{f}_{lv}.wav"); L, T, h2, h3 = thd(y, f, sr); rl, rt = refL[(f, lv)]
        print(f"  {f:5d} Hz {lv:+3d} dBFS: REAPER {L:+6.1f} dBFS {T:7.3f}%  | StudioPulse {rl:+6.1f} dBFS {rt:7.3f}%")
        check(abs(L - rl) < 0.2 and abs(T - rt) < max(0.01, 0.25*rt), f"level sweep {f}/{lv}")

print("\n[C] GAIN knob (1 kHz, -18 dBFS in)")
for g in (-20, 0, 10, 20, 25, 30, 40):
    sr, y = rd(f"{D}/out/gain_{g}.wav"); L, T, h2, h3 = thd(y, 1000, sr); rl, rt = refG[g]
    pk = np.max(np.abs(y))
    print(f"  GAIN {g:+3d}: REAPER {L:+6.1f} dBFS {T:7.3f}% peak {db(pk):+5.1f} dBFS | StudioPulse {rl:+6.1f} dBFS {rt:7.3f}%")
    check(abs(L - rl) < 0.2 and abs(T - rt) < max(0.01, 0.25*rt), f"gain {g}")

print("\n[D] EQ (HPF 80, LOW 60 +6, MID 3.2k +6, HIGH +6)")
for f in (40, 80, 200, 1000, 3200, 10000, 16000):
    sr, y = rd(f"{D}/out/eq_{f}.wav"); L = thd(y, f, sr)[0] + 27
    print(f"  {f:6d} Hz: REAPER {L:+6.2f} dB | StudioPulse {refE[f]:+6.2f} dB")
    check(abs(L - refE[f]) < 0.1, f"eq {f}")

print("\n[E] automation GAIN 0 -> +20 dB step at 1.0 s")
sr, y = rd(f"{D}/out/auto.wav"); d = np.abs(np.diff(y))
i0 = int(1.0*sr)
before, around, after = np.max(d[i0-4000:i0-500]), np.max(d[i0-500:i0+4000]), np.max(d[i0+4000:i0+20000])
l1 = db(tone(y, 200, sr, i0-12000, 9600)); l2 = db(tone(y, 200, sr, i0+12000, 9600))
print(f"  level before {l1:+.1f} dB, after {l2:+.1f} dB (step {l2-l1:+.1f} dB)")
print(f"  largest sample step: before {before:.4f}, during change {around:.4f}, after {after:.4f}")
check(abs((l2-l1) - 20) < 0.3, "automation did not change gain by 20 dB")
check(around <= after*1.05, "click during automation")

print("\n[F] save project -> reopen -> render")
_, a = rd(f"{D}/out/state_a.wav"); _, b = rd(f"{D}/out/state_b.wav")
md = np.max(np.abs(a - b)); print(f"  max difference {md:.2e}")
check(md < 1e-4, "reopened project sounds different")

print("\n" + ("ALL CHECKS PASSED" if not fails else "FAILURES: " + "; ".join(fails)))
