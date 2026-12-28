# LNcleaner - AGPL-3.0-only
"""Mesure sur de vraies voix chantees, avec un bruit ajoute dont on connait le niveau.
Usage : python bench/evaluate.py dossier_wav [quantite ...]"""
import os, subprocess, sys, tempfile, concurrent.futures as cf
from pathlib import Path
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfilt
from scipy.fft import next_fast_len

ROOT = Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / "lncleaner-separate.exe"
if not EXE.exists(): EXE = EXE.with_suffix("")

def load(p):
    fs, x = wavfile.read(p)
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1)
    return fs, x if x.ndim == 1 else x[:, 0]

def colored(n, fs, slope, seed):
    X = np.fft.rfft(np.random.default_rng(seed).standard_normal(n)); f = np.fft.rfftfreq(n, 1 / fs)
    X *= np.maximum(f, 40) ** (slope / 2); X[f < 20] = 0
    x = np.fft.irfft(X, n); return x / np.std(x)

def noise(kind, n, fs, seed):
    t = np.arange(n) / fs
    if kind == "souffle": return colored(n, fs, -0.5, seed)                       # preampli
    if kind == "ventilo":                                                         # grave, avec ronflement 50 Hz et lente variation
        x = colored(n, fs, -1.6, seed) * (1 + 0.15 * np.sin(2 * np.pi * 0.3 * t))
        for h, a in ((1, .5), (2, .4), (3, .25), (5, .1)): x = x + a * np.sin(2 * np.pi * 50 * h * t)
        return x / np.std(x)
    raise ValueError(kind)

def HIGH(fs): return butter(4, 5000, "high", fs=fs, output="sos")

def frames(x, fs, ms=20):
    n = int(fs * ms / 1000); m = len(x) // n
    return 10 * np.log10(np.mean(x[:m * n].reshape(m, n) ** 2, axis=1) + 1e-14)

def sung(path, count):
    """Trames chantees d'apres les annotations de hauteur (0 = pas de note)."""
    t, f0 = np.loadtxt(path.with_name(path.stem + "_f0.csv"), delimiter=",", unpack=True)
    i = np.searchsorted(t, (np.arange(count) + 0.5) * 0.02).clip(0, len(t) - 1)
    return f0[i] > 0

def one(job):
    """Tous les bruits et toutes les quantites pour une voix."""
    path, cases, tmp = job; out = {}
    fs, v = load(path); L = frames(v, fs); m = sung(path, len(L)); active = 10 * np.log10(np.mean(10 ** (L[m] / 10)))
    v = np.concatenate([np.zeros(fs), v * 10 ** ((-20 - active) / 20)]); n0 = next_fast_len(len(v)); v = np.pad(v, (0, n0 - len(v)))
    a = frames(v, fs); lead = 50
    on = np.zeros(len(a), bool); on[lead:lead + len(m)] = m[:len(a) - lead]
    # Fin de mot : 160 ms apres une note, tant que la voix depasse le bruit de piece de l'enregistrement.
    room = np.percentile(L, 5) - 20 - active
    near = np.convolve(on, np.ones(9))[:len(on)] > 0.5
    tail = near & ~on & (a > room + 10)
    start = on & ~np.roll(on, 2)
    # Pause : loin de toute note, ni souffle ni mot, juste le bruit de la piece et celui qu'on ajoute.
    far = np.convolve(on, np.ones(31), "same") < 0.5
    w = lambda s: Path(tmp) / f"{path.stem}_{s}.wav"
    wavfile.write(w("v"), fs, v.astype(np.float32)); noises = {}
    for kind, snr, amount in cases:
        if kind not in noises: noises[kind] = noise(kind, n0, fs, int(path.stem.split("_")[-1]))
        n = noises[kind] * 10 ** ((-20 - snr) / 20); wavfile.write(w("n"), fs, n.astype(np.float32))
        subprocess.run([str(EXE), str(w("v")), str(w("n")), str(amount), str(w("vo")), str(w("no"))], check=True)
        b, c, d = frames(load(w("vo"))[1], fs), frames(n, fs), frames(load(w("no"))[1], fs)
        late = np.arange(len(a)) > 25; loss = b - a; audible = a > c + 3
        pause = late & far & (a < c - 6)
        # Pompage : mouvements du gain subis par le bruit. Vitesse moyenne, et remontees de plus de 6 dB en pleine pause.
        g = d - c; move = np.abs(np.diff(g, prepend=g[0])) * 50
        up = pause & (g > np.percentile(g, 5) + 6); back = np.sum(up & ~np.roll(up, 1) & np.roll(pause, 1))
        hi = [frames(sosfilt(HIGH(fs), x), fs) for x in (v, load(w("vo"))[1], n, load(w("no"))[1])]
        here = late & on & (hi[0] > hi[2] + 3)      # la voix a vraiment des aigus a ce moment
        out[kind, snr, amount] = dict(hv=(hi[1] - hi[0])[here], hn=(hi[3] - hi[2])[late & on & ~here],
                                      move=move[late], voiced=move[late & on], back=np.array([back]), far=np.array([pause.sum() / 3000]),
                                      nr=(d - c)[pause], on=loss[late & on & audible], start=loss[late & start & audible],
                                      tail=loss[late & tail & audible], under=(d - c)[late & on & audible])
    return out

if __name__ == "__main__":
    files = sorted(Path(sys.argv[1]).rglob("*.wav")); amounts = [int(a) for a in sys.argv[2:]] or [50]
    cases = [(k, s, a) for a in amounts for k in ("souffle", "ventilo") for s in (45, 35, 25)]
    print("pause : reduction mediane / pire 5 % (bruit qui repasse). Voix : perte moyenne | % de trames perdant plus de 6 dB")
    print(f"{'bruit':8} {'S/B':>3} {'qte':>3} | {'pause':>6} {'pire5%':>6} | {'notes':>13} | {'debuts':>13} | {'fins de mots':>13} | sous voix | pompage dB/s total, sous voix, remontees/min | aigus : voix, souffle")
    with tempfile.TemporaryDirectory() as t, cf.ProcessPoolExecutor(max(1, os.cpu_count() * 3 // 4)) as ex:
        r = list(ex.map(one, [(f, cases, t) for f in files]))
    q = lambda x, p: np.percentile(x, p) if len(x) else np.nan
    s = lambda x: f"{np.mean(x):6.1f}|{100 * np.mean(x < -6):5.1f}%"
    for case in cases:
        c = {k: np.concatenate([x[case][k] for x in r]) for k in r[0][case]}
        print(f"{case[0]:8} {case[1]:3} {case[2]:3} | {q(c['nr'],50):6.1f} {q(c['nr'],95):6.1f} | {s(c['on'])} | {s(c['start'])} | {s(c['tail'])} | {np.mean(c['under']):5.1f} | {np.mean(c['move']):5.1f} {np.mean(c['voiced']):5.1f} {c['back'].sum() / c['far'].sum():5.1f} | {np.mean(c['hv']):5.1f} {np.mean(c['hn']):6.1f}")
