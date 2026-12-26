#!/usr/bin/env python3
"""
Generuje (syntetyzuje) wszystkie dźwięki gry do assets/sounds/*.wav (mono, 44.1 kHz, 16 bit).
Bez zewnętrznych nagrań – szum filtrowany, rezonanse, obwiednie.   Uruchom: python3 tools/make_sounds.py
"""
import os
import wave
import numpy as np

SR = 44100
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'sounds')
rng = np.random.default_rng(2000)


# dźwięki z prawdziwych nagrań CC0 (assets/sounds/CREDITS.txt) – generator ich nie nadpisuje
RECORDED = {'amb_day', 'amb_wind', 'rain', 'amb_night', 'engine_idle', 'engine_start', 'van_door_open', 'van_door_close',
            'garage_open', 'garage_close', 'cab_door', 'rack_door', 'box_drop', 'box_pick', 'unplug'} | \
           {'%s_%d' % (b, k) for b in ('step_gravel', 'step_concrete', 'step_grass', 'step_metal', 'step_snow', 'ladder') for k in range(4)}


def save(name, x, gain=0.9):
    if name in RECORDED and os.path.exists(os.path.join(OUT, name + '.wav')):
        return
    x = np.asarray(x, np.float64)
    m = np.max(np.abs(x)) + 1e-9
    x = x / m * gain
    os.makedirs(OUT, exist_ok=True)
    with wave.open(os.path.join(OUT, name + '.wav'), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767).astype(np.int16).tobytes())


def t(sec):
    return np.arange(int(sec * SR)) / SR


def noise(sec):
    return rng.standard_normal(int(sec * SR))


def onepole_lp(x, fc):
    a = np.exp(-2 * np.pi * fc / SR)
    y = np.empty_like(x)
    acc = 0.0
    for i in range(len(x)):
        acc = (1 - a) * x[i] + a * acc
        y[i] = acc
    return y


def lp(x, fc, order=2):
    # szybki filtr dolnoprzepustowy przez FFT (płynne zbocze)
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    H = 1 / np.sqrt(1 + (f / fc) ** (2 * order))
    return np.fft.irfft(X * H, len(x))


def hp(x, fc, order=2):
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    H = 1 / np.sqrt(1 + (fc / np.maximum(f, 1e-3)) ** (2 * order))
    return np.fft.irfft(X * H, len(x))


def bp(x, fc, q=4.0):
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    H = 1 / (1 + (q * (f / fc - fc / np.maximum(f, 1e-3))) ** 2)
    return np.fft.irfft(X * H, len(x))


def env_exp(sec, decay, attack=0.002):
    tt = t(sec)
    e = np.exp(-tt / decay)
    a = np.minimum(1, tt / max(attack, 1e-5))
    return e * a


def resonances(sec, freqs, decays, amps):
    tt = t(sec)
    y = np.zeros_like(tt)
    for f, d, a in zip(freqs, decays, amps):
        y += a * np.sin(2 * np.pi * f * tt + rng.uniform(0, 6.28)) * np.exp(-tt / d)
    return y


def loopify(x, fade=0.5):
    """bezszwowa pętla: przenikanie końca w początek"""
    n = int(fade * SR)
    a = x[:n].copy()
    b = x[-n:].copy()
    w = np.linspace(0, 1, n)
    x = x[:-n].copy()
    x[:n] = a * w + b * (1 - w)
    return x


def mix_at(dst, src, pos):
    p = int(pos * SR)
    n = min(len(src), len(dst) - p)
    if n > 0:
        dst[p:p + n] += src[:n]


# ------------------------------------------------------------------ otoczenie
def wind(sec, base=300, gust=0.5):
    n = noise(sec + 1)
    w = lp(n, base, 2)
    tt = t(sec + 1)
    mod = 0.6 + gust * 0.4 * (np.sin(2 * np.pi * tt / 7.3) + 0.6 * np.sin(2 * np.pi * tt / 3.1 + 1))
    return (w * mod)[:int(sec * SR)]


