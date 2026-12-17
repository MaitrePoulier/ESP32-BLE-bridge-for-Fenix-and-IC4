"""Mesure au micro du niveau du buzzer en fonction de la fréquence.
usage: measure.py duties.json out.json
duties.json : {"freq": duty, ...} (duty 13 bits). Écrit {"freq": {"dBA":..,"dBf":..,"peak":..}}
"""
import json, subprocess, sys, time, wave
import numpy as np
import serial

SRC = "alsa_input.usb-046d_C922_Pro_Stream_Webcam_C8F7BECF-02.analog-stereo"
RATE = 32000
TONE_MS, GAP_MS = 350, 250
SYNC_F, SYNC_D = 4000, 1200
WAV = "/tmp/buzzer_rec.wav"

duties = {int(k): int(v) for k, v in json.load(open(sys.argv[1])).items()}
freqs = sorted(duties)

s = serial.Serial("/dev/ttyUSB0", 115200, timeout=0.2)
s.dtr = False; s.rts = True; time.sleep(0.1); s.rts = False
time.sleep(0.8); s.reset_input_buffer()

def cmd(f, d, ms):
    s.write(f"T {f} {d} {ms}\n".encode())
    end = time.time() + ms / 1000 + 2
    while time.time() < end:
        l = s.readline().decode(errors="replace")
        if "OK" in l: return
    raise RuntimeError(f"pas de réponse pour {f} Hz")

cmd(100, 0, 10)  # entre en mode commande (son nul)

rec = subprocess.Popen(["parecord", f"--device={SRC}", f"--rate={RATE}", "--channels=1",
                        "--format=s16le", "--file-format=wav", WAV])
time.sleep(1.0)
t0 = time.time()
cmd(SYNC_F, SYNC_D, 300)
time.sleep(0.5)
starts = []
for f in freqs:
    starts.append(time.time() - t0)
    cmd(f, duties[f], TONE_MS)
    time.sleep(GAP_MS / 1000)
time.sleep(2.0)
rec.terminate(); rec.wait()
s.close()

w = wave.open(WAV); x = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(float) / 32768
assert w.getframerate() == RATE

def band(seg, f, bw=60):
    sp = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
    fr = np.fft.rfftfreq(len(seg), 1 / RATE)
    return sp, fr, sp[(fr > f - bw) & (fr < f + bw)].sum()

# Synchro : premier bloc de 10 ms où le 4 kHz dépasse nettement le bruit
blk = RATE // 100
e = np.array([band(x[i:i + blk], SYNC_F, 300)[2] for i in range(0, len(x) - blk, blk)])
noise = np.median(e[:50])
onset = np.argmax(e > noise * 1000) * blk / RATE
print(f"synchro à {onset:.3f} s")

def aweight(f):
    f2 = f ** 2
    ra = 12194 ** 2 * f2 ** 2 / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2)) * (f2 + 12194 ** 2))
    return ra ** 2 * 10 ** (2.0 / 10)

nseg = x[int((onset - 0.6) * RATE):int((onset - 0.1) * RATE)]
out = {}
for f, st in zip(freqs, starts):
    a = int((onset + st + 0.08) * RATE); b = a + int(0.22 * RATE)
    seg = x[a:b]
    sp, fr, pf = band(seg, f)
    m = (fr > 200) & (fr < 15000)
    pa = (sp[m] * aweight(fr[m])).sum()
    nsp = np.abs(np.fft.rfft(nseg[:len(seg)] * np.hanning(len(seg)))) ** 2
    na = (nsp[m] * aweight(fr[m])).sum()
    z = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 20)); zf = np.fft.rfftfreq(1 << 20, 1 / RATE)
    k = np.where((zf > f * 0.95) & (zf < f * 1.05))[0]; fm = zf[k[np.argmax(z[k])]]
    out[f] = {"fm": float(fm), "cents": float(1200 * np.log2(fm / f)), "dBA": 10 * np.log10(max(pa - na, 1e-12)), "dBf": 10 * np.log10(pf + 1e-12),
              "peak": float(np.abs(seg).max())}
    print(f"{f:5d} Hz duty {duties[f]:5d}  {out[f]['dBA']:6.1f} dBA  {out[f]['dBf']:6.1f} dBf  crête {out[f]['peak']:.2f}  {out[f]['fm']:7.1f} Hz {out[f]['cents']:+5.1f} c")
na=na
print(f"bruit de fond {10*np.log10(na+1e-12):.1f} dBA")
json.dump(out, open(sys.argv[2], "w"), indent=1)
