#!/usr/bin/env python3
"""Fill the simulator's SD card folder with demo content: three short original chiptune tracks
(synthesised here, free to use), a welcome note and a sample playlist. Existing files are kept."""
import math, os, random, shutil, struct, subprocess, sys, wave

try:
    import numpy as np
except ImportError:
    np = None

root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "sdcard")
os.makedirs(os.path.join(root, "music"), exist_ok=True)
os.makedirs(os.path.join(root, "notes"), exist_ok=True)
os.makedirs(os.path.join(root, "playlists"), exist_ok=True)
SR = 44100

def note_hz(n): return 440.0 * 2 ** ((n - 69) / 12)

def track(seed, bpm, key, prog, lead_scale, bars=24, wave_lead="square"):
    rnd = random.Random(seed)
    beat = 60.0 / bpm
    step = beat / 4
    total = int(bars * 16 * step * SR) + SR
    L = np.zeros(total); R = np.zeros(total)
    def env(n, a=0.005, r=0.08):
        t = np.arange(n) / SR
        e = np.minimum(1, t / a) * np.exp(-t / r)
        return e
    def osc(kind, f, n, ph=0.0):
        t = np.arange(n) / SR
        x = (t * f + ph) % 1.0
        if kind == "square": return np.where(x < 0.5, 1.0, -1.0) * 0.6
        if kind == "pulse": return np.where(x < 0.25, 1.0, -1.0) * 0.6
        if kind == "saw": return (2 * x - 1) * 0.6
        if kind == "tri": return (4 * np.abs(x - 0.5) - 1)
        return np.sin(2 * math.pi * x)
    def add(buf, start, sig, gain, pan=0.0):
        s = int(start * SR); e = min(total, s + len(sig))
        if e <= s: return
        L[s:e] += sig[: e - s] * gain * (1 - pan); R[s:e] += sig[: e - s] * gain * (1 + pan)
    melody = []
    deg = 0
    for b in range(bars):
        chord = prog[b % len(prog)]
        bt = b * 16 * step
        # bass: root on 8ths with an octave jump
        for i in range(8):
            n = key - 24 + chord + (12 if i % 4 == 3 else 0)
            sig = osc("tri", note_hz(n), int(step * 2 * SR)) * env(int(step * 2 * SR), 0.003, 0.25)
            add(L, bt + i * step * 2, sig, 0.30)
        # arpeggio
        for i in range(16):
            n = key + chord + [0, 4 if chord % 12 in (0, 5, 7) else 3, 7, 12][i % 4]
            sig = osc("pulse", note_hz(n), int(step * SR)) * env(int(step * SR), 0.002, 0.05)
            add(L, bt + i * step, sig, 0.07, pan=0.35 if i % 2 else -0.35)
        # lead from bar 4
        if b >= 4 and (b // 4) % 3 != 2:
            i = 0
            while i < 16:
                ln = rnd.choice([2, 2, 4, 4, 6, 8]) if i % 2 == 0 else 2
                ln = min(ln, 16 - i)
                if rnd.random() < 0.82:
                    deg = max(-3, min(9, deg + rnd.choice([-2, -1, -1, 0, 1, 1, 2, 3])))
                    oct_, d = divmod(deg, len(lead_scale))
                    n = key + 12 + chord * 0 + lead_scale[d] + 12 * oct_
                    n_s = int(ln * step * SR)
                    vib = 1 + 0.004 * np.sin(2 * math.pi * 5.5 * np.arange(n_s) / SR)
                    t = np.arange(n_s) / SR
                    ph = np.cumsum(note_hz(n) * vib) / SR
                    x = ph % 1.0
                    sig = (np.where(x < 0.5, 1.0, -1.0) if wave_lead == "square" else (2 * x - 1)) * 0.55
                    sig *= np.minimum(1, t / 0.01) * np.exp(-t / (0.9 * ln * step + 0.05))
                    add(L, bt + i * step, sig, 0.17, pan=0.1)
                    add(L, bt + i * step + step * 1.5, sig, 0.05, pan=-0.5)  # echo
                i += ln
        # drums
        for i in range(16):
            t0 = bt + i * step
            if i % 4 == 0:  # kick
                n_s = int(0.18 * SR); t = np.arange(n_s) / SR
                f = 50 + 110 * np.exp(-t / 0.03)
                sig = np.sin(2 * math.pi * np.cumsum(f) / SR) * np.exp(-t / 0.09)
                add(L, t0, sig, 0.55)
            if i % 8 == 4:  # snare
                n_s = int(0.16 * SR); t = np.arange(n_s) / SR
                sig = (np.random.RandomState(seed + b * 16 + i).uniform(-1, 1, n_s) * 0.7 + np.sin(2 * math.pi * 190 * t) * 0.4) * np.exp(-t / 0.05)
                add(L, t0, sig, 0.30)
            if i % 2 == 1 or rnd.random() < 0.2:  # hat
                n_s = int(0.04 * SR); t = np.arange(n_s) / SR
                nz = np.random.RandomState(seed * 7 + b * 16 + i).uniform(-1, 1, n_s)
                sig = np.diff(np.concatenate([[0], nz])) * np.exp(-t / 0.012)
                add(L, t0, sig, 0.10, pan=0.25)
    # fade in / out, normalise
    fade = int(2.5 * SR)
    for ch in (L, R):
        ch[:int(0.02 * SR)] *= np.linspace(0, 1, int(0.02 * SR))
        ch[-fade:] *= np.linspace(1, 0, fade)
    peak = max(np.abs(L).max(), np.abs(R).max()) or 1
    st = np.stack([L, R], 1) / peak * 0.89
    return (st * 32767).astype("<i2")

def write_wav(path, data):
    with wave.open(path, "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes(data.tobytes())

songs = [
    ("Neon Drive", 0, 128, 57, [0, 8, 3, 10], [0, 3, 5, 7, 10], "square", "mp3"),
    ("Midnight Grid", 1, 112, 52, [0, -4, 3, -2], [0, 2, 3, 5, 7, 8, 10], "saw", "flac"),
    ("Pixel Tide", 2, 140, 60, [0, 5, 7, 5], [0, 2, 4, 7, 9], "square", "aac"),
]
if np is None:
    print("numpy is not installed: skipping the demo songs (pip install numpy)")
    songs = []
ff = shutil.which("ffmpeg")
for title, seed, bpm, key, prog, scale, lead, fmt in songs:
    base = os.path.join(root, "music", f"WAVE OS Demo - {title}")
    if any(os.path.exists(f"{base}.{e}") for e in ("mp3", "flac", "aac", "wav")):
        continue
    data = track(seed + 11, bpm, key, prog, scale, wave_lead=lead)
    wav = base + ".wav"
    write_wav(wav, data)
    if ff:
        out = f"{base}.{fmt}"
        codec = {"mp3": ["-c:a", "libmp3lame", "-b:a", "160k"], "flac": ["-c:a", "flac"], "aac": ["-c:a", "aac", "-b:a", "128k", "-f", "adts"]}[fmt]
        meta = ["-metadata", f"title={title}", "-metadata", "artist=WAVE OS Demo", "-metadata", "album=Simulator Demos"]
        if subprocess.run([ff, "-loglevel", "error", "-y", "-i", wav] + codec + meta + [out]).returncode == 0:
            os.remove(wav)
    print("demo song:", title)

note = os.path.join(root, "notes", "welcome.txt")
if not os.path.exists(note):
    open(note, "w").write(
        "# Welcome to the WAVE OS simulator\n\n"
        "This is the real WAVE OS firmware running on your PC.\n"
        "This folder is the virtual SD card: drop .mp3 / .flac / .aac / .wav\n"
        "files into music/ and they show up in MUSIC.\n\n"
        "Esc = back, arrows = Fn + ; . , /\n"
        "F1 = G0 button, F5 = shake, F12 = screenshot\n")
pl = os.path.join(root, "playlists", "demo.m3u")
if not os.path.exists(pl) and songs:
    names = sorted(os.listdir(os.path.join(root, "music")))
    open(pl, "w").write("".join(f"/music/{n}\n" for n in names if n.startswith("WAVE OS Demo")))
print("SD card ready:", os.path.abspath(root))