def bird_chirp(f0, dur):
    tt = t(dur)
    sweep = f0 * (1 + 0.35 * np.sin(np.pi * tt / dur) ** 2) * (1 + 0.04 * np.sin(2 * np.pi * 38 * tt))
    ph = 2 * np.pi * np.cumsum(sweep) / SR
    e = np.sin(np.pi * tt / dur) ** 2
    return np.sin(ph) * e


def amb_day():
    sec = 24
    x = wind(sec, 250, 0.4) * 0.5
    for _ in range(26):
        pos = rng.uniform(0.2, sec - 1.5)
        f0 = rng.choice([2600, 3200, 3900, 4500])
        g = rng.uniform(0.05, 0.16)
        k = rng.integers(2, 6)
        for j in range(k):
            mix_at(x, bird_chirp(f0 * rng.uniform(0.9, 1.15), rng.uniform(0.05, 0.14)) * g, pos + j * rng.uniform(0.09, 0.18))
    save('amb_day', loopify(x), 0.5)


def amb_night():
    sec = 20
    x = wind(sec, 180, 0.3) * 0.35
    tt = t(sec)
    for k in range(5):   # świerszcze: modulowany ton ~4.5 kHz w seriach
        f = rng.uniform(4200, 5200)
        rate = rng.uniform(14, 22)
        burst = (np.sin(2 * np.pi * rate * tt + k) > 0.2).astype(float)
        series = (np.sin(2 * np.pi * tt / rng.uniform(1.2, 2.2) + k * 2) > -0.2).astype(float)
        x += np.sin(2 * np.pi * f * tt) * lp(burst * series, 200, 1) * rng.uniform(0.02, 0.05)
    save('amb_night', loopify(x), 0.4)


def amb_wind():
    save('amb_wind', loopify(wind(20, 600, 0.9) + hp(noise(20), 2000) * 0.03), 0.6)


def rain():
    sec = 16
    x = lp(hp(noise(sec), 400), 6000) * 0.4
    for _ in range(1600):   # pojedyncze krople
        d = resonances(0.03, [rng.uniform(1800, 4500)], [0.006], [1.0]) * rng.uniform(0.05, 0.3)
        mix_at(x, d, rng.uniform(0, sec - 0.05))
    save('rain', loopify(x), 0.55)


# ------------------------------------------------------------------ kroki
def step_gravel(k):
    sec = 0.32
    x = np.zeros(int(sec * SR))
    for _ in range(60):   # chrzęst: wiele drobnych kamyków
        g = hp(noise(0.012), 1500) * env_exp(0.012, 0.003) * rng.uniform(0.2, 1.0)
        mix_at(x, g, rng.uniform(0, 0.12) ** 1.5 * 1.8)
    x += lp(noise(sec), 300) * env_exp(sec, 0.03) * 0.8   # uderzenie pięty
    save('step_gravel_%d' % k, x, 0.5)


def step_grass(k):
    sec = 0.3
    x = bp(noise(sec), rng.uniform(2500, 3500), 1.0) * env_exp(sec, 0.06, 0.02)
    x += lp(noise(sec), 250) * env_exp(sec, 0.025) * 0.6
    save('step_grass_%d' % k, x, 0.35)


def step_concrete(k):
    sec = 0.25
    x = lp(noise(sec), 900) * env_exp(sec, 0.018) + hp(noise(sec), 3000) * env_exp(sec, 0.006) * 0.3
    save('step_concrete_%d' % k, x, 0.45)


def step_metal(k):
    sec = 0.5
    x = resonances(sec, [rng.uniform(380, 460), rng.uniform(1100, 1300), rng.uniform(2300, 2700), 3700], [0.08, 0.05, 0.03, 0.02], [1, 0.6, 0.4, 0.2])
    x = x * 0.5 + lp(noise(sec), 700) * env_exp(sec, 0.02)
    save('step_metal_%d' % k, x, 0.45)


def step_snow(k):
    sec = 0.35
    x = np.zeros(int(sec * SR))
    for _ in range(90):   # skrzypienie śniegu
        g = bp(noise(0.006), rng.uniform(1500, 3500), 3) * rng.uniform(0.2, 1.0)
        mix_at(x, g, rng.uniform(0, 0.2))
    x *= env_exp(sec, 0.12, 0.03)
    save('step_snow_%d' % k, x, 0.4)


