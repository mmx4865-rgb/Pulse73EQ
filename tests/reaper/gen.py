"""Generate test WAVs and the ReaScript that renders every case through Pulse73EQ in REAPER."""
import numpy as np, scipy.io.wavfile as wf, os, sys, json
D = sys.argv[1]; os.makedirs(D + "/in", exist_ok=True); os.makedirs(D + "/out", exist_ok=True)

def save(name, sr, x):
    p = f"{D}/in/{name}.wav"; wf.write(p, sr, np.stack([x, x], 1).astype(np.float32)); return p

def sine(sr, f, dbfs, secs=2.0):
    t = np.arange(int(sr * secs)) / sr; return 10 ** (dbfs / 20) * np.sin(2 * np.pi * f * t)

def multitone(sr, secs=3.0):
    t = np.arange(int(sr * secs)) / sr
    return 0.1 * np.sin(2*np.pi*1000*t) + 0.1 * (np.sin(2*np.pi*97*t) + np.sin(2*np.pi*7001*t + 1))

nG = lambda db: (db + 20) / 60
nC = lambda i, n: i / (n - 1)
nR = lambda v, lo, hi: (v - lo) / (hi - lo)
P = dict(Gain=0, HighPass=1, LowFreq=2, LowGain=3, MidFreq=4, MidGain=5, High12k=6, EQIn=7, Phase=8, Iron=9, Output=10)

cases = []
def case(name, inp, sr=48000, params=None, **kw):
    cases.append(dict(name=name, inp=inp, sr=sr, params=params or {}, **kw))

case("flat48", save("multi48", 48000, multitone(48000)))
for f in (40, 100, 1000):
    for lv in (-18, -6, 0, 3, 6):
        case(f"lvl_{f}_{lv}", save(f"sine_{f}_{lv}", 48000, sine(48000, f, lv)))
for g in (-20, 0, 10, 20, 25, 30, 40):
    case(f"gain_{g}", f"{D}/in/sine_1000_-18.wav" if os.path.exists(f"{D}/in/sine_1000_-18.wav") else save("sine_1000_-18", 48000, sine(48000, 1000, -18)),
         params={P["Gain"]: nG(g)})
eqp = {P["HighPass"]: nC(2, 5), P["LowFreq"]: nC(2, 5), P["LowGain"]: nR(6, -16, 16),
       P["MidFreq"]: nC(4, 7), P["MidGain"]: nR(6, -18, 18), P["High12k"]: nR(6, -16, 16)}
for f in (40, 80, 200, 1000, 3200, 10000, 16000):
    case(f"eq_{f}", save(f"sine_{f}_-24", 48000, sine(48000, f, -24)), params=eqp)
# automation: GAIN 0 dB -> +20 dB as a step at 1.0 s
case("auto", save("sine_200_-24", 48000, sine(48000, 200, -24)), auto=[[0.0, nG(0)], [1.0, nG(20)]])
# save project, re-open it, render again
stp = {P["Gain"]: nG(15), P["MidFreq"]: nC(3, 7), P["MidGain"]: nR(-4.5, -18, 18), P["Iron"]: nR(150, 0, 200)}
case("state_a", save("sine_523_-6", 48000, sine(48000, 523, -6, 1.5)), params=stp, saveproj=f"{D}/state.rpp")
case("state_b", f"{D}/in/sine_523_-6.wav", reopen=f"{D}/state.rpp")
for sr in (44100, 96000):
    case(f"flat{sr//1000}", save(f"multi{sr//1000}", sr, multitone(sr)), sr=sr)
json.dump(cases, open(f"{D}/cases.json", "w"), indent=1)

def lua_val(v):
    if isinstance(v, dict): return "{" + ",".join(f"[{int(k)}]={lua_val(x)}" for k, x in v.items()) + "}"
    if isinstance(v, list): return "{" + ",".join(lua_val(x) for x in v) + "}"
    if isinstance(v, str): return '"' + v + '"'
    return repr(v)
lua = ["CASES = {"]
for c in cases:
    lua.append("{" + ",".join(f"{k}={lua_val(v)}" for k, v in c.items()) + "},")
lua.append("}")
lua.append(f'OUTDIR = "{D}/out"')
lua.append(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "render.lua")).read())
open(f"{D}/run.lua", "w").write("\n".join(lua))
print(len(cases), "cases")
