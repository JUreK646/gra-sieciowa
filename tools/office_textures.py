"""Tekstury wnętrz siedziby (własne, generowane): dębowy parkiet, fornir, wykładzina, gres + atlas grafik (monitory, plakaty, tablice).
Uruchomienie: python3 tools/office_textures.py"""
import math, os
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
N = 1024
rng = np.random.default_rng(7)
fy, fx = np.meshgrid(np.fft.fftfreq(N) * N, np.fft.fftfreq(N) * N, indexing='ij')


def noise(sx, sy, power=1.0, seed=0):
    """szum bezszwowy; sx, sy – ile „fal” na kafel w poziomie i pionie (większe = drobniejszy)"""
    r = np.random.default_rng(seed)
    f = np.fft.fft2(r.standard_normal((N, N)))
    e = np.exp(-((np.abs(fx) / sx) ** 2 + (np.abs(fy) / sy) ** 2) ** power)
    v = np.real(np.fft.ifft2(f * e))
    v -= v.mean()
    return v / v.std()


def normal(h, k):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * k
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * k
    n = np.stack([-dx, dy, np.ones_like(h)], -1)     # konwencja OpenGL (Y w górę)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * 0.5 + 0.5


def save(name, alb, nrm, rough, ao=None, metal=0.0):
    d = os.path.join(R, 'assets', 'textures', name)
    os.makedirs(d, exist_ok=True)
    to = lambda a: Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8))
    to(alb).save(d + '/albedo.jpg', quality=93)
    to(nrm).save(d + '/normal.jpg', quality=95)
    ao = np.ones((N, N)) if ao is None else ao
    to(np.stack([ao, np.broadcast_to(rough, (N, N)), np.full((N, N), metal)], -1)).save(d + '/arm.jpg', quality=93)


def grain(seed, stretch=1.0):
    """rysunek słojów wzdłuż osi Y"""
    warp = noise(5, 2.2, 1, seed) * 0.055 + noise(14, 3, 1, seed + 1) * 0.012
    x = np.linspace(0, 1, N, endpoint=False)[None, :] + warp
    rings = 0.5 + 0.5 * np.sin(x * 2 * math.pi * 26 * stretch + noise(9, 1.5, 1, seed + 2) * 1.6)
    fine = noise(300, 7, 1, seed + 3)
    pores = np.clip(noise(420, 16, 1, seed + 4) - 1.35, 0, 1)
    return rings, fine, pores


lerp = lambda a, b, t: np.asarray(a) * (1 - t[..., None]) + np.asarray(b) * t[..., None]