def ladder(k):
    sec = 0.6
    x = resonances(sec, [rng.uniform(520, 600), rng.uniform(1500, 1700), 2900, 4100], [0.15, 0.08, 0.05, 0.03], [1, 0.7, 0.4, 0.25])
    x += lp(noise(sec), 1500) * env_exp(sec, 0.01) * 1.5
    save('ladder_%d' % k, x, 0.5)


# ------------------------------------------------------------------ mechanika
def creak(sec, f0=180, f1=260):
    tt = t(sec)
    f = f0 + (f1 - f0) * tt / sec + 15 * np.sin(2 * np.pi * 6 * tt)
    pulses = np.sin(2 * np.pi * np.cumsum(f) / SR)
    pulses = np.sign(pulses) * np.abs(pulses) ** 6
    return bp(pulses, 900, 2) * np.sin(np.pi * tt / sec)


def garage_door(opening):
    sec = 2.6
    x = creak(sec, 140, 220) * 0.35 + lp(noise(sec), 250) * 0.35 * np.sin(np.pi * t(sec) / sec)
    clunk = resonances(0.8, [95, 210, 640], [0.25, 0.15, 0.08], [1, 0.6, 0.3]) + lp(noise(0.8), 400) * env_exp(0.8, 0.03)
    mix_at(x, clunk * 1.4, sec - 0.8 if opening else sec - 0.8)
    save('garage_open' if opening else 'garage_close', x, 0.8)


def cabinet_door(name, f=420):
    sec = 0.7
    x = resonances(sec, [f, f * 2.7, f * 5.1], [0.12, 0.06, 0.03], [1, 0.5, 0.25]) * 0.6 + lp(noise(sec), 800) * env_exp(sec, 0.015)
    save(name, x, 0.6)


def van_door(name, close):
    sec = 0.9
    if close:
        x = lp(noise(sec), 300) * env_exp(sec, 0.05) * 2 + resonances(sec, [70, 140, 380], [0.2, 0.12, 0.05], [1, 0.5, 0.3])
        mix_at(x, hp(noise(0.03), 2000) * env_exp(0.03, 0.008) * 0.4, 0.02)   # zamek
    else:
        x = hp(noise(0.06), 1500) * env_exp(0.06, 0.012) * 0.6   # klamka
        x = np.concatenate([x, lp(noise(0.5), 500) * env_exp(0.5, 0.15) * 0.25, np.zeros(int(0.34 * SR))])
    save(name, x, 0.7)


def van_slide():
    sec = 1.3
    x = lp(noise(sec), 700) * np.sin(np.pi * t(sec) / sec) * 0.6
    mix_at(x, resonances(0.5, [90, 230], [0.15, 0.06], [1, 0.5]) + lp(noise(0.5), 300) * env_exp(0.5, 0.04) * 2, sec - 0.5)
    save('van_slide', x, 0.7)


def engine_idle():
    # 4-cylindrowy diesel 2.3 ~800 obr/min: zapłony 26.7 Hz + harmoniczne, klekot wtrysku
    sec = 4.0
    tt = t(sec)
    f = 800 / 60 * 2
    x = np.zeros_like(tt)
    for h, a in ((1, 1.0), (2, 0.7), (3, 0.45), (4, 0.35), (6, 0.2), (8, 0.12)):
        x += a * np.sin(2 * np.pi * f * h * tt + h)
    knock = (np.sin(2 * np.pi * f * tt) > 0.97).astype(float)
    x += lp(hp(noise(sec), 1500) * lp(knock, 300, 1) * 8, 5000) * 0.4
    x += lp(noise(sec), 120) * 0.5
    save('engine_idle', loopify(x, 0.25), 0.7)


def engine_start():
    sec = 2.2
    tt = t(sec)
    crank = np.sin(2 * np.pi * 9 * tt) > 0
    x = lp(noise(sec), 600) * lp(crank.astype(float), 50, 1) * (tt < 1.1)
    f = 900 / 60 * 2
    run = sum(a * np.sin(2 * np.pi * f * h * tt) for h, a in ((1, 1.0), (2, 0.7), (3, 0.4), (4, 0.3)))
    x += run * np.clip((tt - 0.9) * 3, 0, 1) * (1 + 0.5 * np.exp(-(tt - 1.1) * 4) * (tt > 1.1))
    save('engine_start', x, 0.8)


def horn():
    sec = 0.6
    tt = t(sec)
    x = sum(np.sign(np.sin(2 * np.pi * f * tt)) * 0.5 for f in (420, 520))
    x = lp(x, 2500) * np.minimum(1, tt / 0.02) * np.minimum(1, (sec - tt) / 0.05)
    save('horn', x, 0.6)


def plug_click():
    x = resonances(0.05, [3200, 5200], [0.008, 0.005], [0.5, 0.3])
    x[:1323] += hp(noise(0.03), 2500) * env_exp(0.03, 0.004)
    save('plug', x, 0.6)
    y = hp(noise(0.05), 1800) * env_exp(0.05, 0.01) * 0.7
    save('unplug', y, 0.5)


def box(name, heavy):
    sec = 0.4
    x = lp(noise(sec), 350 if heavy else 600) * env_exp(sec, 0.05 if heavy else 0.03) + bp(noise(sec), 1200, 1) * env_exp(sec, 0.02) * 0.4
    save(name, x, 0.7)


def winch():
    sec = 2.0
    x = np.zeros(int(sec * SR))
    for k in range(int(sec * 11)):   # zapadka grzechotki
        mix_at(x, resonances(0.05, [2400, 3600], [0.01, 0.006], [1, 0.5]) + hp(noise(0.05), 3000) * env_exp(0.05, 0.004), k / 11)
    x += lp(noise(sec), 200) * 0.2
    save('winch', loopify(x, 0.1), 0.5)


def dig():
    sec = 0.6
    x = lp(noise(sec), 500) * env_exp(sec, 0.12, 0.03) + hp(noise(sec), 2500) * env_exp(sec, 0.04) * 0.3
    save('dig', x, 0.6)


def ui_click():
    x = resonances(0.04, [1800, 3600], [0.006, 0.004], [1, 0.4])
    save('ui_click', x, 0.35)
    tt = t(0.35)
    y = np.sin(2 * np.pi * 880 * tt) * np.exp(-tt / 0.12) * 0.6 + np.sin(2 * np.pi * 1320 * tt) * np.exp(-tt / 0.09) * 0.4
    save('notify', y, 0.35)


def wiertarka():
    sec = 1.2
    tt = t(sec)
    f = 190
    x = sum(a * np.sin(2 * np.pi * f * h * tt + h) for h, a in ((1, .7), (2, .5), (3, .45), (5, .3), (8, .2)))   # silnik i przekładnia
    hit = (np.sin(2 * np.pi * 46 * tt) > 0.8).astype(float)
    x += lp(hp(noise(sec), 900) * lp(hit, 500, 1), 4500) * 2.6 + lp(noise(sec), 1500) * 0.35   # udar w murze
    save('wiertarka', loopify(x, 0.15), 0.6)


def klucz():
    sec = 0.42
    x = np.zeros(int(sec * SR))
    for k in range(9):   # grzechotka
        mix_at(x, resonances(0.05, [3100, 4700, 6900], [0.007, 0.005, 0.003], [1, 0.6, 0.3]) + hp(noise(0.05), 3500) * env_exp(0.05, 0.003) * 0.5, 0.02 + k * 0.04)
    save('klucz', x, 0.5)


if __name__ == '__main__':
    amb_day(); amb_night(); amb_wind(); rain()
    for k in range(4):
        step_gravel(k); step_grass(k); step_concrete(k); step_metal(k); step_snow(k); ladder(k)
    garage_door(True); garage_door(False)
    cabinet_door('cab_door', 380); cabinet_door('rack_door', 520)
    van_door('van_door_open', False); van_door('van_door_close', True); van_slide()
    engine_idle(); engine_start(); horn()
    plug_click(); box('box_pick', False); box('box_drop', True); winch(); dig(); ui_click(); wiertarka(); klucz()
    print('zapisano dźwięki w', OUT)