# --- parkiet dębowy: 6 desek na szerokość kafla (kafel 1,2 m), łączenia na mijankę
rings, fine, pores = grain(11)
W = N // 6 + 1
yy, xx = np.mgrid[0:N, 0:N]
pl = np.minimum(xx * 6 // N, 5)
offs = np.array([0, 410, 760, 180, 590, 905])
tone = np.zeros((N, N)); gap = np.ones((N, N)); rr = np.zeros((N, N)); ff = np.zeros((N, N)); pp = np.zeros((N, N))
for p in range(6):
    m = pl == p
    y2 = (yy + offs[p]) % N
    half = y2 * 2 // N
    t = rng.uniform(-1, 1, 2)
    tone[m] = t[half[m]]
    for h in range(2):
        q = m & (half == h)
        sx, sy = rng.integers(0, N, 2)
        rr[q] = np.roll(np.roll(rings, sx, 1), sy, 0)[q]; ff[q] = np.roll(np.roll(fine, sx, 1), sy, 0)[q]; pp[q] = np.roll(np.roll(pores, sx, 1), sy, 0)[q]
    x0 = np.abs(((xx * 6) % N) / 6.0); ed = np.minimum(x0, N / 6 - x0)
    ey = np.minimum(y2 % (N // 2), N // 2 - y2 % (N // 2))
    g = np.clip(np.minimum(ed, ey) / 1.8, 0, 1)
    gap[m] = g[m]
t = np.clip(0.45 + 0.20 * (rr - 0.5) + 0.07 * ff + 0.17 * tone, 0, 1)
alb = lerp((0.50, 0.345, 0.205), (0.80, 0.625, 0.43), t) * (1 - 0.28 * pp[..., None]) * (0.45 + 0.55 * gap[..., None])
save('dab', alb, normal(gap * 2.2 - pp * 0.35 + ff * 0.03, 0.55), 0.42 + 0.10 * pp + 0.03 * ff + 0.25 * (1 - gap), 0.6 + 0.4 * gap)

# --- fornir (orzech/dąb, bez łączeń) – meble, lamele, okładziny
rings, fine, pores = grain(31, 0.8)
t = np.clip(0.5 + 0.34 * (rings - 0.5) + 0.09 * fine, 0, 1)
alb = lerp((0.60, 0.44, 0.29), (0.86, 0.71, 0.53), t) * (1 - 0.25 * pores[..., None])
save('fornir', alb, normal(-pores * 0.5 + fine * 0.05, 0.4), 0.46 + 0.1 * pores)

# --- wykładzina w płytkach 50 cm (kafel 1 m = 2x2 płytki, naprzemienny kierunek włókna)
c = noise(230, 230, 1, 51); s1 = noise(260, 30, 1, 52); s2 = noise(30, 260, 1, 53)
chk = ((xx * 2 // N) + (yy * 2 // N)) % 2
st = np.where(chk == 0, s1, s2)
e = np.minimum(np.minimum(xx % (N // 2), N // 2 - xx % (N // 2)), np.minimum(yy % (N // 2), N // 2 - yy % (N // 2)))
g = np.clip(e / 2.0, 0, 1)
v = 0.50 + 0.085 * c + 0.075 * st + 0.025 * chk
save('wykladzina', np.clip(np.stack([v * 0.94, v * 0.98, v * 1.06], -1) * (0.72 + 0.28 * g[..., None]), 0, 1), normal(c * 0.6 + st * 0.5 + g, 0.7), 0.95, 0.75 + 0.25 * g)

# --- gres wielkoformatowy 60 x 60 (kafel 1,2 m)
cl = noise(6, 6, 0.7, 61) * 0.5 + noise(22, 22, 0.8, 62) * 0.25; sp = noise(380, 380, 1, 63)
vein = np.exp(-np.abs(noise(5, 4, 0.8, 64) + 0.25 * noise(30, 30, 1, 65)) * 16)
e = np.minimum(np.minimum(xx % (N // 2), N // 2 - xx % (N // 2)), np.minimum(yy % (N // 2), N // 2 - yy % (N // 2)))
g = np.clip((e - 1.0) / 1.2, 0, 1)
v = 0.70 + 0.035 * cl + 0.012 * sp - 0.07 * vein
alb = np.stack([v * 1.0, v * 0.985, v * 0.955], -1) * g[..., None] + np.array((0.42, 0.41, 0.39)) * (1 - g[..., None])
save('gres', alb, normal(g * 2.0, 0.6), 0.20 + 0.03 * cl + 0.55 * (1 - g), 0.7 + 0.3 * g)

# ================================================================= atlas grafik 2048 x 2048
A = 2048
im = Image.new('RGB', (A, A), (30, 32, 36))
F = lambda s, w='SemiBold': ImageFont.truetype(os.path.join(R, 'assets', 'fonts', 'Inter-%s.ttf' % w), s)
REG = {}


def tile(name, x, y, w, h, bg):
    REG[name] = (x, y, w, h)
    t_ = Image.new('RGB', (w * 2, h * 2), bg)
    return t_, ImageDraw.Draw(t_)


def put(name, t_):
    x, y, w, h = REG[name]
    im.paste(t_.resize((w, h), Image.LANCZOS), (x, y))


r = np.random.default_rng(3)


def netmap(d, w, h, dark=True):
    road, node = ((70, 88, 112), (90, 220, 150)) if dark else ((176, 164, 140), (214, 96, 40))
    P = [(r.uniform(.08, .92) * w, r.uniform(.12, .88) * h) for _ in range(13)]
    for i, p in enumerate(P):
        for q in sorted(P, key=lambda q: math.dist(p, q))[1:4]:
            a = [(p[0] + (q[0] - p[0]) * k / 12 + math.sin(k * .8 + i) * 9, p[1] + (q[1] - p[1]) * k / 12 + math.cos(k * .7 + i) * 9) for k in range(13)]
            a[0], a[-1] = p, q
            d.line(a, fill=road, width=5 if dark else 8, joint='curve')
    return P, node


# ściana monitorów: mapa sieci, wykresy, alarmy
t_, d = tile('mapa', 0, 0, 1024, 576, (13, 20, 31))
cov = Image.new('RGB', t_.size, (0, 0, 0)); cd = ImageDraw.Draw(cov)
P, node = netmap(d, 2048, 1152)
for i, p in enumerate(P):
    q = r.uniform(130, 260); cd.ellipse([p[0] - q, p[1] - q, p[0] + q, p[1] + q], fill=(18, 84, 74) if i % 4 else (92, 62, 18))
cov = cov.filter(ImageFilter.GaussianBlur(46))
t_ = Image.fromarray(np.clip(np.asarray(t_).astype(int) + np.asarray(cov), 0, 255).astype(np.uint8)); d = ImageDraw.Draw(t_)
for i, p in enumerate(P):
    c_ = node if i % 4 else (255, 178, 56)
    d.ellipse([p[0] - 17, p[1] - 17, p[0] + 17, p[1] + 17], fill=c_); d.ellipse([p[0] - 30, p[1] - 30, p[0] + 30, p[1] + 30], outline=c_, width=4)
    d.text((p[0] + 40, p[1] - 20), 'STACJA %02d' % (i + 1), font=F(28), fill=(206, 219, 236))
d.rectangle([0, 0, 2048, 84], fill=(22, 32, 48)); d.text((40, 20), 'MAPA SIECI', font=F(40, 'Bold'), fill=(240, 245, 252)); d.text((1560, 24), 'dostępność 99,98%', font=F(34), fill=node)
put('mapa', t_)
t_, d = tile('wykres', 1024, 0, 512, 288, (15, 21, 32))
d.text((36, 26), 'Ruch w sieci', font=F(38, 'Bold'), fill=(235, 241, 250))
pts = [(40 + i * 23.5, 470 - (110 + 130 * (0.5 + 0.5 * math.sin(i * .26 - 1.4)) + r.uniform(-14, 14) + i * 2.6)) for i in range(41)]
for k in range(5): d.line([(40, 470 - k * 85), (984, 470 - k * 85)], fill=(38, 49, 68), width=2)
d.polygon(pts + [(980, 470), (40, 470)], fill=(22, 62, 98)); d.line(pts, fill=(84, 178, 255), width=7, joint='curve')
put('wykres', t_)
t_, d = tile('alarmy', 1536, 0, 512, 288, (15, 21, 32))
d.text((36, 26), 'Zdarzenia', font=F(38, 'Bold'), fill=(235, 241, 250))
for k, (s, col) in enumerate((('Kopia zapasowa zakończona', (90, 220, 150)), ('Stacja 04 – praca z akumulatorów', (255, 178, 56)), ('Pętla światłowodowa – OK', (90, 220, 150)), ('Stacja 09 – zasilanie wróciło', (90, 220, 150)), ('Aktualizacja zaplanowana 02:00', (96, 165, 250)))):
    y = 104 + k * 86; d.rounded_rectangle([28, y, 996, y + 70], 14, fill=(26, 35, 52)); d.ellipse([54, y + 23, 78, y + 47], fill=col); d.text((104, y + 17), s, font=F(31, 'Medium'), fill=(208, 219, 235))
put('alarmy', t_)
t_, d = tile('slupki', 1024, 288, 512, 288, (15, 21, 32))
d.text((36, 26), 'Nowi klienci', font=F(38, 'Bold'), fill=(235, 241, 250))
for k in range(12): h = 90 + 24 * k + r.uniform(-20, 34); d.rounded_rectangle([52 + k * 78, 500 - h, 104 + k * 78, 500], 9, fill=(247, 148, 48) if k == 11 else (72, 104, 150))
put('slupki', t_)
t_, d = tile('poczta', 1536, 288, 512, 288, (236, 240, 246))
d.rectangle([0, 0, 1024, 60], fill=(37, 60, 98)); d.text((28, 14), 'Poczta', font=F(30), fill=(255, 255, 255)); d.rectangle([0, 60, 250, 576], fill=(219, 226, 236))
for k in range(7): d.text((28, 86 + k * 52), ('Odebrane', 'Wysłane', 'Faktury', 'Stacje', 'Kadry', 'Umowy', 'Archiwum')[k], font=F(26, 'Medium'), fill=(56, 70, 92))
for k in range(6):
    y = 78 + k * 82; d.rounded_rectangle([270, y, 1004, y + 70], 9, fill=(255, 255, 255)); d.ellipse([288, y + 14, 330, y + 56], fill=((92, 140, 210), (222, 140, 70), (96, 176, 124))[k % 3])
    d.rounded_rectangle([350, y + 15, 350 + r.integers(170, 320), y + 30], 7, fill=(76, 90, 112)); d.rounded_rectangle([350, y + 41, 350 + r.integers(330, 600), y + 53], 6, fill=(188, 197, 210))
put('poczta', t_)
# plakaty i tablice
t_, d = tile('plakat_wieza', 0, 576, 384, 576, (244, 238, 226))
W_, H_ = t_.size
for k in range(H_): d.line([(0, k), (W_, k)], fill=tuple(int(a + (b - a) * k / H_) for a, b in zip((250, 176, 92), (222, 92, 72))))
d.ellipse([430, 210, 670, 450], fill=(255, 234, 188))
def tower(d, cx, y0, y1, w0, w1, col, wd):
    n = 13
    for s in (-1, 1): d.line([(cx + s * w0, y0), (cx + s * w1, y1)], fill=col, width=wd)
    for k in range(n):
        a, b = k / n, (k + 1) / n; wa, wb = w0 + (w1 - w0) * a, w0 + (w1 - w0) * b; ya, yb = y0 + (y1 - y0) * a, y0 + (y1 - y0) * b
        d.line([(cx - wa, ya), (cx + wb, yb)], fill=col, width=wd // 2); d.line([(cx + wa, ya), (cx - wb, yb)], fill=col, width=wd // 2); d.line([(cx - wa, ya), (cx + wa, ya)], fill=col, width=wd // 2)
tower(d, 300, 1010, 250, 110, 22, (44, 34, 52), 13)
for s in (-1, 1): d.rounded_rectangle([300 + s * 62 - 13, 250, 300 + s * 62 + 13, 380], 8, fill=(44, 34, 52)); d.line([(300, 300), (300 + s * 62, 300)], fill=(44, 34, 52), width=9)
d.polygon([(0, 1010), (240, 930), (520, 990), (768, 905), (768, 1152), (0, 1152)], fill=(44, 34, 52)); d.text((52, 1050), 'ZAWSZE W ZASIĘGU', font=F(56, 'Bold'), fill=(250, 226, 190))
put('plakat_wieza', t_)
t_, d = tile('plakat_swiatlowod', 384, 576, 384, 576, (16, 30, 62))
for k in range(46):
    a = r.uniform(-.5, .5); x1 = 384 + math.sin(a) * 900 + r.uniform(-40, 40); y1 = 120 + r.uniform(0, 420)
    p = [(384 + (x1 - 384) * t2 ** 1.8, 1000 + (y1 - 1000) * t2) for t2 in np.linspace(0, 1, 24)]
    d.line(p, fill=(60 + int(r.integers(0, 60)), 130 + int(r.integers(0, 60)), 235), width=4); d.ellipse([p[-1][0] - 9, p[-1][1] - 9, p[-1][0] + 9, p[-1][1] + 9], fill=(200, 232, 255))
d.text((52, 56), 'ŚWIATŁOWÓD', font=F(88, 'Bold'), fill=(255, 255, 255)); d.text((56, 160), 'prosto do Twojego domu', font=F(44, 'Medium'), fill=(158, 204, 255)); put('plakat_swiatlowod', t_)
t_, d = tile('plakat_oferta', 768, 576, 384, 576, (250, 250, 252))
d.rectangle([0, 0, 768, 420], fill=(240, 104, 36)); d.text((50, 60), 'Rozmowy', font=F(92, 'Bold'), fill='white'); d.text((50, 164), 'bez limitu', font=F(92, 'Bold'), fill='white'); d.text((54, 300), 'do wszystkich sieci', font=F(46, 'Medium'), fill=(255, 226, 204))
d.rounded_rectangle([255, 480, 515, 1010], 42, fill=(26, 28, 34)); d.rounded_rectangle([272, 520, 498, 970], 14, fill=(70, 146, 236)); [d.ellipse([285 + (k % 4) * 52, 760 + (k // 4) * 60, 325 + (k % 4) * 52, 800 + (k // 4) * 60], fill=((255, 190, 70), (110, 214, 150), (255, 255, 255), (240, 110, 110))[k % 4]) for k in range(12)]
d.text((324, 560), '12:47', font=F(48, 'Medium'), fill='white'); d.text((160, 1050), 'zapytaj w salonie', font=F(52), fill=(60, 64, 74)); put('plakat_oferta', t_)
t_, d = tile('mapa_scienna', 1152, 576, 640, 448, (232, 226, 206))
for k in range(26): x, y, q = r.uniform(0, 1280), r.uniform(0, 896), r.uniform(50, 150); d.ellipse([x - q, y - q * .7, x + q, y + q * .7], fill=(198, 212, 176))
d.line([(0, 610), (250, 560), (520, 660), (800, 540), (1280, 590)], fill=(126, 172, 208), width=20, joint='curve')
P, node = netmap(d, 1280, 896, False)
for i, p in enumerate(P):
    for _ in range(18): a, b = r.normal(0, 24, 2); d.rectangle([p[0] + a - 6, p[1] + b - 5, p[0] + a + 6, p[1] + b + 5], fill=(150, 118, 100))
    col = (206, 40, 40) if i % 3 else (32, 92, 186); d.ellipse([p[0] - 14, p[1] - 44, p[0] + 14, p[1] - 16], fill=col); d.polygon([(p[0] - 9, p[1] - 22), (p[0] + 9, p[1] - 22), (p[0], p[1])], fill=col)
d.rectangle([0, 0, 1279, 895], outline=(120, 108, 84), width=10); d.rectangle([40, 36, 470, 118], fill=(246, 242, 228)); d.text((58, 50), 'Stacje bazowe', font=F(48, 'Bold'), fill=(70, 60, 46)); put('mapa_scienna', t_)
t_, d = tile('tablica', 1152, 1024, 640, 384, (247, 248, 249))
bl, rd, gn = (32, 74, 156), (196, 48, 44), (32, 130, 84)
d.text((60, 44), 'Plan na kwartał', font=F(64, 'Medium'), fill=bl); d.line([(60, 126), (560, 122)], fill=bl, width=6)
for k, s in enumerate(('nowe stacje – 4', 'światłowód: 2 osiedla', 'aukcja pasma', 'szkolenie BHP')): d.rectangle([64, 176 + k * 92, 104, 216 + k * 92], outline=gn, width=6); d.text((130, 168 + k * 92), s, font=F(46, 'Medium'), fill=(50, 56, 66)); k < 2 and d.line([(70, 194 + k * 92), (84, 210 + k * 92), (116, 164 + k * 92)], fill=gn, width=8)
d.line([(760, 620), (760, 190)], fill=rd, width=7); d.line([(760, 620), (1210, 620)], fill=rd, width=7); d.line([(770, 590), (880, 540), (960, 470), (1060, 380), (1190, 216)], fill=bl, width=9, joint='curve'); put('tablica', t_)
t_, d = tile('zegar', 1792, 576, 256, 256, (255, 255, 255))
d.ellipse([6, 6, 506, 506], fill=(250, 250, 250), outline=(24, 26, 30), width=20)
for k in range(60): a = k * math.pi / 30; q = 196 if k % 5 == 0 else 216; d.line([(256 + math.sin(a) * q, 256 - math.cos(a) * q), (256 + math.sin(a) * 230, 256 - math.cos(a) * 230)], fill=(24, 26, 30), width=11 if k % 5 == 0 else 4)
d.line([(256, 256), (256 - 96, 256 - 66)], fill=(24, 26, 30), width=17); d.line([(256, 256), (256 + 74, 256 - 160)], fill=(24, 26, 30), width=11); d.ellipse([240, 240, 272, 272], fill=(206, 60, 40)); put('zegar', t_)
t_, d = tile('dyplom', 1792, 832, 256, 192, (250, 246, 232))
d.rectangle([18, 18, 493, 365], outline=(176, 140, 70), width=6); d.text((146, 52), 'CERTYFIKAT', font=F(38, 'Bold'), fill=(80, 64, 40)); [d.line([(90, 140 + k * 34), (422, 140 + k * 34)], fill=(172, 162, 142), width=5) for k in range(4)]; d.ellipse([370, 268, 440, 338], fill=(196, 60, 44)); put('dyplom', t_)
t_, d = tile('bok', 1792, 1024, 256, 384, (238, 240, 244))   # tabliczka przy wejściu
d.rectangle([0, 0, 512, 150], fill=(34, 40, 52)); d.text((36, 40), 'ZAPRASZAMY', font=F(62, 'Bold'), fill='white'); [d.text((44, 200 + k * 92), s, font=F(48 if k else 50), fill=(44, 50, 62)) for k, s in enumerate(('pon. – pt.', '8:00 – 18:00', 'sobota', '9:00 – 14:00'))]; d.rectangle([0, 0, 511, 767], outline=(34, 40, 52), width=8); put('bok', t_)
t_, d = tile('klawiatura', 0, 1152, 512, 176, (22, 23, 26))
for rw, n in enumerate((15, 15, 14, 13, 8)):
    x = 14
    for k in range(n):
        w = (996 - 6 * (n - 1)) / n if rw < 4 else ((996 - 42) / 13 if k not in (3,) else (996 - 42) / 13 * 6)
        d.rounded_rectangle([x, 14 + rw * 66, x + w, 72 + rw * 66], 9, fill=(54, 56, 61)); d.text((x + 14, 24 + rw * 66), 'QWERTYUIOPASDFGHJKLZXCVBNM1234567890QWERTYUIOPASDFG'[(rw * 11 + k) % 48], font=F(24, 'Medium'), fill=(204, 208, 214)); x += w + 6
put('klawiatura', t_)
t_, d = tile('telefon', 512, 1152, 160, 320, (60, 130, 228))
for k in range(640): d.line([(0, k), (320, k)], fill=(int(42 + 90 * k / 640), int(98 + 60 * k / 640), int(214 - 40 * k / 640)))
d.text((78, 96), '12:47', font=F(66, 'Medium'), fill='white'); [d.rounded_rectangle([26 + (k % 4) * 70, 330 + (k // 4) * 74, 82 + (k % 4) * 70, 386 + (k // 4) * 74], 14, fill=((255, 190, 70), (110, 214, 150), (255, 255, 255), (240, 110, 110), (130, 100, 230))[k % 5]) for k in range(16)]; put('telefon', t_)
t_, d = tile('ksiazki', 672, 1152, 480, 256, (40, 34, 30))
x = 0
while x < 960: w = int(r.integers(28, 62)); c_ = [(150, 44, 40), (36, 66, 110), (44, 92, 70), (196, 160, 92), (70, 60, 74), (206, 204, 196), (28, 30, 36)][int(r.integers(0, 7))]; h = int(r.integers(0, 90)); d.rectangle([x, h, x + w - 2, 512], fill=c_); d.rectangle([x + 5, h + 50, x + w - 8, h + 62], fill=tuple(min(255, q + 60) for q in c_)); d.rectangle([x + 5, 430, x + w - 8, 440], fill=tuple(min(255, q + 60) for q in c_)); x += w
put('ksiazki', t_)
t_, d = tile('tv', 0, 1408, 672, 378, (12, 34, 74))
for k in range(756): d.line([(0, k), (1344, k)], fill=(int(10 + 30 * k / 756), int(40 + 60 * k / 756), int(96 + 90 * k / 756)))
for k in range(9): d.arc([900 - k * 66, 460 - k * 66, 900 + k * 66 + 300, 460 + k * 66 + 300], 200, 300, fill=(90, 180, 255), width=12)
d.text((70, 120), 'Szybciej.', font=F(130, 'Bold'), fill='white'); d.text((70, 270), 'Dalej. Bliżej Ciebie.', font=F(76), fill=(188, 220, 255)); d.rounded_rectangle([74, 560, 560, 660], 50, fill=(247, 132, 40)); d.text((124, 582), 'Sprawdź ofertę', font=F(50), fill='white'); put('tv', t_)
t_, d = tile('kod', 672, 1408, 480, 270, (17, 21, 30))
for k in range(16):
    x = 30 + int(r.integers(0, 4)) * 36
    for _ in range(int(r.integers(2, 6))): w = int(r.integers(40, 170)); d.rounded_rectangle([x, 30 + k * 31, x + w, 44 + k * 31], 6, fill=((110, 180, 255), (240, 170, 90), (130, 214, 160), (170, 178, 194))[int(r.integers(0, 4))]); x += w + 16
put('kod', t_)
im.save(os.path.join(R, 'assets', 'office', 'grafiki.png'))
import json
json.dump({k: [x / A, y / A, w / A, h / A] for k, (x, y, w, h) in REG.items()}, open(os.path.join(R, 'assets', 'office', 'grafiki.json'), 'w'), indent=0)
