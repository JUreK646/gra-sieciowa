"""
Generator mapy "map01" dla Blendera (5.x).

Uruchomienie w Blenderze (Scripting / MCP):
    exec(open('/home/jurek/Desktop/gra/tools/blender/generate_map01.py').read())

Tworzy w scenie kolekcję "Map01":
  - Terrain      : siatka 1025x1025 (4 km x 4 km, 4 m na komórkę) z teksturą albedo
  - Water        : jezioro + rzeki (wstęgi)
  - Roads        : drogi międzymiastowe, wyjazdy z mapy, ulice (wstęgi)
  - Towns        : Empty "Town_*" z właściwościami (nazwa, typ, populacja, promień)
  - Instances    : chmury punktów z Geometry Nodes instancjonującymi prototypy
  - Prototypes   : modele budynków i drzew (kolekcja wyłączona z widoku)

Układ współrzędnych Blendera: X = wschód, Y = północ, Z = góra, środek mapy w (0,0).
Mapę można potem ręcznie edytować i wyeksportować skryptem export_map01.py.
"""
import bpy, bmesh, math, os, sys
import numpy as np
from mathutils import Matrix

PROJECT = '/home/jurek/Desktop/gra'
exec(open(os.path.join(PROJECT, 'tools', 'blender', 'maps.py')).read())
MAP = next((a[4:] for a in sys.argv if a.startswith('map=')), 'map01')   # build_all.py -- map=map02
CFG = MAPS[MAP]
OUT_DIR = os.path.join(PROJECT, 'assets', 'maps', MAP)
os.makedirs(OUT_DIR, exist_ok=True)

S = CFG['size']       # rozmiar mapy [m]
N = int(S / 4) + 1    # wierzchołki siatki terenu na bok
CELL = S / (N - 1)    # 4 m
LN = int(S / 2)       # rozdzielczość map pokrycia (albedo, zajętość) -> 2 m / px
LCELL = S / LN
SEED = CFG['seed']
FS = S / 4096.0       # skala szumu: wzgórza, pola i lasy mają na każdej mapie tę samą wielkość w metrach
rng = np.random.default_rng(SEED)

LAKES = CFG['lakes']
TOWNS = [dict(name=t[0], kind=t[1], pos=(float(t[2]), float(t[3])), r=float(t[4]), pop=t[5]) for t in CFG['towns']]
TOWN_BY_NAME = {t['name']: t for t in TOWNS}
RIVERS = [dict(name=r[0], ctrl=r[1], w0=r[2], w1=r[3], to_lake=r[4] == 'do_jeziora') for r in CFG['rivers']]
ROAD_EDGES = CFG['edges']
ROAD_EXITS = CFG['exits']

# --------------------------------------------------------------------------------------
# Szum (Perlin, zwektoryzowany)
# --------------------------------------------------------------------------------------

def _fade(t):
    return t * t * t * (t * (t * 6 - 15) + 10)


def perlin(u, v, freq, seed):
    """u, v w [0,1] -> szum w ok. [-0.7, 0.7]"""
    r = np.random.default_rng(seed)
    ang = r.random((freq + 2, freq + 2)) * 2 * np.pi
    gx, gy = np.cos(ang), np.sin(ang)
    fx, fy = u * freq, v * freq
    gx, gy = gx.astype(np.asarray(u).dtype), gy.astype(np.asarray(u).dtype)
    ix = np.clip(np.floor(fx).astype(np.int32), 0, freq)
    iy = np.clip(np.floor(fy).astype(np.int32), 0, freq)
    dx, dy = fx - ix, fy - iy

    def g(ox, oy):
        return gx[iy + oy, ix + ox] * (dx - ox) + gy[iy + oy, ix + ox] * (dy - oy)

    a, b, c, d = g(0, 0), g(1, 0), g(0, 1), g(1, 1)
    fu, fv = _fade(dx), _fade(dy)
    return (a + (b - a) * fu) + ((c + (d - c) * fu) - (a + (b - a) * fu)) * fv


def fbm(u, v, freq, octaves, seed, gain=0.5):
    freq = max(1, int(round(freq * FS)))
    s, amp, norm = 0.0, 1.0, 0.0
    for o in range(octaves):
        s = s + amp * perlin(u, v, freq * (2 ** o), seed + o * 101)
        norm += amp
        amp *= gain
    return s / norm


def ridged(u, v, freq, octaves, seed):
    freq = max(1, int(round(freq * FS)))
    s, amp, norm = 0.0, 1.0, 0.0
    for o in range(octaves):
        n = 1.0 - np.abs(perlin(u, v, freq * (2 ** o), seed + o * 57) * 1.4)
        s = s + amp * n * n
        norm += amp
        amp *= 0.5
    return s / norm


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


# --------------------------------------------------------------------------------------
# Siatki
# --------------------------------------------------------------------------------------
gx = np.linspace(-S / 2, S / 2, N).astype(np.float64)
GX, GY = np.meshgrid(gx, gx)          # GX[j,i], GY[j,i]; j rośnie z Y (na północ)
GU, GV = (GX + S / 2) / S, (GY + S / 2) / S

FT = np.float64 if MAP == 'map01' else np.float32      # duże mapy: połowa pamięci
lx = ((np.arange(LN) + 0.5) * LCELL - S / 2).astype(FT)
LX, LY = np.meshgrid(lx, lx)
LU, LV = (LX + S / 2) / S, (LY + S / 2) / S


def sample_grid(H, x, y):
    """Interpolacja dwuliniowa siatki terenu w punktach świata."""
    fx = np.clip((np.asarray(x) + S / 2) / CELL, 0, N - 1.0001)
    fy = np.clip((np.asarray(y) + S / 2) / CELL, 0, N - 1.0001)
    i, j = np.floor(fx).astype(int), np.floor(fy).astype(int)
    tx, ty = fx - i, fy - j
    return (H[j, i] * (1 - tx) * (1 - ty) + H[j, i + 1] * tx * (1 - ty)
            + H[j + 1, i] * (1 - tx) * ty + H[j + 1, i + 1] * tx * ty)


def polyline_field(pts, R, X, Y, x0, cell, n):
    """Najbliższa odległość do łamanej i parametr łuku dla siatki (X,Y), tylko w promieniu R."""
    pts = np.asarray(pts, dtype=np.float64)
    seg = np.diff(pts, axis=0)
    seglen = np.hypot(seg[:, 0], seg[:, 1])
    cum = np.concatenate([[0.0], np.cumsum(seglen)])
    best = np.full(X.shape, np.inf, dtype=X.dtype)
    arc = np.zeros(X.shape, dtype=X.dtype)
    for k in range(len(seg)):
        A, B = pts[k], pts[k + 1]
        i0 = max(0, int((min(A[0], B[0]) - R - x0) / cell))
        i1 = min(n, int((max(A[0], B[0]) + R - x0) / cell) + 2)
        j0 = max(0, int((min(A[1], B[1]) - R - x0) / cell))
        j1 = min(n, int((max(A[1], B[1]) + R - x0) / cell) + 2)
        if i0 >= i1 or j0 >= j1:
            continue
        sx, sy = X[j0:j1, i0:i1], Y[j0:j1, i0:i1]
        L2 = max(seglen[k] ** 2, 1e-9)
        t = np.clip(((sx - A[0]) * seg[k, 0] + (sy - A[1]) * seg[k, 1]) / L2, 0, 1)
        d = np.hypot(sx - (A[0] + t * seg[k, 0]), sy - (A[1] + t * seg[k, 1]))
        sb, sa = best[j0:j1, i0:i1], arc[j0:j1, i0:i1]
        m = d < sb
        sb[m] = d[m]
        sa[m] = cum[k] + t[m] * seglen[k]
    return best, arc, cum


def point_polyline_dist(px, py, pts):
    pts = np.asarray(pts, dtype=np.float64)
    A, B = pts[:-1], pts[1:]
    seg = B - A
    L2 = np.maximum((seg ** 2).sum(1), 1e-9)
    px, py = np.asarray(px)[:, None], np.asarray(py)[:, None]
    t = np.clip(((px - A[:, 0]) * seg[:, 0] + (py - A[:, 1]) * seg[:, 1]) / L2, 0, 1)
    d = np.hypot(px - (A[:, 0] + t * seg[:, 0]), py - (A[:, 1] + t * seg[:, 1]))
    k = d.argmin(1)
    return d[np.arange(len(k)), k], k, t[np.arange(len(k)), k]


def catmull(ctrl, step):
    c = [ctrl[0]] + list(ctrl) + [ctrl[-1]]
    c = np.asarray(c, dtype=np.float64)
    out = []
    for k in range(1, len(c) - 2):
        p0, p1, p2, p3 = c[k - 1], c[k], c[k + 1], c[k + 2]
        n = max(2, int(np.hypot(*(p2 - p1)) / step))
        for s in range(n):
            t = s / n
            t2, t3 = t * t, t * t * t
            out.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2
                              + (-p0 + 3 * p1 - 3 * p2 + p3) * t3))
    out.append(c[-2])
    return np.asarray(out)


def smooth1d(a, win):
    if win < 2:
        return a.copy()
    k = np.ones(win) / win
    pad = win // 2
    ap = np.concatenate([np.full(pad, a[0]), a, np.full(win - pad - 1, a[-1])])
    return np.convolve(ap, k, mode='valid')


def lake_one(L, x, y):
    cx, cy = L['c']
    ca, sa = math.cos(L['ang']), math.sin(L['ang'])
    dx, dy = x - cx, y - cy
    u = (dx * ca + dy * sa) / L['ra']
    v = (-dx * sa + dy * ca) / L['rb']
    # lekko poszarpany brzeg
    ang = np.arctan2(v, u)
    wob = 1.0 + 0.08 * np.sin(ang * 3 + 1.0) + 0.05 * np.sin(ang * 7 + 2.0)
    return np.sqrt(u * u + v * v) / wob


def lake_e(x, y):
    """najbliższe jezioro: < 1 woda, 1 brzeg, > 1 ląd"""
    e = lake_one(LAKES[0], x, y)
    for L in LAKES[1:]:
        e = np.minimum(e, lake_one(L, x, y))
    return e


def around_lakes(pts):
    """odsuwa trasę od jezior (droga objeżdża brzeg zamiast iść groblą przez środek)"""
    pts = np.asarray(pts, float).copy()
    if (lake_e(pts[:, 0], pts[:, 1]) > 1.3).all():
        return pts
    for _ in range(80):
        for L in LAKES:
            e = lake_one(L, pts[:, 0], pts[:, 1])
            m = (e < 1.36) & (np.arange(len(pts)) > 0) & (np.arange(len(pts)) < len(pts) - 1)
            c0 = np.array(L['c'])
            pts[m] = c0 + (pts[m] - c0) * (1.38 / np.maximum(e[m], 0.05))[:, None]
        for _k in range(3):
            pts[1:-1] = (pts[:-2] + 2 * pts[1:-1] + pts[2:]) / 4
    cum = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(pts, axis=0).T))])
    n_ = max(3, int(cum[-1] / 8.0))
    u = np.linspace(0, cum[-1], n_)
    return np.stack([np.interp(u, cum, pts[:, 0]), np.interp(u, cum, pts[:, 1])], 1)


# --------------------------------------------------------------------------------------
# 1. Teren bazowy
# --------------------------------------------------------------------------------------
print('[map01] teren bazowy')
d_dir = (GX * 0.6 + GY * 0.8) / S
warp = fbm(GU, GV, 3, 3, SEED + 1) * 0.18
highland = smoothstep(-0.02, 0.38, d_dir + warp)
# druga, mniejsza grupa pagórków na północnym zachodzie
nw = np.hypot(GX + 1500, GY - 1700) / 900.0
highland = np.maximum(highland, 0.45 * smoothstep(1.0, 0.2, nw + fbm(GU, GV, 5, 2, SEED + 9) * 0.3))
if CFG['relief'] == 'pojezierze':      # morenowe wzgórza porozrzucane po całej mapie
    highland = 0.6 * smoothstep(0.02, 0.42, fbm(GU, GV, 3, 3, SEED + 1) + 0.12)
elif CFG['relief'] == 'gory':          # dolina wschód–zachód między dwoma pasmami
    highland = smoothstep(0.10, 0.40, np.abs(GV - 0.52) + warp * 0.55)
elif CFG['relief'] == 'rownina':       # pagórki tylko na obrzeżach
    highland = 0.7 * smoothstep(0.42, 0.72, np.hypot(GU - 0.5, GV - 0.5) + warp)

base = 19.0 + 9.0 * fbm(GU, GV, 4, 5, SEED + 2)
undul = 5.0 * fbm(GU, GV, 14, 3, SEED + 3)
hills = CFG['amp'] * highland * (55.0 + 55.0 * fbm(GU, GV, 3, 4, SEED + 4) + 60.0 * ridged(GU, GV, 5, 4, SEED + 5))
H = base + undul + hills
H = H.astype(np.float64)

# --------------------------------------------------------------------------------------
# 2. Wypłaszczenie terenu pod miejscowości
# --------------------------------------------------------------------------------------
print('[map01] miejscowosci')
for t in TOWNS:
    tx, ty = t['pos']
    dist = np.hypot(GX - tx, GY - ty)
    disk = dist < t['r'] * 0.8
    target = float(np.mean(H[disk]))
    t['h'] = target
    w = smoothstep(t['r'] * 1.25, t['r'] * 0.45, dist)
    H = H + (target + 0.25 * (H - target) - H) * w

# --------------------------------------------------------------------------------------
# 3. Jezioro
# --------------------------------------------------------------------------------------
print('[map01] jezioro')
LV_ = LAKES[0]['level']
e = lake_e(GX, GY)
inside = e < 1.0
bed = LV_ - 1.0 - 7.0 * np.clip(1 - e * e, 0, 1)
H = np.where(inside, np.minimum(H, bed), H)
band = (e >= 1.0) & (e < 1.9)
tb = smoothstep(1.0, 1.9, e)
shore = LV_ + 0.5 + (H - (LV_ + 0.5)) * tb
H = np.where(band, shore, H)

# --------------------------------------------------------------------------------------
# 4. Rzeki
# --------------------------------------------------------------------------------------
print('[map01] rzeki')
river_dist_all = np.full(H.shape, np.inf)
for rv in RIVERS:
    pts = catmull(rv['ctrl'], 20.0)
    th = smooth1d(sample_grid(H, pts[:, 0], pts[:, 1]), 15)
    wl = np.empty(len(pts))
    if rv['to_lake']:
        wl[0] = th[0] - 2.0
        for k in range(1, len(pts)):
            wl[k] = min(wl[k - 1], th[k] - 1.6)
        # zejście do poziomu jeziora na ostatnich próbkach
        wl = np.maximum(wl, LV_)
        n_end = 12
        wl[-n_end:] = np.linspace(wl[-n_end], LV_, n_end)
    else:
        wl[0] = LV_
        for k in range(1, len(pts)):
            wl[k] = min(wl[k - 1], th[k] - 1.6, wl[k - 1] - 0.02)
    wl = smooth1d(wl, 5)
    if rv['to_lake']:
        wl[-1] = LV_
    else:
        wl[0] = LV_
    seglen = np.hypot(*np.diff(pts, axis=0).T)
    cum = np.concatenate([[0], np.cumsum(seglen)])
    width = rv['w0'] + (rv['w1'] - rv['w0']) * (cum / cum[-1])
    rv['pts'], rv['wl'], rv['width'] = pts, wl, width

    R = 240.0
    dist, arc, _ = polyline_field(pts, R, GX, GY, -S / 2, CELL, N)
    m = np.isfinite(dist)
    wlg = np.interp(arc[m], cum, wl)
    wg = np.interp(arc[m], cum, width)
    vall = np.interp(arc[m], cum, np.linspace(70, 180, len(cum)))
    d = dist[m]
    h = H[m]
    channel = d < wg
    bedh = wlg - 2.8 * (1 - (d / wg) ** 2)
    tv = smoothstep(wg, wg + vall, d)
    bank = wlg + 0.6 + (h - (wlg + 0.6)) * tv
    newh = np.where(channel, np.minimum(h, bedh), np.minimum(h, bank))
    newh = np.where(~channel & (d < wg + 8), np.maximum(newh, wlg + 0.4), newh)
    H[m] = newh
    river_dist_all = np.minimum(river_dist_all, dist)

# --------------------------------------------------------------------------------------
# 5. Drogi
# --------------------------------------------------------------------------------------
print('[map01] drogi')


def river_info_at(px, py):
    """odległość do najbliższej rzeki, poziom wody i połowa szerokości koryta"""
    best_d = np.full(len(px), np.inf)
    best_wl = np.zeros(len(px))
    best_w = np.zeros(len(px))
    for rv in RIVERS:
        d, k, t = point_polyline_dist(px, py, rv['pts'])
        wl = rv['wl'][k] * (1 - t) + rv['wl'][np.minimum(k + 1, len(rv['wl']) - 1)] * t
        w = rv['width'][k]
        m = d < best_d
        best_d[m], best_wl[m], best_w[m] = d[m], wl[m], w[m]
    return best_d, best_wl, best_w


def make_road_path(a, b, wiggle_seed, wiggle=0.07):
    a, b = np.asarray(a, float), np.asarray(b, float)
    L = np.hypot(*(b - a))
    nmid = max(1, int(L / 450))
    r = np.random.default_rng(wiggle_seed)
    dirv = (b - a) / L
    nrm = np.array([-dirv[1], dirv[0]])
    ctrl = [tuple(a)]
    for k in range(1, nmid + 1):
        t = k / (nmid + 1)
        off = r.uniform(-1, 1) * wiggle * L / max(1, nmid ** 0.5)
        ctrl.append(tuple(a + (b - a) * t + nrm * off))
    ctrl.append(tuple(b))
    return catmull(ctrl, 8.0)


ROADS = []
for k, (na, nb, hw) in enumerate(ROAD_EDGES):
    ROADS.append(dict(name=f'Droga_{na}_{nb}'.replace(' ', '_'), cls='glowna', hw=hw,
                      pts=make_road_path(TOWN_BY_NAME[na]['pos'], TOWN_BY_NAME[nb]['pos'], SEED + 300 + k)))
for k, (na, pt, hw, nm) in enumerate(ROAD_EXITS):
    ROADS.append(dict(name=nm, cls='wyjazd', hw=hw,
                      pts=make_road_path(TOWN_BY_NAME[na]['pos'], pt, SEED + 400 + k, 0.05)))


if MAP != 'map01':
    for r in ROADS:
        r['pts'] = around_lakes(r['pts'])
MAIN_ROADS = [r for r in ROADS if r['cls'] != 'ulica']


def street_clear(pts):
    """False tam, gdzie ulica biegłaby tuż obok drogi głównej i prawie równolegle (zdublowana jezdnia)."""
    pts = np.asarray(pts, float)
    tang = np.gradient(pts, axis=0)
    tang /= np.maximum(np.linalg.norm(tang, axis=1, keepdims=True), 1e-9)
    ok = np.ones(len(pts), bool)
    for r in MAIN_ROADS:
        rp = np.asarray(r['pts'], float)
        d, k, _ = point_polyline_dist(pts[:, 0], pts[:, 1], rp)
        seg = rp[np.minimum(k + 1, len(rp) - 1)] - rp[k]
        seg /= np.maximum(np.linalg.norm(seg, axis=1, keepdims=True), 1e-9)
        par = np.abs((tang * seg).sum(1)) > 0.8
        ok &= ~((d < r['hw'] + 18) & par)
    return ok


def clip_street(pts, town, min_len=110):
    """Dzieli ulicę na odcinki leżące w promieniu miasta, z dala od wody i od dróg głównych biegnących równolegle.
    Krótkie kikuty (< min_len) są pomijane."""
    rd, _, rw = river_info_at(pts[:, 0], pts[:, 1])
    ok = (np.hypot(pts[:, 0] - town['pos'][0], pts[:, 1] - town['pos'][1]) < town['r'] * 0.92)
    ok &= rd > rw + 40
    ok &= lake_e(pts[:, 0], pts[:, 1]) > 1.35
    ok &= street_clear(pts)
    out, cur = [], []
    for p, o in zip(pts, ok):
        if o:
            cur.append(p)
        else:
            if len(cur) * 8 >= min_len:
                out.append(np.asarray(cur))
            cur = []
    if len(cur) * 8 >= min_len:
        out.append(np.asarray(cur))
    return out


# ulice w mieście (siatka), boczne uliczki we wsiach
sr = np.random.default_rng(SEED + 500)
for t in TOWNS:
    cx, cy = t['pos']
    if t['kind'] == 'miasto':
        ang = 0.32
        ca, sa = math.cos(ang), math.sin(ang)
        sp = 82.0
        idx = 0
        for axis in (0, 1):
            _ns = int(t['r'] * 0.92 / sp)
            for o in np.arange(-_ns, _ns + 1) * sp:
                if abs(o) < 1:
                    continue
                s = np.arange(-t['r'], t['r'] + 1, 8.0)
                if axis == 0:
                    lu, lv = s, np.full_like(s, o)
                else:
                    lu, lv = np.full_like(s, o), s
                pts = np.stack([cx + lu * ca - lv * sa, cy + lu * sa + lv * ca], 1)
                for piece in clip_street(pts, t):
                    ROADS.append(dict(name=f'Ulica_{t["name"]}_{idx}', cls='ulica', hw=3.5, pts=piece))
                    idx += 1
    else:
        # wieś: boczne uliczki odchodzą prostopadle od drogi głównej przechodzącej przez wieś (po obu stronach)
        best = None
        for r in MAIN_ROADS:
            rp = np.asarray(r['pts'], float)
            d, k, _ = point_polyline_dist(np.array([cx]), np.array([cy]), rp)
            if best is None or d[0] < best[0]:
                best = (d[0], rp, int(k[0]))
        rp, k0 = best[1], best[2]
        tang = rp[min(k0 + 3, len(rp) - 1)] - rp[max(k0 - 3, 0)]
        tang /= np.linalg.norm(tang)
        nrm = np.array([-tang[1], tang[0]])
        for s_i in range(2):
            along = (sr.uniform(35, 85)) * (1 if s_i == 0 else -1)
            side = 1 if s_i == 0 else -1
            ang_j = math.radians(sr.uniform(-10, 10))
            dirv = nrm * side * math.cos(ang_j) + tang * math.sin(ang_j)
            st = rp[k0] + tang * along
            L = sr.uniform(130, 210)
            pts = make_road_path(st, st + dirv * L, SEED + 600 + s_i + int(cx), 0.04)
            # początek dokładnie na osi drogi głównej (skrzyżowanie), dalej wolno od niej
            pieces = clip_street(pts[3:], t, min_len=90)
            if pieces and np.hypot(*(pieces[0][0] - pts[3])) < 1.0:
                pieces[0] = np.vstack([pts[:3], pieces[0]])
            for piece in pieces:
                ROADS.append(dict(name=f'Ulica_{t["name"]}_{s_i}'.replace(' ', '_'), cls='ulica', hw=3.0, pts=piece))

# profil wysokości dróg + mosty
for rd_ in ROADS:
    pts = rd_['pts']
    h = sample_grid(H, pts[:, 0], pts[:, 1])
    _w = 21 if CFG['relief'] == 'gory' else 9
    h = smooth1d(smooth1d(h, _w), _w)
    rdist, rwl, rw = river_info_at(pts[:, 0], pts[:, 1])
    near = rdist < rw + 30
    bridge_min = rwl + 4.5
    h = np.where(near, np.maximum(h, bridge_min), h)
    h = smooth1d(h, 7)
    h = np.where(near, np.maximum(h, bridge_min), h)
    h = np.maximum(h, LV_ + 1.2)
    rd_['h'] = h
    rd_['bridge'] = rdist < rw + 6

# spłaszczenie terenu wzdłuż dróg (z wyjątkiem koryta rzeki pod mostem)
for rd_ in ROADS:
    pts, hw = rd_['pts'], rd_['hw']
    shoulder = 10.0
    dist, arc, cum = polyline_field(pts, hw + shoulder + 4, GX, GY, -S / 2, CELL, N)
    m = np.isfinite(dist)
    hr = np.interp(arc[m], cum, rd_['h']) - 0.15
    w = 1.0 - smoothstep(hw + 1.0, hw + shoulder, dist[m])
    guard = smoothstep(4.0, 22.0, river_dist_all[m] - 8.0)
    w = w * guard
    H[m] = H[m] + (hr - H[m]) * w

# --------------------------------------------------------------------------------------
# 6. Pokrycie terenu (2 m / px): albedo, las, pola, zajętość
# --------------------------------------------------------------------------------------
print('[map01] pokrycie terenu')
HL = sample_grid(H, LX.ravel(), LY.ravel()).reshape(LX.shape).astype(FT)
gyL, gxL = np.gradient(HL, LCELL)
slope = np.hypot(gxL, gyL)
highL = sample_grid(highland, LX.ravel(), LY.ravel()).reshape(LX.shape).astype(FT)

# odległość do wody
lakeL = lake_e(LX, LY)
riverL = np.full(LX.shape, np.inf, dtype=FT)
for rv in RIVERS:
    d, _, _ = polyline_field(rv['pts'], 60, LX, LY, -S / 2 + LCELL / 2, LCELL, LN)
    riverL = np.minimum(riverL, d)
water_near = np.maximum(smoothstep(30, 8, riverL), smoothstep(1.25, 1.02, lakeL))
in_water = (lakeL < 1.0) | (riverL < 9)

# miejscowości (strefy rolnicze nieregularne dzięki szumowi)
town_core = np.zeros(LX.shape, dtype=FT)
farm_zone = np.zeros(LX.shape, dtype=FT)
town_d = np.stack([np.hypot(LX - t['pos'][0], LY - t['pos'][1]) / t['r'] for t in TOWNS])
town_idx = town_d.argmin(0)
fz_noise = fbm(LU, LV, 5, 3, SEED + 25)
for k, t in enumerate(TOWNS):
    d = town_d[k] * t['r']
    town_core = np.maximum(town_core, smoothstep(t['r'] * 1.0, t['r'] * 0.6, d))
    reach = t['r'] * (4.2 if t['kind'] == 'wies' else 3.0)
    farm_zone = np.maximum(farm_zone, smoothstep(reach, reach * 0.55, d + fz_noise * 260))
# niziny poza miejscowościami też są w większości uprawne
farm_zone = np.maximum(farm_zone, 0.75 * smoothstep(0.05, 0.25, fz_noise + 0.15 - highL * 0.6))

# drogi -> maska
road_mask = np.zeros(LX.shape, dtype=FT)
occ = np.zeros(LX.shape, dtype=bool)
for rd_ in ROADS:
    dist, _, _ = polyline_field(rd_['pts'], rd_['hw'] + 6, LX, LY, -S / 2 + LCELL / 2, LCELL, LN)
    road_mask = np.maximum(road_mask, smoothstep(rd_['hw'] + 5, rd_['hw'], dist))
    occ |= dist < rd_['hw'] + 2.5
bocc = np.zeros(LX.shape, dtype=bool)   # tylko budynki

# las
fn = fbm(LU, LV, 7, 5, SEED + 20)
forest_v = fn + 0.32 * highL + 0.9 * np.clip(slope - 0.08, 0, 0.4) - 0.30 * farm_zone - 1.2 * town_core
forest_v -= 1.0 * water_near
forest = smoothstep(0.13, 0.17, forest_v)


def hash3(a, b, c_):
    v = np.sin(a * 12.9898 + b * 78.233 + c_ * 37.719) * 43758.5453
    return v - np.floor(v)


# pola: długie, wąskie pasy (szachownica pól), orientacja zależna od najbliższej wsi
tr = np.random.default_rng(SEED + 30)
town_ang = tr.random(len(TOWNS)) * math.pi
theta = town_ang.astype(FT)[town_idx] + 0.07 * fbm(LU, LV, 3, 2, SEED + 31)
fu_ = LX * np.cos(theta) + LY * np.sin(theta)
fv_ = -LX * np.sin(theta) + LY * np.cos(theta)
BW = 130.0
blk = np.floor(fu_ / BW)
nstr = 1 + np.floor(hash3(blk, town_idx, 1.0) * 5)
loc = (fu_ / BW - blk) * nstr
strip = np.floor(loc)
fu_frac = loc - strip
edge_u = np.minimum(fu_frac, 1 - fu_frac) * BW / nstr
sid = blk * 7 + strip
seg_len = 160 + 260 * hash3(sid, town_idx, 2.0)
vv = fv_ + hash3(sid, town_idx, 3.0) * 400
seg = np.floor(vv / seg_len)
fv_frac = vv / seg_len - seg
edge_v = np.minimum(fv_frac, 1 - fv_frac) * seg_len
field_edge = smoothstep(0.8, 2.6, np.minimum(edge_u, edge_v))
fid = hash3(sid, seg, town_idx + 4.0)
field_crop = np.minimum((fid * 7).astype(int), 6)      # 5,6 -> łąka
fang = theta
field_ok = farm_zone * (1 - forest) * smoothstep(0.16, 0.08, slope) * (1 - smoothstep(0.5, 1.0, town_core))
field_ok *= (1 - water_near)
fields = np.clip(field_ok * 2.0 - 0.5, 0, 1) * (field_crop < 5)

# --------------------------------------------------------------------------------------
# 7. Budynki i drzewa
# --------------------------------------------------------------------------------------
print('[map01] budynki')

PROTO_DIMS = {   # szerokość (X lokalnie, wzdłuż drogi), głębokość (Y)
    'house_small': (8.0, 9.0), 'house_tall': (9.0, 10.0), 'house_modern': (10.0, 10.0),
    'barn': (18.0, 10.0), 'townhouse': (10.0, 14.0), 'block': (46.0, 12.0),
    'shop': (14.0, 12.0), 'church': (14.0, 30.0),
}

inst = {k: [] for k in list(PROTO_DIMS) + ['tree_conifer', 'tree_deciduous', 'base_garage', 'base_yard', 'power_pole', 'fence_wood'] + ['wieza_fundamenty', 'wieza_nogi', 'wieza_kratownica', 'wieza_drabina', 'wieza_podest', 'base_garage_door', 'base_garage_interior', 'tool_shovel', 'rack_door', 'tower_cabinet', 'tower_cab_door']}
WIRES = []
BASE = None
base_mask = np.zeros(LX.shape, dtype=FT)


def occ_idx(x, y):
    return (np.clip(((y + S / 2) / LCELL).astype(int), 0, LN - 1),
            np.clip(((x + S / 2) / LCELL).astype(int), 0, LN - 1))


def footprint(cx, cy, rot, w, d, margin):
    us = np.arange(-w / 2 - margin, w / 2 + margin + 0.01, 1.5)
    vs = np.arange(-d / 2 - margin, d / 2 + margin + 0.01, 1.5)
    U, V = np.meshgrid(us, vs)
    ca, sa = math.cos(rot), math.sin(rot)
    return cx + U * ca - V * sa, cy + U * sa + V * ca


def try_place(proto, cx, cy, rot, margin=1.5, scale=1.0, tint=None):
    w, d = PROTO_DIMS[proto]
    w, d = w * scale, d * scale
    fx, fy = footprint(cx, cy, rot, w, d, margin)
    if np.abs(fx).max() > S / 2 - 20 or np.abs(fy).max() > S / 2 - 20:
        return False
    jj, ii = occ_idx(fx.ravel(), fy.ravel())
    if occ[jj, ii].any() or in_water[jj, ii].any():
        return False
    hs = sample_grid(H, fx.ravel(), fy.ravel())
    if hs.max() - hs.min() > 2.2:
        return False
    fx2, fy2 = footprint(cx, cy, rot, w, d, 0.0)
    j2, i2 = occ_idx(fx2.ravel(), fy2.ravel())
    occ[j2, i2] = True
    bocc[j2, i2] = True
    h2 = sample_grid(H, fx2.ravel(), fy2.ravel())
    z = float(h2.min() + 0.35 * (h2.max() - h2.min())) - 0.05
    inst[proto].append((cx, cy, z, rot, scale, rng.random() if tint is None else tint))
    return True


def nearest_town(x, y):
    best, bd = None, 1e9
    for t in TOWNS:
        d = math.hypot(x - t['pos'][0], y - t['pos'][1])
        if d / t['r'] < bd:
            bd, best = d / t['r'], t
    return best, bd


# --- baza gracza: plac z blaszakiem na obrzeżu Radomierza, przy drodze na południe
print('[map01] baza gracza')
YW, YD = 26.0, 20.0
_road = next(r for r in ROADS if r['name'] == CFG['base'][1])
_city = TOWN_BY_NAME[CFG['base'][0]]
_pts = _road['pts']
_dist = np.hypot(_pts[:, 0] - _city['pos'][0], _pts[:, 1] - _city['pos'][1])
for _target in _city['r'] + np.array((40, 70, 100, 15, 130, 170)):
    if BASE:
        break
    k = int(np.argmin(np.abs(_dist - _target)))
    d = _pts[min(k + 2, len(_pts) - 1)] - _pts[max(k - 2, 0)]
    d = d / np.linalg.norm(d)
    for side in (1, -1):
        n = np.array([-d[1], d[0]]) * side
        c = _pts[k] + n * (_road['hw'] + 5 + YD / 2)
        rot = math.atan2(d[1], d[0]) + (0 if side == 1 else math.pi)
        fx, fy = footprint(c[0], c[1], rot, YW, YD, 1.0)
        jj, ii = occ_idx(fx.ravel(), fy.ravel())
        if occ[jj, ii].any() or in_water[jj, ii].any():
            continue
        hs = sample_grid(H, fx.ravel(), fy.ravel())
        if hs.max() - hs.min() > 4.0:
            continue
        BASE = dict(x=float(c[0]), y=float(c[1]), rot=rot, h=float(hs.mean()))
        break
if BASE is None:
    raise RuntimeError('Nie znaleziono miejsca na bazę')
# wypłaszczenie terenu pod placem
ca, sa = math.cos(BASE['rot']), math.sin(BASE['rot'])
lu = (GX - BASE['x']) * ca + (GY - BASE['y']) * sa
lv = -(GX - BASE['x']) * sa + (GY - BASE['y']) * ca
ex = np.maximum(np.abs(lu) - YW / 2, 0)
ey = np.maximum(np.abs(lv) - YD / 2, 0)
wgt = 1 - smoothstep(1.0, 9.0, np.hypot(ex, ey))
H = H + (BASE['h'] - H) * wgt
fx, fy = footprint(BASE['x'], BASE['y'], BASE['rot'], YW, YD, 0.5)
jj, ii = occ_idx(fx.ravel(), fy.ravel())
occ[jj, ii] = True
lul = (LX - BASE['x']) * ca + (LY - BASE['y']) * sa
lvl = -(LX - BASE['x']) * sa + (LY - BASE['y']) * ca
base_mask = 1 - smoothstep(0.0, 2.5, np.hypot(np.maximum(np.abs(lul) - YW / 2 + 0.5, 0), np.maximum(np.abs(lvl) - YD / 2 + 0.5, 0)))


def base_local(u, v):
    return BASE['x'] + u * ca - v * sa, BASE['y'] + u * sa + v * ca


gx_, gy_ = base_local(-YW / 2 + 5.5, YD / 2 - 5.0)
BASE['garage'] = (gx_, gy_)
inst['base_garage'].append((gx_, gy_, BASE['h'] - 0.02, BASE['rot'], 1.0, 0.5))
GW, GD, GH, GR = 3.2, 5.6, 2.15, 2.75
G_U, G_V = -YW / 2 + 5.5, YD / 2 - 5.0       # środek garażu w układzie placu


def gar_local(x, y):
    return base_local(G_U + x, G_V + y)


inst['base_garage_interior'].append((gx_, gy_, BASE['h'] - 0.02, BASE['rot'], 1.0, 0.5))
dx_, dy_ = gar_local(0.0, -GD / 2 - 0.035)
DOOR_TOP = GH - 0.35
inst['base_garage_door'].append((dx_, dy_, BASE['h'] - 0.02 + DOOR_TOP, BASE['rot'], 1.0, 0.5, 0.0))
sx_, sy_ = gar_local(GW / 2 - 0.38, -1.2)
inst['tool_shovel'].append((sx_, sy_, BASE['h'] - 0.02 + 0.12, BASE['rot'] + math.pi / 2, 1.0, 0.5, 0.2))
BASE['door'] = (dx_, dy_, BASE['h'] - 0.02 + DOOR_TOP)
BASE['shovel'] = (sx_, sy_, BASE['h'] + 0.6)
BASE['rack'] = gar_local(1.1, 1.6) + (BASE['h'] + 1.0,)
rdx_, rdy_ = gar_local(0.78 - 0.03, 1.75 - 0.03)
inst['rack_door'].append((rdx_, rdy_, BASE['h'] - 0.02, BASE['rot'], 1.0, 0.5, 0.0))
BASE['rack_door'] = (rdx_, rdy_, BASE['h'])
BASE['computer'] = gar_local(-0.6, 2.35) + (BASE['h'] + 1.1,)
BASE['lamp'] = gar_local(0.0, 0.3) + (BASE['h'] - 0.02 + GH - 0.12,)
inst['base_yard'].append((BASE['x'], BASE['y'], BASE['h'] - 0.02, BASE['rot'], 1.0, 0.5))
# wieża kratowa przy przednim prawym narożniku placu (części jako osobne prototypy, ta sama transformacja)
tx_, ty_ = base_local(YW / 2 - 6.5, -YD / 2 + 5.5)
BASE['tower'] = (tx_, ty_)
for part in ['wieza_fundamenty', 'wieza_nogi', 'wieza_kratownica', 'wieza_drabina', 'wieza_podest']:
    inst[part].append((tx_, ty_, BASE['h'] - 0.02, BASE['rot'] + 0.35, 1.0, 0.5))
print('[map01] baza w', round(BASE['x']), round(BASE['y']))

# podjazd ze żwiru od drogi do bramy (brama na środku przedniego boku)
GATE = base_local(0.0, -YD / 2)
BASE['gate'] = GATE
drive_len = 5.0 + _road['hw'] + 1.0
drv = 1 - smoothstep(0.0, 1.5, np.hypot(np.maximum(np.abs(lul) - 3.2, 0),
                                         np.maximum(np.abs(lvl + YD / 2 + drive_len / 2) - drive_len / 2, 0)))
base_mask = np.maximum(base_mask, drv)
occ |= drv > 0.5

# kolidery bazy (prostokąty: x, y, pół-szer., pół-głęb., obrót) w układzie Blendera
def _col(u, v, hu, hv, extra_rot=0.0):
    x, y = base_local(u, v)
    return [float(x), float(y), float(hu), float(hv), float(BASE['rot'] + extra_rot)]


GW, GD = 3.2, 5.6
G_U, G_V = -YW / 2 + 5.5, YD / 2 - 5.0
hw_, hd_ = YW / 2, YD / 2
cols = [
    _col(G_U - GW / 2, G_V, 0.12, GD / 2 + 0.05), _col(G_U + GW / 2, G_V, 0.12, GD / 2 + 0.05),   # ściany boczne
    _col(G_U, G_V + GD / 2, GW / 2 + 0.05, 0.12),                                                # tylna
    _col(G_U - GW / 2 + 0.09, G_V - GD / 2, 0.12, 0.12), _col(G_U + GW / 2 - 0.09, G_V - GD / 2, 0.12, 0.12),
    _col(G_U, G_V - GD / 2, GW / 2 - 0.18, 0.1) + [1.0],                                         # brama (typ 1)
    _col(G_U - 0.65, G_V + 2.4, 0.9, 0.38), _col(G_U + 1.1, G_V + 2.23, 0.36, 0.5),             # biurko, szafa
    _col(hw_ - 4.5, hd_ - 2.2, 3.05, 1.25),                 # kontener
    _col(2.0, 3.0, 0.5, 0.8), _col(3.9, 2.6, 0.5, 0.65), _col(2.8, 5.0, 0.5, 0.95),   # bębny kablowe
    _col(-hw_ + 11.25, hd_ - 2.0, 1.4, 0.45),               # palety
    _col(0.0, hd_, hw_, 0.08), _col(-hw_, 0.0, 0.08, hd_), _col(hw_, 0.0, 0.08, hd_),  # ogrodzenie: tył i boki
    _col(-(hw_ + 3.0) / 2, -hd_, (hw_ - 3.0) / 2, 0.08), _col((hw_ + 3.0) / 2, -hd_, (hw_ - 3.0) / 2, 0.08),  # przód z bramą
]
tr = BASE['rot'] + 0.35
for a in (90, 210, 330):
    lx, ly = 2.45 * math.cos(math.radians(a)), 2.45 * math.sin(math.radians(a))
    wx = BASE['tower'][0] + lx * math.cos(tr) - ly * math.sin(tr)
    wy = BASE['tower'][1] + lx * math.sin(tr) + ly * math.cos(tr)
    cols.append([float(wx), float(wy), 0.7, 0.7, float(tr)])   # fundamenty nóg wieży
BASE['colliders'] = [c_ + [0.0] * (6 - len(c_)) for c_ in cols]

# --- słupy energetyczne wzdłuż dróg głównych (+ przewody)
print('[map01] słupy')
for rd_ in ROADS:
    if rd_['cls'] == 'ulica':
        continue
    pts = rd_['pts']
    seg = np.diff(pts, axis=0)
    seglen = np.hypot(seg[:, 0], seg[:, 1])
    cum = np.concatenate([[0], np.cumsum(seglen)])
    prev_top = None
    s_ = 20.0
    while s_ < cum[-1] - 20:
        k = max(min(np.searchsorted(cum, s_) - 1, len(seg) - 1), 0)
        tt = (s_ - cum[k]) / max(seglen[k], 1e-6)
        p = pts[k] + seg[k] * tt
        dx, dy = seg[k] / max(seglen[k], 1e-6)
        nx, ny = -dy, dx
        off = rd_['hw'] + 3.2
        cx, cy = p[0] + nx * off, p[1] + ny * off
        jj, ii = occ_idx(np.array([cx]), np.array([cy]))
        rdist, _, rw = river_info_at(np.array([cx]), np.array([cy]))
        ok = not in_water[jj[0], ii[0]] and rdist[0] > rw[0] + 6 and lake_e(np.array([cx]), np.array([cy]))[0] > 1.1
        ok = ok and math.hypot(cx - BASE['gate'][0], cy - BASE['gate'][1]) > 18.0   # nie zastawiaj wjazdu do bazy
        if ok:
            z = float(sample_grid(H, cx, cy))
            rot = math.atan2(dy, dx) + math.pi / 2
            inst['power_pole'].append((cx, cy, z - 0.3, rot, 1.0, rng.random()))
            occ[jj[0], ii[0]] = True
            # punkty zaczepienia przewodów (poprzeczka wzdłuż lokalnej osi X)
            cr, sr = math.cos(rot), math.sin(rot)
            top = [(cx + ox * cr, cy + ox * sr, z - 0.3 + 8.75) for ox in (-0.85, 0.0, 0.85)]
            if prev_top is not None and np.hypot(cx - prev_top[1][0], cy - prev_top[1][1]) < 60:
                for a, b_ in zip(prev_top, top):
                    WIRES.append((a, b_))
            prev_top = top
        else:
            prev_top = None
        s_ += 45.0

# kościoły przy centrach
for t in TOWNS:
    for attempt in range(40):
        a = rng.uniform(0, 2 * math.pi)
        rr = rng.uniform(25, 70)
        if try_place('church', t['pos'][0] + rr * math.cos(a), t['pos'][1] + rr * math.sin(a),
                     rng.uniform(0, 2 * math.pi), margin=4.0, tint=0.5):
            break

order = sorted(ROADS, key=lambda r: {'ulica': 0, 'glowna': 1, 'wyjazd': 2}[r['cls']])
for rd_ in order:
    pts = rd_['pts']
    seg = np.diff(pts, axis=0)
    seglen = np.hypot(seg[:, 0], seg[:, 1])
    cum = np.concatenate([[0], np.cumsum(seglen)])
    s = rng.uniform(0, 10)
    while s < cum[-1] - 2:
        k = min(np.searchsorted(cum, s) - 1, len(seg) - 1)
        k = max(k, 0)
        tt = (s - cum[k]) / max(seglen[k], 1e-6)
        p = pts[k] + seg[k] * tt
        dx, dy = seg[k] / max(seglen[k], 1e-6)
        ang = math.atan2(dy, dx)
        town, rel = nearest_town(p[0], p[1])
        step = 6.0
        if rel < 1.05:
            city = town['kind'] == 'miasto'
            p_build = (1.0 - 0.55 * rel) if city else (0.95 - 0.5 * rel)
            for side in (1, -1):
                if rng.random() > p_build:
                    continue
                if city:
                    if rel < 0.35:
                        proto = rng.choice(['townhouse', 'townhouse', 'shop', 'block'])
                    elif rel < 0.7:
                        proto = rng.choice(['block', 'block', 'townhouse', 'house_modern', 'shop'])
                    else:
                        proto = rng.choice(['house_tall', 'house_modern', 'house_small', 'block'])
                    setback = rng.uniform(2.5, 6.0)
                else:
                    proto = rng.choice(['house_small', 'house_small', 'house_tall', 'house_modern', 'barn'],
                                       p=[0.35, 0.15, 0.2, 0.12, 0.18])
                    setback = rng.uniform(6.0, 13.0)
                w, d = PROTO_DIMS[proto]
                off = rd_['hw'] + setback + d / 2
                nx, ny = -dy * side, dx * side
                cx, cy = p[0] + nx * off, p[1] + ny * off
                rot = ang if side == 1 else ang + math.pi
                if try_place(proto, cx, cy, rot):
                    step = max(step, w + rng.uniform(3, 9 if not city else 4))
                    if not city and proto != 'barn' and rng.random() < 0.65:
                        fo = rd_['hw'] + 2.2
                        inst['fence_wood'].append((p[0] + nx * fo, p[1] + ny * fo,
                                                   float(sample_grid(H, p[0] + nx * fo, p[1] + ny * fo)) - 0.05,
                                                   rot, 1.0, rng.random()))
                    # ogródek z drzewem za domem na wsi
                    if not city and rng.random() < 0.6:
                        bx, by = cx + nx * (d / 2 + rng.uniform(5, 12)), cy + ny * (d / 2 + rng.uniform(5, 12))
                        jj, ii = occ_idx(np.array([bx]), np.array([by]))
                        if not occ[jj[0], ii[0]] and not in_water[jj[0], ii[0]]:
                            inst['tree_deciduous'].append((bx, by, float(sample_grid(H, bx, by)) - 0.2,
                                                           rng.uniform(0, 6.28), rng.uniform(0.7, 1.1), rng.random()))
        elif rd_['cls'] != 'ulica' and rng.random() < 0.012:
            # samotne gospodarstwo
            side = rng.choice([1, -1])
            nx, ny = -dy * side, dx * side
            off = rd_['hw'] + 12
            cx, cy = p[0] + nx * (off + 5), p[1] + ny * (off + 5)
            rot = ang if side == 1 else ang + math.pi
            if try_place('house_small', cx, cy, rot):
                bx = cx + nx * 20 + dx * 6
                by = cy + ny * 20 + dy * 6
                try_place('barn', bx, by, rot)
                step = 30
        s += step

# --- rozwój miejscowości w kolejnych latach: nowe domy przy drogach na obrzeżach (gra pokazuje je wg daty)
GROWTH = []
grng = np.random.default_rng(SEED + 900)
for rd_ in ROADS:
    pts = rd_['pts']
    seg = np.diff(pts, axis=0)
    seglen = np.hypot(seg[:, 0], seg[:, 1])
    cum = np.concatenate([[0], np.cumsum(seglen)])
    s = grng.uniform(0, 12)
    while s < cum[-1] - 2:
        k = max(min(np.searchsorted(cum, s) - 1, len(seg) - 1), 0)
        tt = (s - cum[k]) / max(seglen[k], 1e-6)
        p = pts[k] + seg[k] * tt
        dx, dy = seg[k] / max(seglen[k], 1e-6)
        ang = math.atan2(dy, dx)
        town, rel = nearest_town(p[0], p[1])
        step = 7.0
        city = town['kind'] == 'miasto'
        if 0.45 < rel < (1.6 if city else 1.9) and math.hypot(p[0] - BASE['gate'][0], p[1] - BASE['gate'][1]) > 40:
            for side in (1, -1):
                if grng.random() > (0.55 if city else 0.45):
                    continue
                if city:
                    proto = grng.choice(['house_modern', 'house_modern', 'house_tall', 'block', 'shop', 'townhouse'], p=[0.32, 0.12, 0.16, 0.18, 0.1, 0.12])
                    setback = grng.uniform(3.0, 7.0)
                else:
                    proto = grng.choice(['house_modern', 'house_small', 'house_tall'], p=[0.5, 0.25, 0.25])
                    setback = grng.uniform(6.0, 12.0)
                w, d = PROTO_DIMS[proto]
                off = rd_['hw'] + setback + d / 2
                nx, ny = -dy * side, dx * side
                cx, cy = p[0] + nx * off, p[1] + ny * off
                rot = ang if side == 1 else ang + math.pi
                if try_place(str(proto), cx, cy, rot):
                    # bliżej centrum – wcześniej; dalej – później (do ~2030)
                    year = 2000.6 + (rel - 0.45) / 1.3 * 26.0 + grng.uniform(-2.5, 2.5)
                    pop = {'block': 120, 'townhouse': 14, 'shop': 0}.get(str(proto), 3.4)
                    GROWTH.append(dict(proto=str(proto), x=float(cx), y=float(cy), year=float(min(max(year, 2000.6), 2032.0)),
                                       town=town['name'], pop=float(pop)))
                    step = max(step, w + grng.uniform(3, 8))
        s += step
print('[map01] przyszłe domy (rozwój miejscowości):', len(GROWTH))

def box_blur(a, r):
    a = a.astype(np.float64)
    for ax in (0, 1):
        cs = np.cumsum(np.pad(a, [(r + 1, r) if k == ax else (0, 0) for k in (0, 1)], mode='edge'), axis=ax)
        if ax == 0:
            a = (cs[2 * r + 1:, :] - cs[:-2 * r - 1, :]) / (2 * r + 1)
        else:
            a = (cs[:, 2 * r + 1:] - cs[:, :-2 * r - 1]) / (2 * r + 1)
    return a.astype(FT)


exec(open(os.path.join(PROJECT, 'tools', 'blender', 'future_roads.py')).read())

print('[map01] drzewa')
TS = 8.5
tx_ = np.arange(-S / 2 + 10, S / 2 - 10, TS)
TX, TY = np.meshgrid(tx_, tx_)
TX = TX + rng.uniform(-TS * 0.45, TS * 0.45, TX.shape)
TY = TY + rng.uniform(-TS * 0.45, TS * 0.45, TY.shape)
TX, TY = TX.ravel(), TY.ravel()
jj, ii = occ_idx(TX, TY)
dens = forest[jj, ii] * 0.92 + (1 - forest[jj, ii]) * (1 - fields[jj, ii]) * 0.012 * (1 - town_core[jj, ii])
keep = (rng.random(len(TX)) < dens * CFG['trees']) & ~occ[jj, ii] & ~in_water[jj, ii] & (riverL[jj, ii] > 12) & (slope[jj, ii] < 0.9)
TX, TY = TX[keep], TY[keep]
TZ = sample_grid(H, TX, TY) - 0.3
hl = sample_grid(highland, TX, TY)
conif_p = np.clip(0.25 + 0.6 * hl + 0.25 * fbm((TX + S / 2) / S, (TY + S / 2) / S, 9, 2, SEED + 50), 0.05, 0.95)
is_con = rng.random(len(TX)) < conif_p
_av = np.array(CFG['avoid'] or [(1e9, 1e9)], float)
for x, y, z, cn in zip(TX, TY, TZ, is_con):
    t_ = (float(x), float(y), float(z), float(rng.uniform(0, 6.283)), float(rng.uniform(0.75, 1.3)), float(rng.random()))
    if np.hypot(_av[:, 0] - x, _av[:, 1] - y).min() < 11:   # plac stacji: drzewa wycięte
        continue
    inst['tree_conifer' if cn else 'tree_deciduous'].append(t_)

print('[map01] liczba instancji:', {k: len(v) for k, v in inst.items()})

for _n in ('town_d', 'fn', 'forest_v', 'fz_noise', 'loc', 'strip', 'fu_frac', 'seg_len', 'vv', 'fv_frac', 'edge_u', 'edge_v', 'sid', 'fid', 'nstr', 'blk', 'fang', 'theta',
           'lul', 'lvl', 'drv', '_bnear', 'HL', 'gyL', 'gxL', 'dens'):
    globals().pop(_n, None)
print('[map01] albedo')
# kolory
def c(r, g, b):
    return np.array([r, g, b], dtype=FT)

gnoise = fbm(LU, LV, 40, 3, SEED + 40)
gnoise2 = fbm(LU, LV, 160, 2, SEED + 41)
grass = c(0.34, 0.49, 0.19)[None, None, :] * (1 + 0.18 * gnoise[..., None] + 0.08 * gnoise2[..., None])
dry = c(0.47, 0.50, 0.25)
grass = grass + (dry - grass) * (0.45 * highL[..., None] * smoothstep(-0.1, 0.4, gnoise)[..., None])
col = grass
forest_floor = c(0.16, 0.24, 0.10) * (1 + 0.15 * gnoise2[..., None])
col = col + (forest_floor - col) * forest[..., None]

crop_cols = np.array(dtype=FT, object=[[0.80, 0.69, 0.38],   # pszenica
                      [0.44, 0.60, 0.21],   # zielone zboże
                      [0.43, 0.33, 0.23],   # zaorane
                      [0.80, 0.76, 0.33],   # rzepak
                      [0.56, 0.62, 0.30],   # kukurydza / młode
                      [0.40, 0.55, 0.22]])  # łąka
fc = crop_cols[np.minimum(field_crop, 5)]
proj = fu_
stripes = 0.5 + 0.5 * np.sin(proj * (2 * math.pi / 3.2))
fc = fc * (0.9 + 0.1 * stripes[..., None]) * (1 + 0.06 * gnoise2[..., None])
fmask = (fields * field_edge)[..., None]
col = col + (fc - col) * fmask
hedge = (fields > 0.3) & (field_edge < 0.5)
col = np.where(hedge[..., None], col * 0.78, col)



yard = np.clip(box_blur(bocc_vis, 7) * 2.5, 0, 1)
urban = c(0.45, 0.44, 0.38) * (1 + 0.1 * gnoise2[..., None])
col = col + (urban - col) * (0.75 * yard)[..., None]

rock = c(0.47, 0.45, 0.41) * (1 + 0.12 * gnoise2[..., None])
col = col + (rock - col) * smoothstep(0.45, 0.85, slope)[..., None]

mud = c(0.50, 0.46, 0.34)
col = col + (mud - col) * (water_near * 0.85)[..., None]
under = c(0.30, 0.30, 0.27)
col = np.where(in_water[..., None], under, col)

dirt = c(0.42, 0.39, 0.32)
col = col + (c(0.48, 0.46, 0.42) - col) * base_mask[..., None]
col = col + (dirt - col) * (road_mask * 0.8)[..., None]
col = np.clip(col, 0, 1)



def save_png(name, rgb_or_rgba):
    arr = np.asarray(rgb_or_rgba, dtype=np.float32)
    if arr.shape[2] == 3:
        arr = np.concatenate([arr, np.ones(arr.shape[:2] + (1,), np.float32)], axis=2)
    nm = 'map01_' + name
    if nm in bpy.data.images:
        bpy.data.images.remove(bpy.data.images[nm])
    im = bpy.data.images.new(nm, arr.shape[1], arr.shape[0], alpha=True)
    im.alpha_mode = 'NONE'
    im.colorspace_settings.name = 'Non-Color' if name != 'albedo' else 'sRGB'
    im.pixels.foreach_set(np.clip(arr, 0, 1).ravel())
    path = os.path.join(OUT_DIR, name + '.png')
    im.filepath_raw = path
    im.file_format = 'PNG'
    try:
        im.save(filepath=path)
    except TypeError:
        im.save()
    return im


img = save_png('albedo', col)
# miniatura do ekranu nowej gry: teren z cieniowaniem, woda i drogi
_k = LN // 512
_pv = col[:512 * _k, :512 * _k].reshape(512, _k, 512, _k, 3).mean((1, 3))
_hp = sample_grid(H, *np.meshgrid((np.arange(512) + 0.5) * S / 512 - S / 2, (np.arange(512) + 0.5) * S / 512 - S / 2))
_gy, _gx = np.gradient(_hp, S / 512)
_pv = _pv * np.clip(1.05 - 1.1 * _gx + 1.1 * _gy, 0.55, 1.5)[..., None]
_iw = in_water[:512 * _k, :512 * _k].reshape(512, _k, 512, _k).mean((1, 3))[..., None]
_pv = _pv * (1 - _iw) + np.array([0.20, 0.38, 0.52]) * _iw
for rd_ in ROADS:
    for a_, b_ in zip(rd_['pts'][:-1], rd_['pts'][1:]):
        for t_ in np.linspace(0, 1, 5):
            q_ = ((a_ + (b_ - a_) * t_) + S / 2) / S * 512
            j_, i_ = np.clip(q_[1].astype(int), 0, 511), np.clip(q_[0].astype(int), 0, 511)
            _pv[j_, i_] = (0.62, 0.62, 0.60) if rd_['cls'] == 'ulica' else (0.98, 0.93, 0.80)
save_png('preview', _pv)

# --- mapy mieszania materiałów terenu (splat): kolejno od góry warstwy przykrywają niższe
print('[map01] splat')
fe = fields * field_edge
w_mud = np.clip(water_near * 0.9 + in_water, 0, 1)
w_gravel = np.clip(np.maximum(road_mask * 0.85 + yard * 0.55, base_mask), 0, 1)
w_rock = smoothstep(0.42, 0.8, slope)
w_soil = fe * (field_crop == 2)
w_crop = fe * np.isin(field_crop, [0, 3, 4])
w_forest = forest
w_dry = 0.55 * highL * smoothstep(-0.1, 0.4, gnoise)
remaining = np.ones(LX.shape, dtype=FT)
out = {}
for nm, w in (('mud', w_mud), ('gravel', w_gravel), ('rock', w_rock), ('soil', w_soil),
              ('crop', w_crop), ('forest', w_forest), ('dry', w_dry)):
    out[nm] = w * remaining
    remaining = remaining * (1 - w)
splat0 = np.stack([out['soil'], out['forest'], out['rock'], out['mud']], 2)
splat1 = np.stack([out['crop'] + out['dry'], out['gravel'], np.zeros(LX.shape, dtype=FT), np.zeros(LX.shape, dtype=FT)], 2)
save_png('splat0', splat0)
save_png('splat1', splat1)
for _n in ('col', 'grass', 'fc', 'fmask', 'urban', 'rock', 'forest_floor', 'gnoise', 'gnoise2', 'proj', 'stripes', 'out', 'splat0', 'splat1', 'remaining', 'fe', 'w_mud', 'w_gravel',
           'w_rock', 'w_soil', 'w_crop', 'w_forest', 'w_dry', 'LU', 'LV', 'fu_', 'fv_', 'field_edge', 'fields', 'field_ok', 'field_crop', 'yard', 'hedge'):
    globals().pop(_n, None)

# --------------------------------------------------------------------------------------
# 8. Budowa sceny w Blenderze
# --------------------------------------------------------------------------------------
print('[map01] scena')


def get_coll(name, parent):
    c_ = bpy.data.collections.get(name)
    if c_ is None:
        c_ = bpy.data.collections.new(name)
    if c_.name not in parent.children:
        parent.children.link(c_)
    return c_


def clear_coll(c_):
    for ch in list(c_.children):
        clear_coll(ch)
    for ob in list(c_.objects):
        data = ob.data
        bpy.data.objects.remove(ob, do_unlink=True)
        if data is not None and data.users == 0:
            if isinstance(data, bpy.types.Mesh):
                bpy.data.meshes.remove(data)


for nm in ('Cube', 'Light'):
    ob = bpy.data.objects.get(nm)
    if ob is not None:
        bpy.data.objects.remove(ob, do_unlink=True)

root = get_coll('Map01', bpy.context.scene.collection)
clear_coll(root)
C_TER = get_coll('Terrain', root)
C_WAT = get_coll('Water', root)
C_ROAD = get_coll('Roads', root)
C_FUT = get_coll('RoadsFuture', root)
C_TOWN = get_coll('Towns', root)
C_INST = get_coll('Instances', root)
C_PROTO = get_coll('Prototypes', root)
for ng in list(bpy.data.node_groups):
    if ng.name.startswith('GN_Inst_'):
        bpy.data.node_groups.remove(ng)

MATS = {}


def mat(name, color, rough=0.8, tint=False, emissive=0.0, alpha=1.0):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.diffuse_color = (*color, alpha)
    m.use_nodes = True
    bsdf = next((n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
    if bsdf:
        bsdf.inputs['Base Color'].default_value = (*color, 1.0)
        bsdf.inputs['Roughness'].default_value = rough
        bsdf.inputs['Alpha'].default_value = alpha
    m['engine_color'] = list(color)
    m['engine_tint'] = 1 if tint else 0
    m['engine_rough'] = rough
    m['engine_emissive'] = emissive
    MATS[name] = m
    return m


def srgb2lin(c_):
    return tuple(((v + 0.055) / 1.055) ** 2.4 if v > 0.04045 else v / 12.92 for v in c_)


# kolory podawane w sRGB, w Blenderze materiały liniowe
def M(name, srgb, **kw):
    return mat(name, srgb2lin(srgb), **kw)


M('Wall_Plaster', (0.92, 0.88, 0.78), tint=True)
M('Wall_White', (0.93, 0.93, 0.90), tint=True)
M('Wall_Brick', (0.62, 0.32, 0.24))
M('Wall_Wood', (0.45, 0.30, 0.18))
M('Wall_Concrete', (0.78, 0.77, 0.73), tint=True)
M('Roof_Red', (0.66, 0.24, 0.16), rough=0.6)
M('Roof_Dark', (0.25, 0.26, 0.28), rough=0.6)
M('Roof_Brown', (0.42, 0.25, 0.17), rough=0.6)
M('Roof_Flat', (0.40, 0.40, 0.40))
M('Roof_Tin', (0.55, 0.57, 0.58), rough=0.4)
M('Window', (0.18, 0.24, 0.30), rough=0.15, emissive=0.0)
M('Door', (0.30, 0.20, 0.13))
M('Trim', (0.85, 0.85, 0.83))
M('Shop_Sign', (0.20, 0.45, 0.70))
M('Church_Wall', (0.90, 0.86, 0.74))
M('Church_Roof', (0.30, 0.40, 0.32), rough=0.5)
M('Trunk', (0.33, 0.24, 0.17))
M('Bark_Pine', (0.45, 0.36, 0.30))
M('Needles', (0.30, 0.42, 0.22), tint=True)
M('Bark_Broad', (0.42, 0.38, 0.33))
M('Leaves_Broad', (0.36, 0.50, 0.22), tint=True)
M('Leaves_Conifer', (0.15, 0.30, 0.15), tint=True)
M('Leaves_Deciduous', (0.27, 0.45, 0.17), tint=True)
M('Road_Asphalt', (0.25, 0.25, 0.26), rough=0.9)
M('Road_Street', (0.31, 0.31, 0.31), rough=0.9)
M('Road_Pobocze', (0.42, 0.38, 0.32), rough=0.95)
M('Water', (0.16, 0.30, 0.36), rough=0.05, alpha=0.85)
M('Blacha_Garaz', (0.62, 0.64, 0.62))
M('Brama', (0.30, 0.42, 0.34))
M('Kontener', (0.55, 0.18, 0.12))
M('Metal_Pipe', (0.45, 0.46, 0.47), rough=0.45)
M('Wood_Drum', (0.55, 0.42, 0.28))
M('Beton', (0.62, 0.61, 0.58))
M('Kabel', (0.04, 0.04, 0.045), rough=0.5)
M('Pole_Wood', (0.30, 0.22, 0.16))
M('Insulator', (0.75, 0.78, 0.80), rough=0.3)
M('Fence_Wood', (0.50, 0.40, 0.30))
M('Antena', (0.85, 0.86, 0.86), rough=0.4)
M('Beczka', (0.10, 0.25, 0.55), rough=0.5)
M('Stal_Ocynk', (0.62, 0.64, 0.66), rough=0.35)
M('Krata', (0.45, 0.47, 0.48), rough=0.5)
M('Lampa', (0.9, 0.05, 0.03), rough=0.3)
M('Biurko', (0.55, 0.40, 0.26))
M('Krzeslo', (0.08, 0.08, 0.09), rough=0.6)
M('Plastik_Bez', (0.80, 0.77, 0.68), rough=0.5)
M('Ekran', (0.05, 0.45, 0.48), rough=0.2, emissive=1.0)
M('Szafa', (0.04, 0.04, 0.045), rough=0.5)
M('Serwer', (0.16, 0.17, 0.18), rough=0.45)
M('LED_Green', (0.1, 1.0, 0.25), emissive=1.0)
M('LED_Amber', (1.0, 0.6, 0.05), emissive=1.0)
M('Logo_Dostawca', (0.05, 0.25, 0.75), rough=0.4)
M('Swietlowka', (1.0, 0.98, 0.92), emissive=1.0)
M('Karton', (0.62, 0.48, 0.30))
M('Stal_Lopata', (0.45, 0.46, 0.47), rough=0.4)
M('Trzonek', (0.62, 0.46, 0.28))
M('Szafa_Zewn', (0.66, 0.68, 0.66), rough=0.5)
M('Tasma', (0.55, 0.42, 0.22))
M('Faceplate', (1.0, 1.0, 1.0), rough=0.45)
M('Zacisk_Plus', (0.75, 0.08, 0.05), rough=0.4)
M('CEE_Blue', (0.1, 0.3, 0.75), rough=0.4)
M('Bialy_Plastik', (0.92, 0.92, 0.9), rough=0.4)
M('Radom', (0.80, 0.81, 0.80), rough=0.55)          # osłona anteny (włókno szklane)
M('Radom_Kapsel', (0.42, 0.43, 0.44), rough=0.5)    # zaślepki anteny
M('RRU_Alu', (0.58, 0.60, 0.61), rough=0.38)        # odlew aluminiowy RRU
M('Zlacze', (0.80, 0.79, 0.74), rough=0.22)         # złącza 7/16 DIN i 4.3-10 (posrebrzane)
M('Swiatlowod', (0.95, 0.78, 0.10), rough=0.4)      # żółty światłowód jednomodowy
M('Torba', (0.10, 0.12, 0.14), rough=0.8)           # torba montera
M('RRU_Ciemny', (0.30, 0.32, 0.34), rough=0.42)     # ciemnoszary odlew radia
M('Farba_Zolta', (0.85, 0.62, 0.08), rough=0.45)    # wciągarka

# ---- teren
print('[map01] siatka terenu')
me = bpy.data.meshes.new('Terrain')
verts = np.stack([GX.ravel(), GY.ravel(), H.ravel()], 1).astype(np.float32)
me.vertices.add(N * N)
me.vertices.foreach_set('co', verts.ravel())
jj_, ii_ = np.meshgrid(np.arange(N - 1), np.arange(N - 1), indexing='ij')
a_ = (jj_ * N + ii_).ravel()
quads = np.stack([a_, a_ + 1, a_ + N + 1, a_ + N], 1).astype(np.int32)
F = len(quads)
me.loops.add(F * 4)
me.loops.foreach_set('vertex_index', quads.ravel())
me.polygons.add(F)
me.polygons.foreach_set('loop_start', np.arange(0, F * 4, 4, dtype=np.int32))
me.update(calc_edges=True)
uvl = me.uv_layers.new(name='UVMap')
vi = quads.ravel()
uv = np.stack([(vi % N) / (N - 1), (vi // N) / (N - 1)], 1).astype(np.float32)
uvl.data.foreach_set('uv', uv.ravel())
me.shade_smooth()
ter_mat = bpy.data.materials.get('Terrain') or bpy.data.materials.new('Terrain')
ter_mat.use_nodes = True
nt = ter_mat.node_tree
for n_ in list(nt.nodes):
    if n_.type == 'TEX_IMAGE':
        nt.nodes.remove(n_)
tex = nt.nodes.new('ShaderNodeTexImage')
tex.image = img
tex.interpolation = 'Linear'
tex.extension = 'EXTEND'
bsdf = next(n_ for n_ in nt.nodes if n_.type == 'BSDF_PRINCIPLED')
bsdf.inputs['Roughness'].default_value = 0.95
nt.links.new(tex.outputs['Color'], bsdf.inputs['Base Color'])
me.materials.append(ter_mat)
ter = bpy.data.objects.new('Terrain', me)
ter['map_size'] = S
ter['map_res'] = N
C_TER.objects.link(ter)

# ---- woda
print('[map01] woda')


def ribbon_mesh(name, pts, z, hw, mat_name, uv_scale=10.0, closed_ends=False):
    pts = np.asarray(pts)
    n = len(pts)
    tang = np.gradient(pts, axis=0)
    tang /= np.maximum(np.linalg.norm(tang, axis=1, keepdims=True), 1e-6)
    nrm = np.stack([-tang[:, 1], tang[:, 0]], 1)
    hw = np.broadcast_to(np.asarray(hw, dtype=np.float64), (n,))
    L = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(pts, axis=0).T))])
    left = pts + nrm * hw[:, None]
    right = pts - nrm * hw[:, None]
    vs = np.empty((n * 2, 3))
    vs[0::2, :2], vs[1::2, :2] = left, right
    vs[0::2, 2] = vs[1::2, 2] = z
    faces = [(2 * k, 2 * k + 1, 2 * k + 3, 2 * k + 2) for k in range(n - 1)]
    me_ = bpy.data.meshes.new(name)
    me_.from_pydata(vs.tolist(), [], faces)
    uvl_ = me_.uv_layers.new(name='UVMap')
    for poly in me_.polygons:
        for li in poly.loop_indices:
            v = me_.loops[li].vertex_index
            uvl_.data[li].uv = ((v % 2), L[v // 2] / uv_scale)
    # normalne w górę -> sprawdź orientację
    me_.update()
    if me_.polygons[0].normal.z < 0:
        for poly in me_.polygons:
            poly.flip()
    me_.materials.append(MATS[mat_name])
    ob_ = bpy.data.objects.new(name, me_)
    return ob_


for li_, L_ in enumerate(LAKES):
    lname = 'Lake' if li_ == 0 else 'Lake_%d' % (li_ + 1)
    lake_pts = []
    for k in range(96):
        a = 2 * math.pi * k / 96
        # promień brzegu w kierunku a: e(x,y)=1, rozwiązane numerycznie
        lo, hi = 0.0, 900.0
        for _ in range(30):
            mid = (lo + hi) / 2
            x = L_['c'][0] + mid * math.cos(a)
            y = L_['c'][1] + mid * math.sin(a)
            if lake_one(L_, np.array([x]), np.array([y]))[0] < 1.06:
                lo = mid
            else:
                hi = mid
        lake_pts.append((L_['c'][0] + lo * math.cos(a), L_['c'][1] + lo * math.sin(a), L_['level']))
    lme = bpy.data.meshes.new(lname)
    lme.from_pydata(lake_pts + [(L_['c'][0], L_['c'][1], L_['level'])], [],
                    [(k, (k + 1) % 96, 96) for k in range(96)])
    lme.update()
    if lme.polygons[0].normal.z < 0:
        for poly in lme.polygons:
            poly.flip()
    lme.materials.append(MATS['Water'])
    lake_ob = bpy.data.objects.new(lname, lme)
    lake_ob['water_level'] = L_['level']
    lake_ob['kind'] = 'lake'
    C_WAT.objects.link(lake_ob)

for rv in RIVERS:
    ob = ribbon_mesh(rv['name'], rv['pts'], 0.0, rv['width'] + 1.0, 'Water', uv_scale=20.0)
    co = np.empty(len(ob.data.vertices) * 3)
    ob.data.vertices.foreach_get('co', co)
    co = co.reshape(-1, 3)
    co[:, 2] = np.repeat(rv['wl'], 2)
    ob.data.vertices.foreach_set('co', co.ravel())
    ob.data.update()
    ob['kind'] = 'river'
    ob['centerline'] = [float(v) for v in rv['pts'][::4].ravel()]
    C_WAT.objects.link(ob)

def add_road_shoulders(ob_, pts, zc, hw, bridge=None):
    """Skośne pobocze ze żwiru po obu stronach jezdni: od krawędzi asfaltu w dół do terenu.
    Bez tego asfalt był cienką płytą wiszącą ~40 cm nad ziemią (z boku widać było szczelinę)."""
    pts = np.asarray(pts)
    tang = np.gradient(pts, axis=0)
    tang /= np.maximum(np.linalg.norm(tang, axis=1, keepdims=True), 1e-6)
    nrm = np.stack([-tang[:, 1], tang[:, 0]], 1)
    me_ = ob_.data
    bm_ = bmesh.new()
    bm_.from_mesh(me_)
    uvl = bm_.loops.layers.uv.active
    mi = len(me_.materials)
    me_.materials.append(MATS['Road_Pobocze'])
    n = len(pts)
    br = np.zeros(n, bool) if bridge is None else np.asarray(bridge, bool)
    if br.any():
        # most: płyta z betonu (boki 0,9 m) i bariery stalowe; pobocze dopiero za przyczółkiem
        mb = len(me_.materials)
        me_.materials.append(MATS['Beton'])
        ms = len(me_.materials)
        me_.materials.append(MATS['Stal_Ocynk'])
        brx = br.copy()
        for k in range(n):
            if br[max(k - 2, 0):k + 3].any():
                brx[k] = True
        br = brx
        def quad(a, b_, c, d, m):
            f = bm_.faces.new([bm_.verts.new(tuple(v)) for v in (a, b_, c, d)])
            f.material_index = m
            for l in f.loops:
                l[uvl].uv = (0.5, 0.0)
        for s_ in (1, -1):
            for k in range(n - 1):
                if not (br[k] and br[k + 1]):
                    continue
                p0 = np.array([*(pts[k] + nrm[k] * s_ * hw), zc[k]])
                p1 = np.array([*(pts[k + 1] + nrm[k + 1] * s_ * hw), zc[k + 1]])
                o0 = p0 + np.array([*(nrm[k] * s_ * 0.35), 0.0])
                o1 = p1 + np.array([*(nrm[k + 1] * s_ * 0.35), 0.0])
                dz = np.array([0, 0, 0.9])
                quad(p0 - dz, p1 - dz, o1 - dz, o0 - dz, mb)          # spód wspornika
                quad(o0 - dz, o1 - dz, o1 + [0, 0, 0.2], o0 + [0, 0, 0.2], mb)   # bok płyty (gzyms)
                quad(o0 + [0, 0, 0.2], o1 + [0, 0, 0.2], p1 + [0, 0, 0.2], p0 + [0, 0, 0.2], mb)   # kapa chodnikowa
                quad(p0, p1, p1 + [0, 0, 0.2], p0 + [0, 0, 0.2], mb)
                for hh in (0.75, 1.0):   # bariera: dwie taśmy
                    a, c = p0 + [0, 0, hh], p1 + [0, 0, hh]
                    quad(a, c, c + [0, 0, 0.12], a + [0, 0, 0.12], ms)
                if k % 2 == 0:   # słupek bariery
                    q = (p0 + o0) / 2
                    quad(q + [0, 0, 0.2], q + [0.06, 0.06, 0.2], q + [0.06, 0.06, 1.12], q + [0, 0, 1.12], ms)
        # filary: co ~16 m pod płytą (dwa słupy z oczepem), aż do dna koryta
        idx = [k for k in range(2, n - 2) if br[k - 2] and br[k + 2]]
        for k in idx[::2]:
            for s_ in (1, -1):
                c = pts[k] + nrm[k] * s_ * (hw - 1.2)
                g = float(sample_grid(H, c[0], c[1])) - 1.5
                top = zc[k] - 0.9
                if top - g < 1.0:
                    continue
                r = 0.45
                for a0 in range(8):
                    a1 = a0 + 1
                    p0_ = (c[0] + r * math.cos(a0 * math.pi / 4), c[1] + r * math.sin(a0 * math.pi / 4))
                    p1_ = (c[0] + r * math.cos(a1 * math.pi / 4), c[1] + r * math.sin(a1 * math.pi / 4))
                    quad(np.array([*p0_, g]), np.array([*p1_, g]), np.array([*p1_, top]), np.array([*p0_, top]), mb)
            a = np.array([*(pts[k] + nrm[k] * (hw - 0.6)), zc[k] - 0.9])
            b2 = np.array([*(pts[k] - nrm[k] * (hw - 0.6)), zc[k] - 0.9])
            t2 = np.array([*(np.array([-nrm[k][1], nrm[k][0]]) * 0.5), 0.0])
            quad(a - t2, b2 - t2, b2 - t2 - [0, 0, 0.7], a - t2 - [0, 0, 0.7], mb)   # oczep
            quad(b2 + t2, a + t2, a + t2 - [0, 0, 0.7], b2 + t2 - [0, 0, 0.7], mb)
    for s_ in (1, -1):
        inner, outer = [], []
        for k in range(n):
            pi_ = pts[k] + nrm[k] * s_ * (hw - 0.03)
            ground_w = 1.6 + 0.6 * max(0.0, zc[k] - 0.6 - float(sample_grid(H, *(pts[k] + nrm[k] * s_ * (hw + 1.6)))))
            po = pts[k] + nrm[k] * s_ * (hw + min(ground_w, 6.0))
            zo = float(sample_grid(H, po[0], po[1])) - 0.10
            inner.append(bm_.verts.new((pi_[0], pi_[1], zc[k] - 0.004)))
            outer.append(bm_.verts.new((po[0], po[1], zo)))
        for k in range(n - 1):
            if br[k] and br[k + 1]:
                continue   # na moście bez pobocza
            q = [inner[k], outer[k], outer[k + 1], inner[k + 1]]
            if s_ < 0:
                q = list(reversed(q))
            f = bm_.faces.new(q)
            f.material_index = mi
            for l in f.loops:
                l[uvl].uv = (0.5, 0.0)
    bm_.normal_update()
    for f in bm_.faces:
        if f.material_index == mi and f.normal.z < 0:
            f.normal_flip()
    bm_.to_mesh(me_)
    bm_.free()
    me_.update()


# ---- drogi
print('[map01] drogi ->', len(ROADS))
for k, rd_ in enumerate(ROADS):
    mat_name = 'Road_Street' if rd_['cls'] == 'ulica' else 'Road_Asphalt'
    ob = ribbon_mesh(rd_['name'], rd_['pts'], 0.0, rd_['hw'], mat_name, uv_scale=rd_['hw'] * 2)
    co = np.empty(len(ob.data.vertices) * 3)
    ob.data.vertices.foreach_get('co', co)
    co = co.reshape(-1, 3)
    lift = {'ulica': 0.22, 'glowna': 0.26, 'wyjazd': 0.30}[rd_['cls']]
    co[:, 2] = np.repeat(rd_['h'], 2) + lift
    ob.data.vertices.foreach_set('co', co.ravel())
    ob.data.update()
    add_road_shoulders(ob, rd_['pts'], rd_['h'] + lift, rd_['hw'], rd_['bridge'])
    ob['kind'] = 'road'
    ob['road_class'] = rd_['cls']
    ob['half_width'] = rd_['hw']
    ob['centerline'] = [float(v) for v in np.stack([rd_['pts'][:, 0], rd_['pts'][:, 1], rd_['h']], 1)[::2].ravel()]
    C_ROAD.objects.link(ob)

# ---- przyszłe drogi (osobna kolekcja: gra pokazuje każdą w jej roku)
for rd_ in FUTURE:
    ob = ribbon_mesh(rd_['name'], rd_['pts'], 0.0, rd_['hw'], 'Road_Street' if rd_['cls'] == 'ulica' else 'Road_Asphalt', uv_scale=rd_['hw'] * 2)
    co = np.empty(len(ob.data.vertices) * 3)
    ob.data.vertices.foreach_get('co', co)
    co = co.reshape(-1, 3)
    lift = 0.20 if rd_['cls'] == 'ulica' else 0.25
    co[:, 2] = np.repeat(rd_['h'], 2) + lift
    ob.data.vertices.foreach_set('co', co.ravel())
    ob.data.update()
    add_road_shoulders(ob, rd_['pts'], rd_['h'] + lift, rd_['hw'], rd_['bridge'])
    ob['road_class'] = rd_['cls']
    ob['half_width'] = rd_['hw']
    ob['year'] = rd_['year']
    ob['title'] = rd_['title']
    ob['town'] = rd_['town']
    ob['centerline'] = [float(v) for v in np.stack([rd_['pts'][:, 0], rd_['pts'][:, 1], rd_['h']], 1).ravel()]
    C_FUT.objects.link(ob)

# ---- przewody energetyczne (cienkie rurki z zwisem)
print('[map01] przewody ->', len(WIRES))
wb = bmesh.new()
for (a, b_) in WIRES:
    a, b_ = np.asarray(a), np.asarray(b_)
    nseg = 8
    pts_ = []
    for k in range(nseg + 1):
        t = k / nseg
        q = a + (b_ - a) * t
        q[2] -= 0.9 * 4 * t * (1 - t)
        pts_.append(q)
    for k in range(nseg):
        p0, p1 = pts_[k], pts_[k + 1]
        ax = p1 - p0
        ax = ax / np.linalg.norm(ax)
        e1 = np.cross(ax, [0, 0, 1.0]); e1 /= np.linalg.norm(e1)
        e2 = np.cross(ax, e1)
        r_ = 0.02
        ring0 = [p0 + r_ * (e1 * math.cos(j * math.pi / 2) + e2 * math.sin(j * math.pi / 2)) for j in range(4)]
        ring1 = [p1 + r_ * (e1 * math.cos(j * math.pi / 2) + e2 * math.sin(j * math.pi / 2)) for j in range(4)]
        v0 = [wb.verts.new(tuple(v)) for v in ring0]
        v1 = [wb.verts.new(tuple(v)) for v in ring1]
        for j in range(4):
            wb.faces.new([v0[j], v0[(j + 1) % 4], v1[(j + 1) % 4], v1[j]])
wme = bpy.data.meshes.new('PowerLines')
wb.to_mesh(wme)
wb.free()
wme.materials.append(MATS['Kabel'])
wob = bpy.data.objects.new('PowerLines', wme)
wob['kind'] = 'prop'
C_ROAD.objects.link(wob)

# ---- baza gracza
bem = bpy.data.objects.new('Base', None)
bem.empty_display_type = 'CUBE'
bem.empty_display_size = 10
bem.location = (BASE['x'], BASE['y'], BASE['h'])
bem.rotation_euler = (0, 0, BASE['rot'])
bem['base_name'] = 'Baza – blaszak'
bem['garage_x'] = BASE['garage'][0]
bem['garage_y'] = BASE['garage'][1]
bem['colliders'] = [v for c_ in BASE['colliders'] for v in c_]
for key in ('door', 'shovel', 'rack', 'computer', 'lamp'):
    bem[key] = [float(v) for v in BASE[key]]
bem['provider'] = 'NordaNet AB (Szwecja)'

C_TOWN.objects.link(bem)

# ---- miejscowości
for t in TOWNS:
    em = bpy.data.objects.new('Town_' + t['name'], None)
    em.empty_display_type = 'CIRCLE'
    em.empty_display_size = t['r']
    em.location = (t['pos'][0], t['pos'][1], float(sample_grid(H, t['pos'][0], t['pos'][1])) + 2)
    em['town_name'] = t['name']
    em['kind'] = t['kind']
    em['population'] = t['pop']
    em['radius'] = t['r']
    C_TOWN.objects.link(em)

# ---- prototypy
print('[map01] prototypy')


class B:
    def __init__(self, name, mats):
        self.name = name
        self.bm = bmesh.new()
        self.mats = mats
        self.mi = {m: i for i, m in enumerate(mats)}
        self.uv = self.bm.loops.layers.uv.new('UVMap')

    def quad_uv(self, pts, uvs, m):
        vs = [self.bm.verts.new(tuple(p)) for p in pts]
        f = self.bm.faces.new(vs)
        f.material_index = self.mi[m]
        for lp, uv in zip(f.loops, uvs):
            lp[self.uv].uv = uv
        return f

    def card(self, base, du, dv, lu, lv, rect, m, centered=False):
        """karta z teksturą: base = środek krawędzi startowej (lub środek, gdy centered)"""
        base, du, dv = np.asarray(base, float), np.asarray(du, float), np.asarray(dv, float)
        if centered:
            base = base - du * lu / 2
        p0 = base - dv * lv / 2
        p1 = base + du * lu - dv * lv / 2
        p2 = base + du * lu + dv * lv / 2
        p3 = base + dv * lv / 2
        u0, v0, u1, v1 = rect   # współrzędne obrazu (0,0 = lewy górny róg)
        self.quad_uv([p0, p1, p2, p3], [(u0, 1 - v1), (u1, 1 - v1), (u1, 1 - v0), (u0, 1 - v0)], m)

    def limb(self, p0, p1, r0, r1, seg, m, tile=1.5, caps=False):
        p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
        ax = p1 - p0
        L = np.linalg.norm(ax)
        ax /= L
        ref = np.array([0, 0, 1.0]) if abs(ax[2]) < 0.9 else np.array([1.0, 0, 0])
        e1 = np.cross(ax, ref); e1 /= np.linalg.norm(e1)
        e2 = np.cross(ax, e1)
        ring = lambda c, r: [c + r * (math.cos(2 * math.pi * k / seg) * e1 + math.sin(2 * math.pi * k / seg) * e2) for k in range(seg)]
        a, b_ = ring(p0, r0), ring(p1, r1)
        for k in range(seg):
            k2 = (k + 1) % seg
            self.quad_uv([a[k], a[k2], b_[k2], b_[k]],
                         [(k / seg * 2, 0), ((k + 1) / seg * 2, 0), ((k + 1) / seg * 2, L / tile), (k / seg * 2, L / tile)], m)
        if caps:
            self.bm.faces.new([self.bm.verts.new(tuple(v)) for v in reversed(a)]).material_index = self.mi[m]
            self.bm.faces.new([self.bm.verts.new(tuple(v)) for v in b_]).material_index = self.mi[m]

    def box(self, x0, y0, z0, x1, y1, z1, m, skip_bottom=True):
        v = [self.bm.verts.new(p) for p in [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
                                             (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]]
        fl = [(4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
        if not skip_bottom:
            fl.append((0, 3, 2, 1))
        for f in fl:
            self.bm.faces.new([v[i] for i in f]).material_index = self.mi[m]

    def gable_x(self, x0, y0, x1, y1, z, zr, m_roof, m_end, over=0.5):
        """dach dwuspadowy z kalenicą wzdłuż X"""
        ym = (y0 + y1) / 2
        t = 0.15
        zl = z - over * (zr - z) / ((y1 - y0) / 2)
        V = lambda p: self.bm.verts.new(p)
        A, Bv = V((x0 - 0.25, y0 - over, zl)), V((x1 + 0.25, y0 - over, zl))
        Cv, D = V((x1 + 0.25, y1 + over, zl)), V((x0 - 0.25, y1 + over, zl))
        R0, R1 = V((x0 - 0.25, ym, zr)), V((x1 + 0.25, ym, zr))
        self.bm.faces.new([A, Bv, R1, R0]).material_index = self.mi[m_roof]
        self.bm.faces.new([Cv, D, R0, R1]).material_index = self.mi[m_roof]
        A2, B2 = V((x0 - 0.25, y0 - over, zl - t)), V((x1 + 0.25, y0 - over, zl - t))
        C2, D2 = V((x1 + 0.25, y1 + over, zl - t)), V((x0 - 0.25, y1 + over, zl - t))
        R02, R12 = V((x0 - 0.25, ym, zr - t)), V((x1 + 0.25, ym, zr - t))
        self.bm.faces.new([R02, R12, B2, A2]).material_index = self.mi[m_roof]
        self.bm.faces.new([R12, R02, D2, C2]).material_index = self.mi[m_roof]
        # szczyty (trójkąty ścian)
        g = [V((x0, y0, z)), V((x0, ym, zr - t)), V((x0, y1, z))]
        self.bm.faces.new([g[2], g[0], g[1]]).material_index = self.mi[m_end]
        g = [V((x1, y0, z)), V((x1, ym, zr - t)), V((x1, y1, z))]
        self.bm.faces.new([g[0], g[2], g[1]]).material_index = self.mi[m_end]
        # krawędzie połaci
        for (p, q, r_, s_) in [(A, R0, R02, A2), (R0, D, D2, R02), (R1, Bv, B2, R12), (Cv, R1, R12, C2)]:
            self.bm.faces.new([p, q, r_, s_]).material_index = self.mi[m_roof]

    def _win(self, wall, axis_pos, side, u, z, w, h, m):
        """okno z ramą i parapetem; wall='y' -> ściana prostopadła do Y, u = współrzędna X (lub Y dla 'x')"""
        def B_(u0, u1, d0, d1, z0, z1, mm):
            # d: odległość na zewnątrz od lica ściany
            a0, a1 = (axis_pos - d1, axis_pos - d0) if side < 0 else (axis_pos + d0, axis_pos + d1)
            if wall == 'y':
                self.box(u0, a0, z0, u1, a1, z1, mm)
            else:
                self.box(a0, u0, z0, a1, u1, z1, mm)
        B_(u - w / 2, u + w / 2, -0.02, 0.025, z, z + h, m)
        if 'Trim' in self.mi:
            f = 0.075
            B_(u - w / 2 - f, u + w / 2 + f, 0.0, 0.07, z + h, z + h + f, 'Trim')
            B_(u - w / 2 - f, u - w / 2, 0.0, 0.07, z, z + h, 'Trim')
            B_(u + w / 2, u + w / 2 + f, 0.0, 0.07, z, z + h, 'Trim')
            B_(u - 0.02, u + 0.02, 0.0, 0.05, z, z + h, 'Trim')          # słupek
            B_(u - w / 2 - 0.12, u + w / 2 + 0.12, 0.0, 0.17, z - 0.06, z, 'Trim')   # parapet

    def windows_y(self, x0, x1, y, side, zs, count, m, w=1.2, h=1.35, door=None):
        """okna na ścianie prostopadłej do Y (side=-1 front, +1 tył)"""
        if count > 0:
            xs = np.linspace(x0, x1, count + 2)[1:-1]
            for z in zs:
                for x in xs:
                    if door is not None and z < 2.0 and abs(x - door[0]) < 1.0:
                        continue
                    self._win('y', y, side, x, z, w, h, m)
        if door is not None:
            x, md = door
            y0_, y1_ = (y - 0.08, y) if side < 0 else (y, y + 0.08)
            self.box(x - 0.55, y0_, 0.0, x + 0.55, y1_, 2.15, md)
            if 'Trim' in self.mi:
                # daszek i schodek
                ya, yb = (y - 1.0, y) if side < 0 else (y, y + 1.0)
                self.box(x - 0.9, ya, 2.45, x + 0.9, yb, 2.55, 'Trim')
                ya, yb = (y - 0.8, y) if side < 0 else (y, y + 0.8)
                self.box(x - 0.8, ya, -0.3, x + 0.8, yb, 0.12, 'Trim')

    def windows_x(self, y0, y1, x, side, zs, count, m, w=1.2, h=1.35):
        if count <= 0:
            return
        ys = np.linspace(y0, y1, count + 2)[1:-1]
        for z in zs:
            for y in ys:
                self._win('x', x, side, y, z, w, h, m)

    def chimney(self, x, y, z0, z1, m):
        self.box(x - 0.35, y - 0.35, z0, x + 0.35, y + 0.35, z1, m)
        if 'Trim' in self.mi:
            self.box(x - 0.42, y - 0.42, z1, x + 0.42, y + 0.42, z1 + 0.12, 'Trim')

    def gutter(self, x0, x1, y, z, m='Trim'):
        if m in self.mi:
            self.box(x0, y - 0.09, z - 0.12, x1, y + 0.09, z, m)

    def corrugated_wall(self, p0, p1, z0, z1, m, period=0.14, depth=0.035, outward=None):
        """ściana z blachy falistej (geometria fal); p0->p1 w płaszczyźnie XY, normalna na zewnątrz = outward"""
        p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
        L = np.linalg.norm(p1 - p0)
        d = (p1 - p0) / L
        o = np.asarray(outward, float)
        n = int(L / period * 4)
        prev = None
        for k in range(n + 1):
            t = k / n
            off = depth * 0.5 * (1 + math.sin(t * L / period * 2 * math.pi))
            q = p0 + d * L * t + o[:2] * off
            cur = ((q[0], q[1], z0), (q[0], q[1], z1), t)
            if prev is not None:
                (a0, a1, ta), (b0, b1, tb) = prev, cur
                pts = [a0, b0, b1, a1]
                # kolejność tak, by normalna szła na zewnątrz
                e1 = np.subtract(b0, a0)
                nn = np.cross(e1, [0, 0, 1.0])
                if np.dot(nn[:2], o[:2]) < 0:
                    pts = [a0, a1, b1, b0]
                self.quad_uv(pts, [(0, 0), (1, 0), (1, 1), (0, 1)], m)
            prev = cur

    def cone(self, cx, cy, z0, z1, r, seg, m, jitter=0.0, rr=None):
        V = self.bm.verts.new
        ring = []
        for k in range(seg):
            a = 2 * math.pi * k / seg
            rk = r * (1 + (rr.uniform(-jitter, jitter) if rr is not None else 0))
            ring.append(V((cx + rk * math.cos(a), cy + rk * math.sin(a), z0)))
        apex = V((cx, cy, z1))
        for k in range(seg):
            self.bm.faces.new([ring[k], ring[(k + 1) % seg], apex]).material_index = self.mi[m]
        self.bm.faces.new(list(reversed(ring))).material_index = self.mi[m]

    def cyl(self, cx, cy, z0, z1, r, seg, m):
        V = self.bm.verts.new
        b = [V((cx + r * math.cos(2 * math.pi * k / seg), cy + r * math.sin(2 * math.pi * k / seg), z0)) for k in range(seg)]
        t = [V((cx + r * math.cos(2 * math.pi * k / seg), cy + r * math.sin(2 * math.pi * k / seg), z1)) for k in range(seg)]
        for k in range(seg):
            self.bm.faces.new([b[k], b[(k + 1) % seg], t[(k + 1) % seg], t[k]]).material_index = self.mi[m]
        self.bm.faces.new(t).material_index = self.mi[m]

    def blob(self, cx, cy, cz, r, m, rr, sx=1.0, sz=1.0):
        res = bmesh.ops.create_icosphere(self.bm, subdivisions=1, radius=r,
                                         matrix=Matrix.Translation((cx, cy, cz)))
        for v in res['verts']:
            d = v.co - Matrix.Translation((cx, cy, cz)).to_translation()
            d.x *= sx * (1 + rr.uniform(-0.12, 0.12))
            d.y *= sx * (1 + rr.uniform(-0.12, 0.12))
            d.z *= sz * (1 + rr.uniform(-0.12, 0.12))
            v.co = Matrix.Translation((cx, cy, cz)).to_translation() + d
        faces = {f for v in res['verts'] for f in v.link_faces}
        for f in faces:
            f.material_index = self.mi[m]

    def finish_keep_smooth(self):
        smooth = {f.index for f in self.bm.faces if f.smooth}
        ob_ = self.finish()
        for p_ in ob_.data.polygons:
            p_.use_smooth = p_.index in smooth
        return ob_

    def finish(self):
        me_ = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(me_)
        self.bm.free()
        for m in self.mats:
            me_.materials.append(MATS[m])
        for p in me_.polygons:
            p.use_smooth = False
        ob_ = bpy.data.objects.new(self.name, me_)
        C_PROTO.objects.link(ob_)
        return ob_


PROTOS = {}
pr = np.random.default_rng(7)

DL = {}
exec(open(os.path.join(PROJECT, 'tools', 'blender', 'device_layout.py')).read(), DL)
DEV_MATS = ['Faceplate', 'Serwer', 'Szafa', 'Metal_Pipe', 'LED_Green', 'LED_Amber', 'Zacisk_Plus', 'Szafa_Zewn', 'Krzeslo', 'CEE_Blue']


def build_device(b, did, cx, fy, z0, depth=0.34):
    """urządzenie 19\" z panelem czołowym (tekstura) – front w płaszczyźnie y = fy, zwrócony w -Y.
    Zwraca porty: [(id, nazwa, typ, (x, y, z))] w układzie budowniczego."""
    d = DL['DEVICES'][did]
    W = DL['PANEL_W'] / 1000.0
    Hm = d['units'] * DL['U_MM'] / 1000.0
    x0 = cx - W / 2
    lum = 0.299 * d['face'][0] + 0.587 * d['face'][1] + 0.114 * d['face'][2]
    body = 'Szafa_Zewn' if lum > 120 else 'Serwer'
    b.box(cx - 0.215, fy + 0.002, z0 + 0.002, cx + 0.215, fy + depth, z0 + Hm - 0.002, body)
    # grubość płyty czołowej + panel z teksturą
    b.box(x0, fy - 0.0005, z0 + 0.0005, x0 + W, fy + 0.002, z0 + Hm - 0.0005, body)
    u0, v0, u1, v1 = DL['uv_rect'](did)
    fz = fy - 0.0012
    b.quad_uv([(x0, fz, z0), (x0 + W, fz, z0), (x0 + W, fz, z0 + Hm), (x0, fz, z0 + Hm)],
              [(u0, 1 - v1), (u1, 1 - v1), (u1, 1 - v0), (u0, 1 - v0)], 'Faceplate')
    # uchwyty frontowe dla 2U i więcej
    if d['units'] >= 2:
        for hx in (x0 + 0.026, x0 + W - 0.026):
            b.limb((hx, fz, z0 + 0.012), (hx, fz - 0.03, z0 + 0.016), 0.004, 0.004, 6, 'Metal_Pipe', 1.0)
            b.limb((hx, fz - 0.03, z0 + 0.016), (hx, fz - 0.03, z0 + Hm - 0.016), 0.004, 0.004, 6, 'Metal_Pipe', 1.0)
            b.limb((hx, fz - 0.03, z0 + Hm - 0.016), (hx, fz, z0 + Hm - 0.012), 0.004, 0.004, 6, 'Metal_Pipe', 1.0)
    ports = []
    for pid, pname, kind, px_mm, py_mm in d['ports']:
        px_ = x0 + px_mm / 1000.0
        pz_ = z0 + py_mm / 1000.0
        if kind == 'rj45':
            w_, h_ = DL['RJ45'][0] / 1000.0, DL['RJ45'][1] / 1000.0
            # metalowa osłona gniazda wystająca 2 mm, z ciemnym wnętrzem
            for (a0, a1, c0, c1) in ((-w_ / 2 - 0.0008, -w_ / 2, -h_ / 2, h_ / 2), (w_ / 2, w_ / 2 + 0.0008, -h_ / 2, h_ / 2),
                                     (-w_ / 2, w_ / 2, h_ / 2, h_ / 2 + 0.0008), (-w_ / 2, w_ / 2, -h_ / 2 - 0.0008, -h_ / 2)):
                b.box(px_ + a0, fz - 0.0025, pz_ + c0, px_ + a1, fz, pz_ + c1, 'Metal_Pipe')
            b.box(px_ - w_ / 2, fz + 0.001, pz_ - h_ / 2, px_ + w_ / 2, fz + 0.012, pz_ + h_ / 2, 'Szafa')
        elif kind == 'ac':
            # gniazdo siłowe CEE 230 V: niebieski korpus z klapką
            b.limb((px_, fz, pz_), (px_, fz - 0.025, pz_), 0.013, 0.012, 14, 'CEE_Blue', 1.0, caps=True)
            b.box(px_ - 0.012, fz - 0.03, pz_ + 0.012, px_ + 0.012, fz - 0.026, pz_ + 0.016, 'CEE_Blue')
            ports.append((pid, pname, kind, (px_, fz - 0.03, pz_)))
            continue
        elif kind == 'sfp':
            # klatka SFP z wkładką optyczną (dwa otwory LC)
            w_, h_ = DL['SFP'][0] / 1000.0, DL['SFP'][1] / 1000.0
            for (a0, a1, c0, c1) in ((-w_ / 2 - 0.0008, -w_ / 2, -h_ / 2, h_ / 2), (w_ / 2, w_ / 2 + 0.0008, -h_ / 2, h_ / 2),
                                     (-w_ / 2, w_ / 2, h_ / 2, h_ / 2 + 0.0008), (-w_ / 2, w_ / 2, -h_ / 2 - 0.0008, -h_ / 2)):
                b.box(px_ + a0, fz - 0.003, pz_ + c0, px_ + a1, fz, pz_ + c1, 'Metal_Pipe')
            b.box(px_ - w_ / 2, fz + 0.001, pz_ - h_ / 2, px_ + w_ / 2, fz + 0.012, pz_ + h_ / 2, 'Szafa')
        else:
            for k, mat_ in enumerate(('Zacisk_Plus', 'Krzeslo')):
                cxk = px_ - 0.004 + k * 0.008
                b.limb((cxk, fz, pz_), (cxk, fz - 0.008, pz_), 0.0028, 0.0026, 8, mat_, 1.0, caps=True)
                b.limb((cxk, fz - 0.008, pz_), (cxk, fz - 0.014, pz_), 0.0016, 0.0016, 6, 'Metal_Pipe', 1.0, caps=True)
        ports.append((pid, pname, kind, (px_, fz - 0.004, pz_)))
    for lx, ly, col, lab in d['leds']:
        if col == 'off':
            continue
        lx_ = x0 + lx / 1000.0
        lz_ = z0 + ly / 1000.0
        b.box(lx_ - 0.0015, fz - 0.0012, lz_ - 0.0015, lx_ + 0.0015, fz, lz_ + 0.0015, 'LED_Green' if col == 'green' else 'LED_Amber')
    if 'portleds' in d.get('extra', []):
        for i in range(8):
            for row in range(2):
                lx_ = x0 + (150 + i * 19 + 5.85) / 1000.0
                lz_ = z0 + (36.0 if row == 0 else 6.0) / 1000.0
                b.box(lx_ - 0.0009, fz - 0.0008, lz_ - 0.0009, lx_ + 0.0009, fz, lz_ + 0.0009, 'LED_Green')
    return ports


# dom parterowy z poddaszem
b = B('house_small', ['Wall_Plaster', 'Roof_Red', 'Window', 'Door', 'Trim', 'Wall_Brick'])
b.box(-4, -4.5, -2.5, 4, 4.5, 3.0, 'Wall_Plaster')
b.gable_x(-4, -4.5, 4, 4.5, 3.0, 6.6, 'Roof_Red', 'Wall_Plaster', over=0.6)
b.windows_y(-4, 4, -4.5, -1, [1.0], 3, 'Window', door=(0.0, 'Door'))
b.windows_y(-4, 4, 4.5, 1, [1.0], 2, 'Window')
b.windows_x(-4.5, 4.5, -4, -1, [1.0, 4.0], 1, 'Window')
b.windows_x(-4.5, 4.5, 4, 1, [1.0, 4.0], 1, 'Window')
b.box(-4.1, -4.6, -0.6, 4.1, 4.6, 0.25, 'Trim')
b.chimney(1.8, 0.9, 4.5, 7.6, 'Wall_Brick')
b.gutter(-4.3, 4.3, -5.0, 2.95)
b.gutter(-4.3, 4.3, 5.0, 2.95)
PROTOS['house_small'] = b.finish()

# dom piętrowy
b = B('house_tall', ['Wall_White', 'Roof_Dark', 'Window', 'Door', 'Trim', 'Wall_Brick'])
b.box(-4.5, -5, -2.5, 4.5, 5, 6.0, 'Wall_White')
b.gable_x(-4.5, -5, 4.5, 5, 6.0, 9.4, 'Roof_Dark', 'Wall_White', over=0.5)
b.windows_y(-4.5, 4.5, -5, -1, [1.0, 4.0], 3, 'Window', door=(-2.2, 'Door'))
b.windows_y(-4.5, 4.5, 5, 1, [1.0, 4.0], 3, 'Window')
b.windows_x(-5, 5, -4.5, -1, [1.0, 4.0], 2, 'Window')
b.windows_x(-5, 5, 4.5, 1, [1.0, 4.0], 2, 'Window')
b.box(-4.6, -5.1, -0.6, 4.6, 5.1, 0.3, 'Trim')
b.chimney(-2.0, -0.9, 7.0, 10.3, 'Wall_Brick')
b.gutter(-4.8, 4.8, -5.45, 5.95)
b.gutter(-4.8, 4.8, 5.45, 5.95)
PROTOS['house_tall'] = b.finish()

# nowoczesny dom (kostka)
b = B('house_modern', ['Wall_Concrete', 'Roof_Flat', 'Window', 'Door', 'Wall_Wood'])
b.box(-5, -5, -2.5, 5, 5, 6.2, 'Wall_Concrete')
b.box(-5.2, -5.2, 6.2, 5.2, 5.2, 6.6, 'Roof_Flat')
b.box(1.5, -5.08, 0.0, 5.0, -5.0, 6.2, 'Wall_Wood')
b.windows_y(-5, 1.5, -5.08, -1, [1.0, 4.0], 2, 'Window', w=1.8, h=1.6, door=(-3.8, 'Door'))
b.windows_y(-5, 5, 5, 1, [0.4], 2, 'Window', w=3.0, h=2.2)
b.windows_x(-5, 5, -5, -1, [1.0, 4.0], 2, 'Window')
b.windows_x(-5, 5, 5, 1, [4.0], 2, 'Window')
PROTOS['house_modern'] = b.finish()

# stodoła
b = B('barn', ['Wall_Wood', 'Roof_Tin', 'Door', 'Trim'])
b.box(-9, -5, -2.0, 9, 5, 4.2, 'Wall_Wood')
b.gable_x(-9, -5, 9, 5, 4.2, 8.6, 'Roof_Tin', 'Wall_Wood', over=0.4)
b.box(-2.0, -5.1, 0.0, 2.0, -5.0, 3.8, 'Door')
b.box(-9.05, -5.05, -0.5, 9.05, 5.05, 0.2, 'Trim')
PROTOS['barn'] = b.finish()

# kamienica
b = B('townhouse', ['Wall_Plaster', 'Roof_Flat', 'Window', 'Door', 'Trim', 'Roof_Brown'])
b.box(-5, -7, -2.5, 5, 7, 11.0, 'Wall_Plaster')
b.box(-5.05, -7.05, 11.0, 5.05, 7.05, 11.6, 'Trim')
b.box(-4.7, -6.7, 11.6, 4.7, 6.7, 11.7, 'Roof_Flat')
b.gable_x(-5, -7, 5, -2.5, 11.6, 13.6, 'Roof_Brown', 'Wall_Plaster', over=0.2)
b.windows_y(-5, 5, -7, -1, [0.6, 4.2, 7.6], 3, 'Window', w=1.3, h=1.8, door=(0.0, 'Door'))
b.windows_y(-5, 5, 7, 1, [0.6, 4.2, 7.6], 3, 'Window', w=1.3, h=1.8)
b.box(-5.05, -7.05, 3.5, 5.05, 7.05, 3.8, 'Trim')
PROTOS['townhouse'] = b.finish()

# blok z wielkiej płyty
b = B('block', ['Wall_Concrete', 'Roof_Flat', 'Window', 'Door', 'Trim'])
b.box(-23, -6, -2.5, 23, 6, 15.2, 'Wall_Concrete')
b.box(-23.1, -6.1, 15.2, 23.1, 6.1, 15.8, 'Trim')
b.box(-22.8, -5.8, 15.8, 22.8, 5.8, 15.9, 'Roof_Flat')
floors = [0.8 + 2.9 * k for k in range(5)]
b.windows_y(-23, 23, -6, -1, floors, 14, 'Window', w=1.6, h=1.45)
b.windows_y(-23, 23, 6, 1, floors, 14, 'Window', w=1.6, h=1.45)
b.windows_x(-6, 6, -23, -1, floors, 2, 'Window', w=1.0)
b.windows_x(-6, 6, 23, 1, floors, 2, 'Window', w=1.0)
for x in (-14.0, 0.0, 14.0):
    b.box(x - 1.0, -6.12, 0.0, x + 1.0, -6.0, 2.3, 'Door')
    b.box(x - 1.6, -7.4, 2.4, x + 1.6, -6.0, 2.65, 'Trim')
for z in floors[1:]:
    for x in np.linspace(-23, 23, 16)[1:-1][1::3]:
        b.box(x - 1.6, -7.2, z - 0.85, x + 1.6, -6.0, z - 0.7, 'Trim')
        b.box(x - 1.6, -7.2, z - 0.7, x + 1.6, -7.1, z + 0.25, 'Wall_Concrete')
        b.box(x - 1.6, -7.2, z - 0.7, x - 1.5, -6.0, z + 0.25, 'Wall_Concrete')
        b.box(x + 1.5, -7.2, z - 0.7, x + 1.6, -6.0, z + 0.25, 'Wall_Concrete')
PROTOS['block'] = b.finish()

# sklep / pawilon
b = B('shop', ['Wall_White', 'Roof_Flat', 'Window', 'Door', 'Shop_Sign', 'Trim'])
b.box(-7, -6, -2.5, 7, 6, 4.4, 'Wall_White')
b.box(-7.1, -6.1, 4.4, 7.1, 6.1, 4.9, 'Trim')
b.box(-6.8, -5.8, 4.9, 6.8, 5.8, 5.0, 'Roof_Flat')
b.box(-6.5, -6.08, 0.3, 3.5, -6.0, 2.9, 'Window')
b.box(4.3, -6.1, 0.0, 6.2, -6.0, 2.5, 'Door')
b.box(-6.0, -6.4, 3.2, 6.0, -6.05, 4.2, 'Shop_Sign')
PROTOS['shop'] = b.finish()

# kościół
b = B('church', ['Church_Wall', 'Church_Roof', 'Window', 'Door', 'Trim', 'Roof_Red'])
b.box(-6, -9, -2.5, 6, 15, 10.0, 'Church_Wall')
# nawa: kalenica wzdłuż Y -> dach budujemy na boku obrócony: użyj gable_x na obróconych osiach
before = set(b.bm.verts)
b.gable_x(-9, -6, 15, 6, 10.0, 16.0, 'Roof_Red', 'Church_Wall', over=0.6)
for v in b.bm.verts:
    if v not in before:
        x, y, z = v.co
        v.co = (-y, x, z)
b.box(-3.5, -15, -2.5, 3.5, -8.0, 24.0, 'Church_Wall')
b.box(-3.6, -15.1, 24.0, 3.6, -7.9, 24.6, 'Trim')
b.cone(0, -11.5, 24.6, 36.0, 3.3, 8, 'Church_Roof')
b.box(-1.3, -15.12, 0.0, 1.3, -15.0, 3.6, 'Door')
b.windows_x(-6, 13, -6, -1, [3.5], 4, 'Window', w=1.4, h=4.0)
b.windows_x(-6, 13, 6, 1, [3.5], 4, 'Window', w=1.4, h=4.0)
b.windows_y(-3.5, 3.5, -15, -1, [12.0, 19.0], 1, 'Window', w=1.2, h=2.2)
PROTOS['church'] = b.finish()

# drzewa: karty z teksturami gałązek (Poly Haven, CC0) + kora
PINE_RECT = (0.655, 0.335, 0.935, 0.525)      # pozioma gałązka sosny (stem po lewej)
PINE_TOP = (0.03, 0.05, 0.215, 0.445)         # pionowa gałązka (wierzchołek)
LEAF_AREA = (0.0, 0.03, 0.45, 0.97)


def build_conifer(name, seed, H):
    r = np.random.default_rng(seed)
    b = B(name, ['Bark_Pine', 'Needles'])
    b.limb((0, 0, -0.6), (0, 0, H * 0.55), 0.30, 0.16, 8, 'Bark_Pine', 2.0)
    b.limb((0, 0, H * 0.55), (0, 0, H), 0.16, 0.03, 6, 'Bark_Pine', 2.0)
    z = 2.3
    while z < H - 1.2:
        t = (z - 2.3) / (H - 3.5)
        L = 0.7 + 3.4 * (1 - t) ** 1.15
        nb = int(r.integers(5, 8))
        a0 = r.uniform(0, 2 * math.pi)
        for k in range(nb):
            a = a0 + 2 * math.pi * k / nb + r.uniform(-0.3, 0.3)
            droop = -(0.15 + 0.35 * (1 - t)) + r.uniform(-0.08, 0.08)
            d = np.array([math.cos(a), math.sin(a), droop]); d /= np.linalg.norm(d)
            side = np.cross(d, [0, 0, 1.0]); side /= np.linalg.norm(side)
            up = np.cross(side, d)
            base = np.array([0.1 * math.cos(a), 0.1 * math.sin(a), z])
            Lk = L * r.uniform(0.85, 1.1)
            w = Lk * 0.68
            b.card(base, d, side, Lk, w, PINE_RECT, 'Needles')
            for tilt in (0.6, -0.6):
                dv = up * math.cos(tilt) + side * math.sin(tilt)
                b.card(base, d, dv, Lk * 0.9, w * 0.8, PINE_RECT, 'Needles')
        z += r.uniform(0.5, 0.75)
    for a in (0.0, math.pi / 2):
        dv = np.array([math.cos(a), math.sin(a), 0.0])
        b.card((0, 0, H - 2.6), (0, 0, 1.0), dv, 2.9, 1.5, PINE_TOP, 'Needles')
    return b.finish()


def build_broadleaf(name, seed, H):
    r = np.random.default_rng(seed)
    b = B(name, ['Bark_Broad', 'Leaves_Broad'])
    trunk_top = H * 0.42
    b.limb((0, 0, -0.6), (0, 0, trunk_top), 0.36, 0.26, 8, 'Bark_Broad', 2.0)
    crown_c = np.array([0, 0, H * 0.66])
    R = np.array([H * 0.36, H * 0.36, H * 0.30])
    for k in range(5):
        a = 2 * math.pi * k / 5 + r.uniform(-0.3, 0.3)
        tip = crown_c + np.array([math.cos(a) * R[0] * 0.65, math.sin(a) * R[1] * 0.65, r.uniform(-0.5, 2.0)])
        b.limb((0, 0, trunk_top - 0.3), tip, 0.2, 0.05, 6, 'Bark_Broad', 1.5)
    b.limb((0, 0, trunk_top - 0.2), crown_c + [0, 0, R[2] * 0.8], 0.2, 0.05, 6, 'Bark_Broad', 1.5)
    n_cards = 110
    for k in range(n_cards):
        d = r.normal(size=3); d /= np.linalg.norm(d)
        d[2] = abs(d[2]) * 0.8 + d[2] * 0.2 if r.random() < 0.7 else d[2]
        d /= np.linalg.norm(d)
        depth = r.uniform(0.55, 1.0) if k > 20 else r.uniform(0.2, 0.55)
        c = crown_c + d * R * depth
        nrm = d + r.normal(size=3) * 0.5; nrm /= np.linalg.norm(nrm)
        du = np.cross(nrm, [0, 0, 1.0])
        if np.linalg.norm(du) < 1e-3:
            du = np.array([1.0, 0, 0])
        du /= np.linalg.norm(du)
        rot = r.uniform(0, 2 * math.pi)
        dv = np.cross(nrm, du)
        du, dv = du * math.cos(rot) + dv * math.sin(rot), -du * math.sin(rot) + dv * math.cos(rot)
        size = r.uniform(1.9, 2.8) * H / 11
        rw = r.uniform(0.15, 0.22)
        u0 = r.uniform(LEAF_AREA[0], LEAF_AREA[2] - rw)
        v0 = r.uniform(LEAF_AREA[1], LEAF_AREA[3] - rw)
        b.card(c, du, dv, size, size, (u0, v0, u0 + rw, v0 + rw), 'Leaves_Broad', centered=True)
    return b.finish()


PROTOS['tree_conifer'] = build_conifer('tree_conifer', 11, 17.0)
PROTOS['tree_deciduous'] = build_broadleaf('tree_deciduous', 12, 12.0)

# --- blaszak: garaż z blachy falistej (front = -Y), 3.2 x 5.6 m
b = B('base_garage', ['Blacha_Garaz', 'Brama', 'Beton', 'Metal_Pipe', 'Antena', 'Kabel'])
GW, GD, GH, GR = 3.2, 5.6, 2.15, 2.75
b.box(-GW / 2 - 0.25, -GD / 2 - 0.4, -0.6, GW / 2 + 0.25, GD / 2 + 0.25, 0.12, 'Beton')
x0, x1, y0, y1 = -GW / 2, GW / 2, -GD / 2, GD / 2
b.corrugated_wall((x0, y0), (x0, y1), 0.12, GH, 'Blacha_Garaz', outward=(-1, 0, 0))
b.corrugated_wall((x1, y1), (x1, y0), 0.12, GH, 'Blacha_Garaz', outward=(1, 0, 0))
b.corrugated_wall((x1, y1), (x0, y1), 0.12, GH, 'Blacha_Garaz', outward=(0, 1, 0))
# wnętrze: cienkie ściany od środka (garaż jest pusty, można wejść)
b.box(x0 + 0.01, y0 + 0.02, 0.12, x0 + 0.04, y1 - 0.02, GH, 'Blacha_Garaz')
b.box(x1 - 0.04, y0 + 0.02, 0.12, x1 - 0.01, y1 - 0.02, GH, 'Blacha_Garaz')
b.box(x0 + 0.02, y1 - 0.04, 0.12, x1 - 0.02, y1 - 0.01, GH, 'Blacha_Garaz')
# front: pas nad bramą i boki
b.box(x0, y0 - 0.03, GH - 0.35, x1, y0, GH, 'Blacha_Garaz')
b.box(x0, y0 - 0.03, 0.12, x0 + 0.18, y0, GH, 'Blacha_Garaz')
b.box(x1 - 0.18, y0 - 0.03, 0.12, x1, y0, GH, 'Blacha_Garaz')
# brama jest osobnym, ruchomym prototypem (base_garage_door)
# dach dwuspadowy z blachy, kalenica wzdłuż Y
before = set(b.bm.verts)
b.gable_x(y0 - 0.15, x0, y1 + 0.15, x1, GH, GR, 'Blacha_Garaz', 'Blacha_Garaz', over=0.18)
for v in b.bm.verts:
    if v not in before:
        x, y, z = v.co
        v.co = (-y, x, z)
PROTOS['base_garage'] = b.finish()

# --- brama uchylna: początek układu = zawias u góry otworu, skrzydło wisi w dół (-Z), przód = -Y
b = B('base_garage_door', ['Brama', 'Metal_Pipe'])
DW, DH = GW - 0.36, (GH - 0.35) - 0.14
b.box(-DW / 2, -0.03, -DH, DW / 2, 0.0, 0.0, 'Brama')
for zz in np.arange(-DH + 0.16, -0.08, 0.22):
    b.box(-DW / 2 + 0.07, -0.05, zz, DW / 2 - 0.07, -0.03, zz + 0.06, 'Brama')
b.box(-0.25, -0.08, -DH + 0.81, 0.25, -0.03, -DH + 0.88, 'Metal_Pipe')   # klamka
PROTOS['base_garage_door'] = b.finish()

# --- wnętrze garażu (ten sam układ co garaż): biuro operatora z 2000 roku
b = B('base_garage_interior', ['Biurko', 'Krzeslo', 'Plastik_Bez', 'Ekran', 'Szafa', 'Serwer', 'LED_Green',
                              'LED_Amber', 'Logo_Dostawca', 'Swietlowka', 'Karton', 'Kabel', 'Metal_Pipe',
                              'Faceplate', 'Zacisk_Plus', 'Szafa_Zewn', 'CEE_Blue', 'Bialy_Plastik'])
F0 = 0.12   # poziom podłogi
# biurko pod tylną ścianą
b.box(-1.5, 2.05, F0 + 0.70, 0.25, 2.75, F0 + 0.74, 'Biurko')
for lx_ in (-1.45, 0.2):
    b.box(lx_ - 0.03, 2.08, F0, lx_ + 0.03, 2.72, F0 + 0.70, 'Biurko')
b.box(-1.45, 2.68, F0 + 0.2, 0.2, 2.71, F0 + 0.70, 'Biurko')          # tylny panel
# monitor CRT (beżowy) z ekranem
b.box(-0.88, 2.18, F0 + 0.74, -0.32, 2.62, F0 + 0.80, 'Plastik_Bez')   # podstawka
b.box(-0.86, 2.12, F0 + 0.80, -0.34, 2.50, F0 + 1.24, 'Plastik_Bez')   # obudowa przód
b.box(-0.78, 2.50, F0 + 0.86, -0.42, 2.68, F0 + 1.16, 'Plastik_Bez')   # kineskop z tyłu
b.box(-0.80, 2.10, F0 + 0.86, -0.40, 2.12, F0 + 1.18, 'Ekran')
# klawiatura, mysz
b.box(-0.88, 1.96, F0 + 0.74, -0.36, 2.13, F0 + 0.765, 'Plastik_Bez')
b.box(-0.27, 2.0, F0 + 0.74, -0.21, 2.09, F0 + 0.77, 'Plastik_Bez')
# jednostka centralna (minitower) pod biurkiem + dioda zasilania
b.box(-0.08, 2.15, F0, 0.12, 2.62, F0 + 0.44, 'Plastik_Bez')
b.box(-0.06, 2.145, F0 + 0.34, 0.10, 2.15, F0 + 0.36, 'Krzeslo')      # napęd dyskietek
b.box(0.05, 2.143, F0 + 0.39, 0.08, 2.15, F0 + 0.41, 'LED_Green')
# modem/router na biurku z diodami
b.box(-0.2, 2.35, F0 + 0.74, 0.12, 2.55, F0 + 0.79, 'Serwer')
for k in range(5):
    b.box(-0.17 + k * 0.05, 2.345, F0 + 0.76, -0.15 + k * 0.05, 2.35, F0 + 0.775, 'LED_Green' if k % 2 == 0 else 'LED_Amber')
# krzesło
b.box(-0.85, 1.25, F0 + 0.42, -0.35, 1.75, F0 + 0.48, 'Krzeslo')
b.box(-0.85, 1.70, F0 + 0.48, -0.35, 1.76, F0 + 0.95, 'Krzeslo')
b.limb((-0.6, 1.5, F0 + 0.05), (-0.6, 1.5, F0 + 0.42), 0.03, 0.03, 6, 'Metal_Pipe', 1.0)
for a in range(5):
    ang = a * 2 * math.pi / 5
    b.limb((-0.6, 1.5, F0 + 0.05), (-0.6 + 0.28 * math.cos(ang), 1.5 + 0.28 * math.sin(ang), F0 + 0.03), 0.015, 0.015, 4, 'Metal_Pipe', 1.0)
# szafa serwerowa dostawcy (front = -Y) z serwerami i diodami
RX0, RX1, RY0, RY1, RZ1 = 0.78, 1.42, 1.75, 2.72, F0 + 1.95
for (px_, py_) in ((RX0, RY0), (RX1, RY0), (RX0, RY1), (RX1, RY1)):
    b.box(px_ - 0.025, py_ - 0.025, F0, px_ + 0.025, py_ + 0.025, RZ1, 'Szafa')
b.box(RX0 - 0.03, RY0 - 0.03, RZ1, RX1 + 0.03, RY1 + 0.03, RZ1 + 0.05, 'Szafa')
b.box(RX0 - 0.03, RY0 - 0.03, F0, RX1 + 0.03, RY1 + 0.03, F0 + 0.08, 'Szafa')
b.box(RX0, RY1 - 0.02, F0, RX1, RY1, RZ1, 'Szafa')               # tylna ścianka
b.box(RX0 - 0.03, RY0, F0, RX0 - 0.01, RY1, RZ1, 'Szafa')         # boki
b.box(RX1 + 0.01, RY0, F0, RX1 + 0.03, RY1, RZ1, 'Szafa')
b.box(RX0 + 0.02, RY0 - 0.035, RZ1 - 0.13, RX1 - 0.02, RY0 - 0.025, RZ1 - 0.04, 'Logo_Dostawca')   # tablica dostawcy
# --- sprzęt z 2000 roku według device_layout.py (od dołu), porty eksportowane do gry
RCX = (RX0 + RX1) / 2
for sxr in (RCX - 0.2335, RCX + 0.2335):                       # szyny 19" z otworami
    b.box(sxr - 0.008, RY0 + 0.012, F0 + 0.1, sxr + 0.008, RY0 + 0.03, RZ1 - 0.05, 'Metal_Pipe')
rack_export = []
z_ = F0 + 0.16
for dev_id in DL['GARAGE_RACK']:
    d_ = DL['DEVICES'][dev_id]
    h_ = d_['units'] * DL['U_MM'] / 1000.0
    plist = build_device(b, dev_id, RCX, RY0 + 0.012, z_, depth=min(0.34, RY1 - RY0 - 0.1))
    pexp = []
    for pid, pname, kind, (px_, py_, pz_) in plist:
        wx_, wy_ = gar_local(px_, py_)
        pexp.append(dict(id=pid, name=pname, type=kind, pos=[float(wx_), float(wy_), float(BASE['h'] - 0.02 + pz_)]))
    rack_export.append(dict(id=dev_id, name=d_['name'], units=d_['units'], ports=pexp))
    z_ += h_ + 0.008
# wolne miejsca 1U na dodatkowe przełączniki (montowane w grze)
GARAGE_SLOTS = []
for k in range(3):
    zz_ = z_ + 0.02 + k * (DL['U_MM'] / 1000.0 + 0.008)
    gx2, gy2 = gar_local(RCX, RY0 + 0.012)
    GARAGE_SLOTS.append(dict(id='gslot%d' % (k + 1), accepts='switch', units=1, origin=[float(gx2), float(gy2), float(BASE['h'] - 0.02 + zz_)], garage=True))
    b.box(RCX - 0.2415, RY0 + 0.013, zz_ + 0.001, RCX - 0.226, RY0 + 0.016, zz_ + 0.043, 'Metal_Pipe')   # zaślepki szyn
    b.box(RCX + 0.226, RY0 + 0.013, zz_ + 0.001, RCX + 0.2415, RY0 + 0.016, zz_ + 0.043, 'Metal_Pipe')

# rozdzielnica 230 V na prawej ścianie (front = -X, do wnętrza garażu)
PX0, PY0, PZ0 = GW / 2 - 0.05, 0.25, F0 + 1.25
b.box(PX0 - 0.11, PY0 - 0.22, PZ0, PX0, PY0 + 0.22, PZ0 + 0.46, 'Szafa_Zewn')          # obudowa
b.box(PX0 - 0.112, PY0 - 0.19, PZ0 + 0.17, PX0 - 0.11, PY0 + 0.19, PZ0 + 0.21, 'Metal_Pipe')  # szyna DIN
for k in range(7):                                                                      # wyłączniki nadprądowe
    yy = PY0 - 0.16 + k * 0.0365
    b.box(PX0 - 0.15, yy, PZ0 + 0.13, PX0 - 0.11, yy + 0.0175, PZ0 + 0.25, 'Bialy_Plastik')
    b.box(PX0 - 0.162, yy + 0.004, PZ0 + 0.19, PX0 - 0.15, yy + 0.0135, PZ0 + 0.215, 'Krzeslo')
b.box(PX0 - 0.15, PY0 + 0.1, PZ0 + 0.13, PX0 - 0.11, PY0 + 0.19, PZ0 + 0.25, 'Bialy_Plastik')   # różnicówka
b.box(PX0 - 0.113, PY0 - 0.2, PZ0 + 0.32, PX0 - 0.11, PY0 + 0.2, PZ0 + 0.36, 'Logo_Dostawca')   # opis obwodów
# gniazdo siłowe CEE pod rozdzielnicą (port gry)
CEE_Y, CEE_Z = PY0, PZ0 - 0.16
b.box(PX0 - 0.09, CEE_Y - 0.06, CEE_Z - 0.06, PX0, CEE_Y + 0.06, CEE_Z + 0.06, 'CEE_Blue')
b.limb((PX0 - 0.09, CEE_Y, CEE_Z), (PX0 - 0.115, CEE_Y, CEE_Z), 0.03, 0.028, 14, 'CEE_Blue', 1.0, caps=True)
b.limb((PX0 - 0.05, CEE_Y, PZ0), (PX0 - 0.05, CEE_Y, CEE_Z + 0.06), 0.008, 0.008, 6, 'Kabel', 1.0)
cx_, cy_ = gar_local(PX0 - 0.12, CEE_Y)
c_, s_ = math.cos(BASE['rot']), math.sin(BASE['rot'])
_acp = [dict(id='ac1', name='Gniazdo siłowe 230 V', type='ac', pos=[float(cx_), float(cy_), float(BASE['h'] - 0.02 + CEE_Z)],
             dir=[float(-c_), float(-s_), 0.0])]
for k_, dy_ in ((2, -0.16), (3, 0.16)):   # gniazda dla drugiego i trzeciego prostownika
    b.box(PX0 - 0.09, CEE_Y + dy_ - 0.06, CEE_Z - 0.06, PX0, CEE_Y + dy_ + 0.06, CEE_Z + 0.06, 'CEE_Blue')
    b.limb((PX0 - 0.09, CEE_Y + dy_, CEE_Z), (PX0 - 0.115, CEE_Y + dy_, CEE_Z), 0.03, 0.028, 14, 'CEE_Blue', 1.0, caps=True)
    gx_, gy_ = gar_local(PX0 - 0.12, CEE_Y + dy_)
    _acp.append(dict(id='ac%d' % k_, name='Gniazdo siłowe 230 V (%d)' % k_, type='ac', pos=[float(gx_), float(gy_), float(BASE['h'] - 0.02 + CEE_Z)],
                     dir=[float(-c_), float(-s_), 0.0]))
rack_export.append(dict(id='panel', name='Rozdzielnica 230 V', units=0, ports=_acp))
BASE['rack_devices'] = rack_export
# kable z szafy do ściany i w górę (do wieży)
b.limb((RX1 - 0.1, RY1 - 0.1, RZ1 + 0.05), (RX1 - 0.1, RY1 - 0.1, GH - 0.02), 0.02, 0.02, 6, 'Kabel', 1.0)
b.limb((RX0 + 0.1, RY0 + 0.3, F0 + 0.08), (0.12, 2.4, F0 + 0.05), 0.008, 0.008, 4, 'Kabel', 1.0)
# świetlówka pod sufitem
b.box(-0.62, 0.25, GH - 0.14, 0.62, 0.35, GH - 0.10, 'Metal_Pipe')
b.box(-0.58, 0.27, GH - 0.17, 0.58, 0.33, GH - 0.14, 'Swietlowka')
# kartony i półka na lewej ścianie
b.box(-1.55, -0.6, F0, -1.1, -0.15, F0 + 0.38, 'Karton')
b.box(-1.52, -0.55, F0 + 0.38, -1.15, -0.2, F0 + 0.66, 'Karton')
b.box(-1.56, -2.2, F0 + 1.2, -1.28, -0.9, F0 + 1.23, 'Biurko')
b.box(-1.53, -2.1, F0 + 1.23, -1.32, -1.75, F0 + 1.45, 'Karton')
b.box(-1.53, -1.6, F0 + 1.23, -1.33, -1.3, F0 + 1.38, 'Karton')
PROTOS['base_garage_interior'] = b.finish()

# --- drzwi szafy: początek = zawias (lewa przednia krawędź), skrzydło wzdłuż +X, front = -Y
b = B('rack_door', ['Szafa', 'Metal_Pipe'])
DWr, DZ0, DZ1 = (RX1 + 0.03) - (RX0 - 0.03), F0 + 0.08, RZ1
b.box(0.0, -0.02, DZ0, 0.035, 0.0, DZ1, 'Szafa')
b.box(DWr - 0.035, -0.02, DZ0, DWr, 0.0, DZ1, 'Szafa')
b.box(0.0, -0.02, DZ0, DWr, 0.0, DZ0 + 0.04, 'Szafa')
b.box(0.0, -0.02, DZ1 - 0.04, DWr, 0.0, DZ1, 'Szafa')
for xx in np.arange(0.06, DWr - 0.05, 0.03):          # perforacja (pionowe pręty)
    b.box(xx - 0.004, -0.014, DZ0 + 0.04, xx + 0.004, -0.006, DZ1 - 0.04, 'Szafa')
for zz in np.arange(DZ0 + 0.1, DZ1 - 0.06, 0.12):
    b.box(0.035, -0.014, zz - 0.004, DWr - 0.035, -0.006, zz + 0.004, 'Szafa')
b.box(DWr - 0.07, -0.05, 1.0, DWr - 0.05, -0.02, 1.18, 'Metal_Pipe')   # klamka
PROTOS['rack_door'] = b.finish()
import json as _json
bpy.data.objects['Base']['rack_devices'] = _json.dumps(BASE['rack_devices'], ensure_ascii=False)

# --- łopata: początek = czubek ostrza, trzonek wzdłuż +Z
b = B('tool_shovel', ['Stal_Lopata', 'Trzonek'])
# ostrze (lekko wygięte) i tulejka
for k in range(4):
    z0_, z1_ = k * 0.07, (k + 1) * 0.07
    w0 = 0.09 + 0.035 * min(k, 2) / 2
    w1 = 0.09 + 0.035 * min(k + 1, 2) / 2
    curve0, curve1 = 0.012 * (k / 3), 0.012 * ((k + 1) / 3)
    b.quad_uv([(-w0, curve0, z0_), (w0, curve0, z0_), (w1, curve1, z1_), (-w1, curve1, z1_)], [(0, 0), (1, 0), (1, 1), (0, 1)], 'Stal_Lopata')
b.limb((0, 0.02, 0.26), (0, 0.02, 0.38), 0.03, 0.022, 8, 'Stal_Lopata', 1.0)
b.limb((0, 0.02, 0.38), (0, 0.02, 1.05), 0.019, 0.017, 8, 'Trzonek', 1.0)
b.limb((-0.07, 0.02, 1.12), (0.07, 0.02, 1.12), 0.016, 0.016, 6, 'Trzonek', 1.0)
b.limb((-0.07, 0.02, 1.12), (0, 0.02, 1.04), 0.012, 0.012, 6, 'Trzonek', 1.0)
b.limb((0.07, 0.02, 1.12), (0, 0.02, 1.04), 0.012, 0.012, 6, 'Trzonek', 1.0)
PROTOS['tool_shovel'] = b.finish()

# --- plac bazy: ogrodzenie z siatki (słupki + druty), brama, kontener, bębny kablowe, palety
b = B('base_yard', ['Metal_Pipe', 'Kontener', 'Wood_Drum', 'Beton', 'Kabel', 'Beczka', 'Fence_Wood'])
hw_, hd_ = YW / 2, YD / 2
def fence_line(pa, pb, gate=None):
    pa, pb = np.asarray(pa, float), np.asarray(pb, float)
    L = np.linalg.norm(pb - pa)
    d = (pb - pa) / L
    n = max(1, int(L / 2.6))
    for k in range(n + 1):
        t = k * L / n
        if gate and gate[0] < t < gate[1]:
            continue
        q = pa + d * t
        b.limb((q[0], q[1], -0.4), (q[0], q[1], 1.85), 0.035, 0.035, 6, 'Metal_Pipe')
    segs = [(0, L)] if not gate else [(0, gate[0]), (gate[1], L)]
    for s0, s1 in segs:
        a0, a1 = pa + d * s0, pa + d * s1
        for zz in (0.25, 0.75, 1.25, 1.75):
            b.limb((a0[0], a0[1], zz), (a1[0], a1[1], zz), 0.012, 0.012, 4, 'Metal_Pipe')
fence_line((-hw_, -hd_), (hw_, -hd_), gate=(hw_ - 3.0, hw_ + 3.0))
fence_line((hw_, -hd_), (hw_, hd_))
fence_line((hw_, hd_), (-hw_, hd_))
fence_line((-hw_, hd_), (-hw_, -hd_))
# kontener 20 stóp
cx0, cy0 = hw_ - 4.5, hd_ - 2.2
b.box(cx0 - 3.03, cy0 - 1.22, 0.0, cx0 + 3.03, cy0 + 1.22, 2.59, 'Kontener')
for xx in np.arange(cx0 - 2.9, cx0 + 2.95, 0.3):
    b.box(xx - 0.05, cy0 - 1.27, 0.15, xx + 0.05, cy0 - 1.22, 2.45, 'Kontener')
    b.box(xx - 0.05, cy0 + 1.22, 0.15, xx + 0.05, cy0 + 1.27, 2.45, 'Kontener')
# bębny kablowe
for (dx_, dy_, r_) in ((2.0, 3.0, 0.75), (3.9, 2.6, 0.6), (2.8, 5.0, 0.9)):
    b.limb((dx_ - 0.45, dy_, r_), (dx_ - 0.37, dy_, r_), r_, r_, 16, 'Wood_Drum', 1.0, caps=True)
    b.limb((dx_ + 0.37, dy_, r_), (dx_ + 0.45, dy_, r_), r_, r_, 16, 'Wood_Drum', 1.0, caps=True)
    b.limb((dx_ - 0.38, dy_, r_), (dx_ + 0.38, dy_, r_), r_ * 0.62, r_ * 0.62, 14, 'Kabel', 1.0, caps=True)
# palety z workami / blokami
for (dx_, dy_) in ((-hw_ + 10.5, hd_ - 2.0), (-hw_ + 12.0, hd_ - 2.0)):
    b.box(dx_ - 0.6, dy_ - 0.4, 0.0, dx_ + 0.6, dy_ + 0.4, 0.14, 'Fence_Wood')
    b.box(dx_ - 0.55, dy_ - 0.35, 0.14, dx_ + 0.55, dy_ + 0.35, 0.75, 'Beton')
# beczki
for (dx_, dy_) in ((-hw_ + 9.0, hd_ - 4.2), (-hw_ + 9.7, hd_ - 4.5)):
    b.limb((dx_, dy_, 0.0), (dx_, dy_, 0.88), 0.29, 0.29, 14, 'Beczka', 1.0, caps=True)
PROTOS['base_yard'] = b.finish()

# --- słup energetyczny (drewniany, poprzeczka wzdłuż lokalnej X)
b = B('power_pole', ['Pole_Wood', 'Metal_Pipe', 'Insulator'])
b.limb((0, 0, -1.0), (0, 0, 9.0), 0.15, 0.11, 8, 'Pole_Wood', 2.0)
b.box(-1.05, -0.06, 8.45, 1.05, 0.06, 8.6, 'Metal_Pipe')
for ox in (-0.85, 0.0, 0.85):
    zb = 8.6 if ox != 0.0 else 9.0
    b.limb((ox, 0, zb - (0.4 if ox == 0 else 0)), (ox, 0, 8.75 + (0.25 if ox == 0 else 0.0)), 0.05, 0.035, 6, 'Insulator')
PROTOS['power_pole'] = b.finish()

# --- płot drewniany 12 m (sztachety)
b = B('fence_wood', ['Fence_Wood'])
for xx in np.arange(-6.0, 6.01, 2.4):
    b.box(xx - 0.05, -0.05, -0.3, xx + 0.05, 0.05, 1.25, 'Fence_Wood')
b.box(-6.0, -0.02, 0.35, 6.0, 0.04, 0.45, 'Fence_Wood')
b.box(-6.0, -0.02, 0.95, 6.0, 0.04, 1.05, 'Fence_Wood')
for xx in np.arange(-5.9, 5.95, 0.16):
    b.box(xx - 0.045, -0.06, 0.15, xx + 0.045, -0.03, 1.15 + 0.05 * math.sin(xx * 3), 'Fence_Wood')
PROTOS['fence_wood'] = b.finish()

# --- wieża kratowa (trójnożna, stalowa, ocynkowana) budowana z części:
#     fundamenty, nogi, kratownica (poziomice + krzyżulce), drabina z korytem kablowym, podest szczytowy
TW_H = 36.0
TW_R0, TW_R1 = 2.45, 0.78                     # promień okręgu opisanego na trójkącie: dół / góra
TW_LEVELS = [0.0, 4.6, 8.8, 12.5, 15.8, 18.8, 21.6, 24.2, 26.6, 28.9, 31.0, 32.9, 34.5, 36.0]
TW_ANG = [math.radians(a) for a in (90, 210, 330)]


def tw_leg(i, z):
    r = TW_R0 + (TW_R1 - TW_R0) * (z / TW_H)
    return np.array([r * math.cos(TW_ANG[i]), r * math.sin(TW_ANG[i]), z])


b = B('wieza_fundamenty', ['Beton', 'Stal_Ocynk'])
for i in range(3):
    c = tw_leg(i, 0.0)
    b.box(c[0] - 0.65, c[1] - 0.65, -0.8, c[0] + 0.65, c[1] + 0.65, 0.35, 'Beton')
    b.box(c[0] - 0.22, c[1] - 0.22, 0.35, c[0] + 0.22, c[1] + 0.22, 0.42, 'Stal_Ocynk')   # stopa
PROTOS['wieza_fundamenty'] = b.finish()

b = B('wieza_nogi', ['Stal_Ocynk'])
for i in range(3):
    for k in range(len(TW_LEVELS) - 1):
        z0, z1 = TW_LEVELS[k], TW_LEVELS[k + 1]
        r0 = 0.085 + (0.055 - 0.085) * z0 / TW_H
        r1 = 0.085 + (0.055 - 0.085) * z1 / TW_H
        b.limb(tw_leg(i, max(z0, 0.4)), tw_leg(i, z1), r0, r1, 8, 'Stal_Ocynk', 1.0)
        # kołnierz łączący segmenty
        if k > 0:
            c = tw_leg(i, z0)
            b.limb(c - [0, 0, 0.06], c + [0, 0, 0.06], r0 + 0.03, r0 + 0.03, 8, 'Stal_Ocynk', 1.0)
PROTOS['wieza_nogi'] = b.finish()

b = B('wieza_kratownica', ['Stal_Ocynk'])
for k in range(len(TW_LEVELS) - 1):
    z0, z1 = TW_LEVELS[k], TW_LEVELS[k + 1]
    for i in range(3):
        j = (i + 1) % 3
        a0, a1 = tw_leg(i, max(z0, 0.6)), tw_leg(i, z1)
        c0, c1 = tw_leg(j, max(z0, 0.6)), tw_leg(j, z1)
        # poziomica u góry sekcji
        b.limb(a1, c1, 0.034, 0.034, 4, 'Stal_Ocynk', 1.0)
        # krzyżulce (X)
        b.limb(a0, c1, 0.028, 0.028, 4, 'Stal_Ocynk', 1.0)
        b.limb(c0, a1, 0.028, 0.028, 4, 'Stal_Ocynk', 1.0)
    # przepona pozioma co drugą sekcję (sztywność)
    if k % 2 == 1:
        ctr = np.array([0, 0, z1])
        for i in range(3):
            m = (tw_leg(i, z1) + tw_leg((i + 1) % 3, z1)) / 2
            b.limb(m, tw_leg((i + 2) % 3, z1), 0.022, 0.022, 4, 'Stal_Ocynk', 1.0)
PROTOS['wieza_kratownica'] = b.finish()

b = B('wieza_drabina', ['Stal_Ocynk', 'Krata', 'Kabel'])
# drabina wewnątrz, przy nodze 0, z przesunięciem do środka
def ladder_pt(z, side, inward):
    c = tw_leg(0, z)
    d_in = -c[:2] / max(np.linalg.norm(c[:2]), 1e-6)
    perp = np.array([-d_in[1], d_in[0]])
    q = c[:2] + d_in * inward + perp * side
    return np.array([q[0], q[1], z])
for side in (-0.22, 0.22):
    b.limb(ladder_pt(0.5, side, 0.45), ladder_pt(TW_H, side, 0.45), 0.02, 0.02, 4, 'Stal_Ocynk', 1.0)
for z in np.arange(0.8, TW_H - 0.2, 0.33):
    b.limb(ladder_pt(z, -0.22, 0.45), ladder_pt(z, 0.22, 0.45), 0.012, 0.012, 4, 'Stal_Ocynk', 1.0)
# koryto kablowe obok drabiny
for side in (0.45, 0.75):
    b.limb(ladder_pt(0.5, side, 0.4), ladder_pt(TW_H, side, 0.4), 0.018, 0.018, 4, 'Krata', 1.0)
for z in np.arange(0.9, TW_H - 0.2, 0.6):
    b.limb(ladder_pt(z, 0.45, 0.4), ladder_pt(z, 0.75, 0.4), 0.012, 0.012, 4, 'Krata', 1.0)
# pałąki ochronne drabiny co 1 m powyżej 3 m
for z in np.arange(3.0, TW_H - 1.0, 1.0):
    pts_ = [ladder_pt(z, sx, 0.45 + dy) for sx, dy in ((-0.22, 0.0), (-0.36, 0.35), (0.0, 0.62), (0.36, 0.35), (0.22, 0.0))]
    for pa, pb in zip(pts_[:-1], pts_[1:]):
        b.limb(pa, pb, 0.012, 0.012, 4, 'Stal_Ocynk', 1.0)
PROTOS['wieza_drabina'] = b.finish()

b = B('wieza_podest', ['Krata', 'Stal_Ocynk', 'Lampa'])
# trójkątny podest (krata) wystający poza nogi
pr = TW_R1 + 0.75
tri = [np.array([pr * math.cos(a), pr * math.sin(a)]) for a in TW_ANG]
zt = TW_H - 0.9
top = [b.bm.verts.new((p[0], p[1], zt)) for p in tri]
bot = [b.bm.verts.new((p[0], p[1], zt - 0.08)) for p in tri]
b.bm.faces.new(top).material_index = b.mi['Krata']
b.bm.faces.new(list(reversed(bot))).material_index = b.mi['Krata']
for i in range(3):
    j = (i + 1) % 3
    b.bm.faces.new([bot[i], bot[j], top[j], top[i]]).material_index = b.mi['Krata']
# wsporniki podestu
for i in range(3):
    b.limb(tw_leg(i, zt - 1.2), np.array([tri[i][0], tri[i][1], zt - 0.08]), 0.03, 0.03, 4, 'Stal_Ocynk', 1.0)
# barierka
for i in range(3):
    j = (i + 1) % 3
    for hgt in (0.55, 1.05):
        b.limb(np.array([tri[i][0], tri[i][1], zt + hgt]), np.array([tri[j][0], tri[j][1], zt + hgt]), 0.022, 0.022, 4, 'Stal_Ocynk', 1.0)
    b.limb(np.array([tri[i][0], tri[i][1], zt]), np.array([tri[i][0], tri[i][1], zt + 1.05]), 0.03, 0.03, 4, 'Stal_Ocynk', 1.0)
    mid = (tri[i] + tri[j]) / 2
    b.limb(np.array([mid[0], mid[1], zt]), np.array([mid[0], mid[1], zt + 1.05]), 0.025, 0.025, 4, 'Stal_Ocynk', 1.0)
# piorunochron i lampa przeszkodowa
c = tw_leg(0, TW_H)
b.limb(c, c + [0, 0, 3.0], 0.025, 0.008, 6, 'Stal_Ocynk', 1.0)
b.box(c[0] - 0.09, c[1] - 0.09, TW_H + 0.05, c[0] + 0.09, c[1] + 0.09, TW_H + 0.28, 'Lampa')
PROTOS['wieza_podest'] = b.finish()

# =====================================================================================
# Stacja: szafa zewnętrzna pod wieżą, urządzenia (BBU, zasilacz, transmisja, akumulatory),
# kartony z urządzeniami w garażu, źródła kabli, drabina i podest – dane dla gry
# =====================================================================================
import json as _json
_TZ0 = BASE['h'] - 0.02
_TR = BASE['rot'] + 0.35


def tower_world(p):
    c, s_ = math.cos(_TR), math.sin(_TR)
    return [float(BASE['tower'][0] + p[0] * c - p[1] * s_), float(BASE['tower'][1] + p[0] * s_ + p[1] * c), float(_TZ0 + p[2])]


def yard_world(u, v, z):
    x, y = base_local(u, v)
    return [float(x), float(y), float(_TZ0 + z)]


TD = {}
TD['ladder_bottom'] = tower_world(ladder_pt(0.0, 0.0, 0.45 + 0.42))
TD['ladder_top'] = tower_world(ladder_pt(TW_H - 0.9, 0.0, 0.45 + 0.42))
TD['platform'] = [tower_world((p[0], p[1], TW_H - 0.9)) for p in tri]
TD['platform_h'] = float(_TZ0 + TW_H - 0.9)

# --- szafa zewnętrzna (outdoor) – front = -Y, środek podstawy w początku układu
CW_, CD_, CH_ = 0.90, 0.75, 1.95
b = B('tower_cabinet', ['Szafa_Zewn', 'Beton', 'Szafa', 'Metal_Pipe', 'Serwer', 'LED_Green', 'Faceplate', 'LED_Amber', 'Zacisk_Plus', 'Krzeslo', 'CEE_Blue'])
b.box(-CW_ / 2 - 0.15, -CD_ / 2 - 0.2, -0.5, CW_ / 2 + 0.15, CD_ / 2 + 0.15, 0.22, 'Beton')       # cokół
b.box(-CW_ / 2, -CD_ / 2 + 0.02, 0.22, -CW_ / 2 + 0.03, CD_ / 2, CH_, 'Szafa_Zewn')            # boki
b.box(CW_ / 2 - 0.03, -CD_ / 2 + 0.02, 0.22, CW_ / 2, CD_ / 2, CH_, 'Szafa_Zewn')
b.box(-CW_ / 2, CD_ / 2 - 0.03, 0.22, CW_ / 2, CD_ / 2, CH_, 'Szafa_Zewn')                     # tył
b.box(-CW_ / 2 - 0.03, -CD_ / 2 - 0.03, CH_, CW_ / 2 + 0.03, CD_ / 2 + 0.03, CH_ + 0.06, 'Szafa_Zewn')   # dach
b.box(-CW_ / 2, -CD_ / 2, 0.22, CW_ / 2, CD_ / 2, 0.30, 'Szafa_Zewn')                         # dno
b.box(-CW_ / 2 + 0.03, CD_ / 2 - 0.05, 0.30, CW_ / 2 - 0.03, CD_ / 2 - 0.03, CH_ - 0.01, 'Szafa')     # tylna płyta montażowa
for sx_ in (-0.245, 0.245):                                                                      # szyny 19"
    b.box(sx_ - 0.012, -0.30, 0.32, sx_ + 0.012, -0.28, CH_ - 0.08, 'Metal_Pipe')
b.box(CW_ / 2 - 0.12, CD_ / 2 - 0.08, CH_ - 0.25, CW_ / 2 - 0.05, CD_ / 2 - 0.04, CH_ - 0.1, 'Serwer')  # klimatyzator
b.box(CW_ / 2 - 0.11, CD_ / 2 - 0.085, CH_ - 0.18, CW_ / 2 - 0.1, CD_ / 2 - 0.08, CH_ - 0.17, 'LED_Green')
# przełącznica DDF na górze (stała) – według device_layout.py
DDF_Z = CH_ - 0.32
ddf_ports = []
for pid, pname, kind, (px_, py_, pz_) in build_device(b, 'ddf', 0.0, -0.30, DDF_Z, depth=0.12):
    ddf_ports.append(dict(id=pid, name=pname, type=kind, local=[px_, py_, pz_]))
PROTOS['tower_cabinet'] = b.finish()

b = B('tower_cab_door', ['Szafa_Zewn', 'Metal_Pipe'])
b.box(0.0, -0.03, 0.22, CW_, 0.0, CH_, 'Szafa_Zewn')
b.box(CW_ - 0.09, -0.06, 1.0, CW_ - 0.06, -0.03, 1.2, 'Metal_Pipe')
for zz in (0.5, 1.6):
    b.box(0.25, -0.035, zz, CW_ - 0.25, -0.03, zz + 0.12, 'Metal_Pipe')   # żaluzje wentylacyjne
PROTOS['tower_cab_door'] = b.finish()

CAB_U, CAB_V = YW / 2 - 2.4, -YD / 2 + 8.2
cab_pos = yard_world(CAB_U, CAB_V, 0.0)
inst['tower_cabinet'].append((cab_pos[0], cab_pos[1], _TZ0, BASE['rot'], 1.0, 0.5, 0.0))
hx_, hy_ = base_local(CAB_U - CW_ / 2, CAB_V - CD_ / 2)
inst['tower_cab_door'].append((hx_, hy_, _TZ0, BASE['rot'], 1.0, 0.5, 0.0))
ca_, sa_ = math.cos(BASE['rot']), math.sin(BASE['rot'])


def cab_world(lx, ly, lz):
    x, y = base_local(CAB_U + lx, CAB_V + ly)
    return [float(x), float(y), float(_TZ0 + lz)]


U = 0.0445
slots = []
zc = 0.36
# nad modułem transmisji: miejsca rozszerzeń (drugi i trzeci prostownik / BBU) – duże stacje (wiele sektorów i pasm)
for sid, accepts, nU in (('slot_bat', 'battery', 3), ('slot_psu', 'psu', 2), ('slot_bbu', 'bbu', 2), ('slot_tx', 'tx', 1),
                         ('slot_psu2', 'psu', 2), ('slot_bbu2', 'bbu', 2), ('slot_psu3', 'psu', 2), ('slot_bbu3', 'bbu', 2)):
    slots.append(dict(id=sid, accepts=accepts, units=nU, origin=cab_world(0.0, -0.30, zc)))
    zc += nU * U + 0.05
TD['cabinet'] = dict(pos=cab_pos, front=cab_world(0.0, -CD_ / 2 - 0.6, 1.0), slots=slots,
                     ddf=[dict(id='ddf.' + p_['id'], name='DDF – ' + p_['name'], type=p_['type'], pos=cab_world(*p_['local'])) for p_ in ddf_ports])
# kolider szafy (jak inne kolidery bazy)
BASE['colliders'].append([float(cab_pos[0]), float(cab_pos[1]), CW_ / 2 + 0.15, CD_ / 2 + 0.2, float(BASE['rot']), 0.0])

# --- urządzenia stacji według device_layout.py (front w y = 0, początek = środek dołu frontu)
dev_catalog = []
for did in DL['TOWER_DEVICES']:
    d_ = DL['DEVICES'][did]
    b = B('dev_' + did, DEV_MATS)
    plist = []
    for pid, pname, kind, (px_, py_, pz_) in build_device(b, did, 0.0, 0.0, 0.0):
        plist.append(dict(id=pid, name=pname, type=kind, local=[float(px_), float(pz_), float(-py_)]))   # układ silnika
    if did == 'battery':
        Hb = d_['units'] * DL['U_MM'] / 1000.0
        for k in range(4):
            b.box(-0.19 + k * 0.1, 0.05, Hb - 0.002, -0.11 + k * 0.1, 0.3, Hb + 0.012, 'Serwer')
    PROTOS['dev_' + did] = b.finish()
    dev_catalog.append(dict(id=did, name=d_['name'], units=d_['units'], proto='dev_' + did, ports=plist, category=did))
# dodatkowe przełączniki do szafy w garażu (ten sam model)
b = B('dev_switch', DEV_MATS)
sw_ports = [dict(id=pid, name=pname, type=kind, local=[float(px_), float(pz_), float(-py_)])
            for pid, pname, kind, (px_, py_, pz_) in build_device(b, 'switch', 0.0, 0.0, 0.0, depth=0.25)]
PROTOS['dev_switch'] = b.finish()
for k, sid in enumerate(('sw2', 'sw3')):
    dev_catalog.append(dict(id=sid, name='Przełącznik 16 × 10/100 (nr %d)' % (k + 2), units=1, proto='dev_switch', ports=sw_ports, category='switch'))
TD['devices'] = dev_catalog

# --- karton na urządzenie (do noszenia)
b = B('item_box', ['Karton', 'Tasma', 'Logo_Dostawca'])
b.box(-0.27, -0.2, 0.0, 0.27, 0.2, 0.32, 'Karton')
b.box(-0.27, -0.035, 0.32, 0.27, 0.035, 0.325, 'Tasma')
b.box(-0.12, -0.205, 0.12, 0.12, -0.2, 0.22, 'Logo_Dostawca')
PROTOS['item_box'] = b.finish()

items = []
for k, did in enumerate(('bbu', 'psu', 'tx', 'battery')):
    x, y = gar_local(-1.22, -2.35 + k * 0.5)
    items.append(dict(id=did, pos=[float(x), float(y), float(_TZ0 + 0.12)]))
for k, did in enumerate(('sw2', 'sw3')):
    x, y = gar_local(0.55, -2.35 + k * 0.5)
    items.append(dict(id=did, pos=[float(x), float(y), float(_TZ0 + 0.12)]))
TD['items'] = items
TD['patch_source'] = list(gar_local(-1.42, -1.95)) + [float(_TZ0 + 0.12 + 1.35)]
TD['drum'] = yard_world(2.8, 5.0, 0.9)
TD['drum_ac'] = yard_world(2.0, 3.0, 0.75)
TD['garage_slots'] = GARAGE_SLOTS
# =====================================================================================
# Anteny sektorowe, RRU, maszty na podeście, drabinka i most kablowy, wciągarka, bębny
# =====================================================================================
ZT = TW_H - 0.9                      # poziom podestu (lokalnie)
SECTOR_ANG = [30.0, 150.0, 270.0]    # kierunki boków podestu (na zewnątrz) – sektory A, B, C
PIPE_R = 0.765 + 0.30                # promień osi masztów antenowych
PIPE_RAD = 0.038                     # rura Ø 76 mm
HOIST_ANG = math.radians(180.0)
HOIST_R = 2.23
_TRc, _TRs = math.cos(_TR), math.sin(_TR)


def world_to_tower(p):
    dx, dy = p[0] - BASE['tower'][0], p[1] - BASE['tower'][1]
    return np.array([dx * _TRc + dy * _TRs, -dx * _TRs + dy * _TRc, p[2] - _TZ0])


def pipe_xy(k):
    a = math.radians(SECTOR_ANG[k])
    return np.array([PIPE_R * math.cos(a), PIPE_R * math.sin(a)])


def pipe2_xy(k):
    """drugi maszt sektora: obok pierwszego, wzdłuż boku podestu"""
    a = math.radians(SECTOR_ANG[k])
    return pipe_xy(k) + np.array([-math.sin(a), math.cos(a)]) * 0.75


def clamp_on_pipe(b, c, zc, outward, h=0.04):
    """obejma (dwie połówki + śruby) na rurze w punkcie c (xy), wysokość zc"""
    o = np.array([outward[0], outward[1], 0.0])
    t = np.array([-outward[1], outward[0], 0.0])
    cc = np.array([c[0], c[1], zc])
    for s_ in (-1, 1):
        p0 = cc + o * s_ * (PIPE_RAD + 0.006) - t * 0.05
        p1 = cc + o * s_ * (PIPE_RAD + 0.006) + t * 0.05
        b.limb(p0, p1, 0.008, 0.008, 6, 'Stal_Ocynk', 1.0, caps=True)
    for s_ in (-1, 1):
        b.limb(cc + t * s_ * 0.046 - o * 0.05, cc + t * s_ * 0.046 + o * 0.05, 0.005, 0.005, 6, 'Metal_Pipe', 1.0, caps=True)


# --- osprzęt wieży w układzie wieży (ta sama transformacja co nogi)
b = B('wieza_osprzet', ['Stal_Ocynk', 'Krata', 'Metal_Pipe', 'Torba', 'Kabel', 'Beton', 'Farba_Zolta'])
for k in range(3):
    a = math.radians(SECTOR_ANG[k])
    out = np.array([math.cos(a), math.sin(a)])
    P = pipe_xy(k)
    b.limb((P[0], P[1], ZT - 0.45), (P[0], P[1], ZT + 3.75), PIPE_RAD, PIPE_RAD, 12, 'Stal_Ocynk', 1.0, caps=True)
    # wysięgniki z barierki do masztu (dwa poziomy + jeden pod podestem)
    mid = np.array([0.765 * math.cos(a), 0.765 * math.sin(a)])
    for zz in (ZT - 0.3, ZT + 0.2, ZT + 1.0):
        b.limb((mid[0], mid[1], zz), (P[0] - out[0] * PIPE_RAD, P[1] - out[1] * PIPE_RAD, zz), 0.022, 0.022, 6, 'Stal_Ocynk', 1.0)
        clamp_on_pipe(b, P, zz, out)
    # zaślepka rury
    b.limb((P[0], P[1], ZT + 3.75), (P[0], P[1], ZT + 3.78), PIPE_RAD + 0.004, PIPE_RAD + 0.004, 12, 'Kabel', 1.0, caps=True)
    # drugi maszt sektora (rozbudowa: druga antena, kolejne RRU)
    P2 = pipe2_xy(k)
    tg = np.array([-math.sin(a), math.cos(a)])
    b.limb((P2[0], P2[1], ZT - 0.45), (P2[0], P2[1], ZT + 3.75), PIPE_RAD, PIPE_RAD, 12, 'Stal_Ocynk', 1.0, caps=True)
    b.limb((P2[0], P2[1], ZT + 3.75), (P2[0], P2[1], ZT + 3.78), PIPE_RAD + 0.004, PIPE_RAD + 0.004, 12, 'Kabel', 1.0, caps=True)
    mid2 = mid + tg * 0.75
    for zz in (ZT - 0.3, ZT + 0.2, ZT + 1.0):
        b.limb((mid2[0], mid2[1], zz), (P2[0] - out[0] * PIPE_RAD, P2[1] - out[1] * PIPE_RAD, zz), 0.022, 0.022, 6, 'Stal_Ocynk', 1.0)
        clamp_on_pipe(b, P2, zz, out)
# trasa kabli pod podestem: korytko od drabinki kablowej do każdego masztu
tray_top = ladder_pt(ZT - 0.25, 0.6, 0.4)
for k in range(3):
    P = pipe_xy(k)
    p0 = np.array([tray_top[0], tray_top[1], ZT - 0.25])
    p1 = np.array([P[0], P[1], ZT - 0.25])
    d_ = p1 - p0
    L_ = np.linalg.norm(d_)
    t_ = np.array([-d_[1], d_[0], 0.0]) / max(L_, 1e-6)
    for s_ in (-0.06, 0.06):
        b.limb(p0 + t_ * s_, p1 + t_ * s_, 0.01, 0.01, 4, 'Krata', 1.0)
    for f in np.arange(0.1, 1.0, 0.3 / max(L_, 0.3)):
        q = p0 + d_ * f
        b.limb(q - t_ * 0.06, q + t_ * 0.06, 0.007, 0.007, 4, 'Krata', 1.0)
# wysięgnik wciągarki (żuraw montażowy) z bloczkiem
hd = np.array([math.cos(HOIST_ANG), math.sin(HOIST_ANG)])
edge = hd * (0.765 / math.cos(math.radians(30)))
b.limb((edge[0], edge[1], ZT), (edge[0], edge[1], ZT + 2.3), 0.035, 0.035, 8, 'Stal_Ocynk', 1.0)
b.limb((edge[0], edge[1], ZT + 2.3), (hd[0] * HOIST_R, hd[1] * HOIST_R, ZT + 2.3), 0.03, 0.03, 8, 'Stal_Ocynk', 1.0)
b.limb((edge[0], edge[1], ZT + 1.5), (hd[0] * (HOIST_R - 0.5), hd[1] * (HOIST_R - 0.5), ZT + 2.3), 0.02, 0.02, 6, 'Stal_Ocynk', 1.0)
pc = np.array([hd[0] * HOIST_R, hd[1] * HOIST_R, ZT + 2.18])
tt = np.array([-hd[1], hd[0], 0.0])
b.limb(pc - tt * 0.025, pc + tt * 0.025, 0.09, 0.09, 16, 'Metal_Pipe', 1.0, caps=True)   # bloczek
b.limb((pc[0], pc[1], ZT + 2.3), (pc[0], pc[1], pc[2]), 0.012, 0.012, 6, 'Stal_Ocynk', 1.0)
# wciągarka ręczna na barierce obok wysięgnika
wc = edge - hd * 0.12 + np.array([-hd[1], hd[0]]) * 0.35
b.box(wc[0] - 0.09, wc[1] - 0.09, ZT + 0.75, wc[0] + 0.09, wc[1] + 0.09, ZT + 0.95, 'Farba_Zolta')
b.limb((wc[0] - tt[0] * 0.12, wc[1] - tt[1] * 0.12, ZT + 0.85), (wc[0] + tt[0] * 0.12, wc[1] + tt[1] * 0.12, ZT + 0.85), 0.05, 0.05, 12, 'Metal_Pipe', 1.0, caps=True)
b.limb((wc[0] + tt[0] * 0.13, wc[1] + tt[1] * 0.13, ZT + 0.85), (wc[0] + tt[0] * 0.13 - hd[0] * 0.15, wc[1] + tt[1] * 0.13 - hd[1] * 0.15, ZT + 0.75), 0.008, 0.008, 6, 'Metal_Pipe', 1.0)
b.limb((wc[0] + tt[0] * 0.13 - hd[0] * 0.15, wc[1] + tt[1] * 0.13 - hd[1] * 0.15, ZT + 0.75),
       (wc[0] + tt[0] * 0.2 - hd[0] * 0.15, wc[1] + tt[1] * 0.2 - hd[1] * 0.15, ZT + 0.75), 0.012, 0.012, 6, 'Kabel', 1.0, caps=True)   # korba
b.limb((wc[0], wc[1], ZT + 0.85), (edge[0], edge[1], ZT + 2.25), 0.006, 0.006, 4, 'Kabel', 1.0)   # lina do bloczka
# torba z jumperami RF na podeście
a2 = math.radians(330.0)
jb = np.array([0.55 * math.cos(a2), 0.55 * math.sin(a2)])
b.box(jb[0] - 0.2, jb[1] - 0.12, ZT, jb[0] + 0.2, jb[1] + 0.12, ZT + 0.24, 'Torba')
b.limb((jb[0] - 0.12, jb[1], ZT + 0.24), (jb[0] + 0.12, jb[1], ZT + 0.24), 0.012, 0.012, 6, 'Kabel', 1.0)
for kk in range(3):   # zwoje jumperów wystające z torby
    b.limb((jb[0] - 0.1 + kk * 0.08, jb[1] - 0.05, ZT + 0.2), (jb[0] - 0.1 + kk * 0.08, jb[1] + 0.05, ZT + 0.28), 0.012, 0.012, 6, 'Kabel', 1.0, caps=True)
# most kablowy: dach szafy -> drabinka kablowa przy nodze 0 (na wys. 2.4 m), na słupkach
CAB_EXIT = cab_world(0.36, CD_ / 2 - 0.15, CH_ + 0.08)
BR_H = 2.4
br0 = world_to_tower([CAB_EXIT[0], CAB_EXIT[1], _TZ0 + BR_H])
br1 = ladder_pt(BR_H, 0.6, 0.4)
dbr = br1 - br0
Lbr = float(np.linalg.norm(dbr[:2]))
tb = np.array([-dbr[1], dbr[0], 0.0]) / max(Lbr, 1e-6)
for s_ in (-0.1, 0.1):
    b.limb(br0 + tb * s_, br1 + tb * s_, 0.014, 0.014, 4, 'Krata', 1.0)
for f in np.arange(0.0, 1.0001, 0.3 / max(Lbr, 0.3)):
    q = br0 + dbr * f
    b.limb(q - tb * 0.1, q + tb * 0.1, 0.008, 0.008, 4, 'Krata', 1.0)
for f in (0.33, 0.7):
    q = br0 + dbr * f
    b.limb((q[0], q[1], 0.0), (q[0], q[1], BR_H - 0.02), 0.04, 0.04, 8, 'Stal_Ocynk', 1.0)
    b.box(q[0] - 0.2, q[1] - 0.2, -0.3, q[0] + 0.2, q[1] + 0.2, 0.08, 'Beton')
    b.limb(q - tb * 0.14 - [0, 0, 0.02], q + tb * 0.14 - [0, 0, 0.02], 0.02, 0.02, 4, 'Stal_Ocynk', 1.0)
# przepust z dachu szafy do mostu
cx_ = world_to_tower(CAB_EXIT)
b.limb((cx_[0], cx_[1], cx_[2] - 0.08), (cx_[0], cx_[1], BR_H), 0.05, 0.05, 10, 'Metal_Pipe', 1.0, caps=True)
PROTOS['wieza_osprzet'] = b.finish()
inst.setdefault('wieza_osprzet', []).append((BASE['tower'][0], BASE['tower'][1], BASE['h'] - 0.02, BASE['rot'] + 0.35, 1.0, 0.5))

# --- anteny sektorowe i moduły radiowe (RRU) – modele wzorowane na prawdziwych urządzeniach
#     układ: początek na osi masztu na wysokości dołu urządzenia, przód = -Y (na zewnątrz)
DEV3D_MATS = ['Radom', 'Radom_Kapsel', 'Stal_Ocynk', 'Zlacze', 'Metal_Pipe', 'Bialy_Plastik', 'Zacisk_Plus', 'CEE_Blue', 'Kabel',
              'Faceplate', 'RRU_Alu', 'RRU_Ciemny', 'LED_Green', 'Swiatlowod']
MODEL_PORTS = {}


def label_quad(b, label, x0, x1, z0, z1, y):
    u0, v0, u1, v1 = DL['label_uv'](label)
    b.quad_uv([(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)], [(u0, 1 - v1), (u1, 1 - v1), (u1, 1 - v0), (u0, 1 - v0)], 'Faceplate')


def rounded_profile(W, y0, y1, rf, rb, seg=5):
    """przekrój: prostokąt x ∈ [−W/2, W/2], y ∈ [y0, y1] z zaokrąglonymi narożnikami (rf – przód y0, rb – tył y1), CCW"""
    pts = []
    corners = [((W / 2 - rf, y0 + rf), rf, -90.0), ((W / 2 - rb, y1 - rb), rb, 0.0), ((-W / 2 + rb, y1 - rb), rb, 90.0), ((-W / 2 + rf, y0 + rf), rf, 180.0)]
    for (cx, cy), r, a0 in corners:
        for k in range(seg + 1):
            a = math.radians(a0 + 90.0 * k / seg)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def extrude(b, prof, z0, z1, m, caps=True, cap_m=None):
    """pionowy graniastosłup z przekroju (lista xy, CCW)"""
    n = len(prof)
    per = 0.0
    for i in range(n):
        x0, y0 = prof[i]
        x1, y1 = prof[(i + 1) % n]
        L = math.hypot(x1 - x0, y1 - y0)
        b.quad_uv([(x0, y0, z0), (x1, y1, z0), (x1, y1, z1), (x0, y0, z1)], [(per, z0), (per + L, z0), (per + L, z1), (per, z1)], m)
        per += L
    if caps:
        cm = cap_m or m
        b.bm.faces.new([b.bm.verts.new((x, y, z1)) for x, y in prof]).material_index = b.mi[cm]
        b.bm.faces.new([b.bm.verts.new((x, y, z0)) for x, y in reversed(prof)]).material_index = b.mi[cm]


def build_antenna(name, H, W, D, ports, label, radom='Radom', cap='Radom_Kapsel', ret=True, style='kathrein'):
    """antena panelowa jak prawdziwa: radom z profilu z zaokrąglonym frontem (włókno szklane), kształtowe zaślepki,
    tylne uchwyty – dolny stały, górny z zestawem do pochylania mechanicznego (ramiona ze skalą), obejmy na rurze,
    złącza 7/16 DIN na dolnej zaślepce (z kolorowymi pierścieniami pasm), napęd RET z gniazdem AISG, zacisk uziemienia.
    ports: [(id, nazwa, pierścień)]"""
    b = B(name, DEV3D_MATS)
    y1 = -0.115
    y0 = y1 - D
    rf = min(D * 0.42, W * 0.2) if style != 'huawei' else D * 0.25
    prof = rounded_profile(W, y0, y1, rf, 0.012)
    extrude(b, prof, 0.04, H - 0.04, radom, caps=False)
    # zaślepki: odrobinę szersze, z fazą (dwa poziomy profilu)
    capP = rounded_profile(W + 0.008, y0 - 0.004, y1 + 0.004, rf + 0.004, 0.014)
    capI = rounded_profile(W - 0.012, y0 + 0.008, y1 - 0.006, max(rf - 0.008, 0.004), 0.008)
    for z0, z1, zi in ((0.0, 0.04, 0.0), (H - 0.04, H, H)):
        extrude(b, capP, z0, z1, cap)
        extrude(b, capI, zi - 0.004 if zi == 0.0 else zi, zi if zi == 0.0 else zi + 0.004, cap)
    # delikatne przetłoczenia radomu (linie wzdłuż frontu) i tabliczka marki
    for sx in (-W * 0.33, W * 0.33):
        b.box(sx - 0.002, y0 - 0.0008, 0.06, sx + 0.002, y0 + 0.002, H - 0.06, cap)
    label_quad(b, label, -W * 0.28, W * 0.28, 0.13, 0.13 + W * 0.56 * 120 / 640, y0 - 0.0015)
    b.box(-0.06, y1, 0.34, 0.06, y1 + 0.002, 0.46, 'Bialy_Plastik')                               # tabliczka znamionowa (tył)
    # tylne listwy montażowe
    for zc in (0.2, H - 0.2):
        b.box(-0.075, y1, zc - 0.06, 0.075, y1 + 0.01, zc + 0.06, 'Stal_Ocynk')
        for sx in (-0.05, 0.05):
            b.limb((sx, y1 + 0.012, zc), (sx, y1 + 0.03, zc), 0.007, 0.007, 8, 'Metal_Pipe', 1.0, caps=True)   # śruby M10
    # dolny uchwyt: sztywne ramię do obejmy
    zc = 0.2
    for sx in (-0.045, 0.045):
        b.box(sx - 0.005, y1 + 0.01, zc - 0.025, sx + 0.005, -PIPE_RAD - 0.006, zc + 0.025, 'Stal_Ocynk')
    clamp_on_pipe(b, (0.0, 0.0), zc, (0.0, -1.0))
    # górny uchwyt z zestawem do pochylania: dwa płaskowniki z otworami (skala 0–10°), sworzeń i nakrętki
    zc = H - 0.2
    for sx in (-0.05, 0.05):
        b.box(sx - 0.004, y1 + 0.01, zc - 0.03, sx + 0.004, -PIPE_RAD - 0.01, zc + 0.03, 'Stal_Ocynk')
        b.box(sx - 0.0045, y1 + 0.02, zc + 0.03, sx + 0.0045, y1 + 0.05, zc + 0.075, 'Stal_Ocynk')       # sektor skali
        for k in range(4):
            yy = y1 + 0.024 + k * 0.007
            b.limb((sx - 0.006, yy, zc + 0.062), (sx + 0.006, yy, zc + 0.062), 0.0018, 0.0018, 6, 'Kabel', 1.0, caps=True)
    b.limb((-0.062, y1 + 0.035, zc), (0.062, y1 + 0.035, zc), 0.006, 0.006, 8, 'Metal_Pipe', 1.0, caps=True)   # sworzeń
    clamp_on_pipe(b, (0.0, 0.0), zc, (0.0, -1.0))
    # złącza na dolnej zaślepce
    out = []
    yc = (y0 + y1) / 2
    n = len(ports)
    rows = 2 if n > 6 and D >= 0.15 else 1
    per = (n + rows - 1) // rows
    # rozstaw złączy: nakrętka 7/16 ma 32 mm, a po lewej z tyłu siedzi napęd RET – wtyki nie mogą na siebie zachodzić
    lo, hi = -(W / 2 - 0.05), W / 2 - 0.05
    if lo > -0.017 * per or (hi - lo) / max(per - 1, 1) < 0.033:
        lo, hi = -(W / 2 - 0.0275), W / 2 - 0.0275
    if ret:
        dy = min(abs((y0 + y1) / 2 + r_ * D * 0.2 * (rows - 1) - (y1 - 0.03)) for r_ in ((-1, 1) if rows > 1 else (0,)))
        if dy < 0.039:
            lo = max(lo, -W / 2 + 0.03 + math.sqrt(0.039 ** 2 - dy ** 2))
    step = min(0.07, (hi - lo) / max(per - 1, 1))
    mid = min(max(0.0, lo + step * (per - 1) / 2), hi - step * (per - 1) / 2)
    fl = min(0.017, step / 2 - 0.0005)
    for i, (pid, pname, ring) in enumerate(ports):
        x = mid + (i % per - (per - 1) / 2) * step
        yc = (y0 + y1) / 2 + ((i // per) * 2 - 1) * D * 0.2 * (rows - 1)
        b.box(x - fl, yc - 0.017, -0.006, x + fl, yc + 0.017, 0.0, 'Zlacze')             # kołnierz 4 śruby
        for qx, qy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            b.limb((x + qx * 0.012, yc + qy * 0.012, -0.006), (x + qx * 0.012, yc + qy * 0.012, -0.009), 0.0022, 0.0022, 6, 'Metal_Pipe', 1.0, caps=True)
        b.limb((x, yc, -0.006), (x, yc, -0.022), 0.0125, 0.0125, 16, 'Zlacze', 1.0, caps=True)
        b.limb((x, yc, -0.022), (x, yc, -0.034), 0.0095, 0.0095, 16, 'Zlacze', 1.0, caps=True)
        b.limb((x, yc, -0.008), (x, yc, -0.013), 0.0133, 0.0133, 16, ring, 1.0, caps=True)     # pierścień pasma
        out.append(dict(id=pid, name=pname, type='rf', local=[float(x), -0.036, float(-yc)], dir=[0.0, -1.0, 0.0]))
    if ret:
        # napęd RET (zdalny tilt): cylinder przykręcony do dolnej zaślepki obok złącz, gniazdo AISG
        xr = -W / 2 + 0.03
        b.limb((xr, y1 - 0.03, 0.0), (xr, y1 - 0.03, -0.082), 0.02, 0.02, 14, 'Bialy_Plastik' if style == 'huawei' else 'RRU_Ciemny', 1.0, caps=True)
        b.limb((xr, y1 - 0.03, -0.082), (xr, y1 - 0.03, -0.1), 0.008, 0.008, 10, 'Kabel', 1.0, caps=True)
    b.limb((W / 2 - 0.02, y1 - 0.02, 0.0), (W / 2 - 0.02, y1 - 0.02, -0.012), 0.005, 0.005, 6, 'Zacisk_Plus', 1.0, caps=True)   # uziemienie
    PROTOS[name] = b.finish()
    MODEL_PORTS[name] = out
    return out


def build_rru(name, H, W, D, body, label, fins=12, handle=True, style='modern', accent=None, nrf=2):
    """moduł radiowy na maszt: odlew z zaokrąglonymi krawędziami; nowoczesne RRU – radiator z pionowych żeber na froncie,
    starsze (MetroSite / RBS 2111) – szafka z drzwiami, żaluzjami i daszkiem. Z tyłu płyta montażowa z dwiema obejmami,
    na dole panel złącz (RF 7/16, SFP z osłoną, zasilanie z dławnicą), na górze uchwyt do noszenia."""
    b = B(name, DEV3D_MATS)
    y1 = -0.075
    y0 = y1 - D
    r = 0.018 if style == 'modern' else 0.01
    core_y0 = y0 + (0.03 if fins else 0.0)
    extrude(b, rounded_profile(W, core_y0, y1, r, 0.008), 0.0, H, body)
    if style == 'cabinet':
        # szafka: obrys drzwi, zamek, żaluzje wentylacyjne, daszek przeciwsłoneczny
        for x0, x1, z0, z1 in ((-W / 2 + 0.02, W / 2 - 0.02, 0.035, 0.04), (-W / 2 + 0.02, W / 2 - 0.02, H - 0.04, H - 0.035),
                               (-W / 2 + 0.02, -W / 2 + 0.025, 0.035, H - 0.035), (W / 2 - 0.025, W / 2 - 0.02, 0.035, H - 0.035)):
            b.box(x0, core_y0 - 0.0015, z0, x1, core_y0, z1, 'Kabel')
        b.box(W / 2 - 0.06, core_y0 - 0.012, H * 0.45, W / 2 - 0.045, core_y0, H * 0.55, 'Metal_Pipe')
        for k in range(6):
            zz = H * 0.62 + k * 0.022
            b.box(-W / 2 + 0.06, core_y0 - 0.006, zz, W / 2 - 0.09, core_y0, zz + 0.008, accent or 'Kabel')
        b.box(-W / 2 - 0.02, core_y0 - 0.03, H, W / 2 + 0.02, y1 + 0.01, H + 0.012, body, skip_bottom=False)
    if fins:
        b.box(-W / 2 + 0.01, core_y0 - 0.004, 0.03, W / 2 - 0.01, core_y0, H - 0.03, body)   # podstawa radiatora
        for i in range(fins):
            x = -W / 2 + 0.016 + i * (W - 0.032) / (fins - 1)
            b.box(x - 0.0022, y0, 0.035, x + 0.0022, core_y0 - 0.004, H - 0.035, body)
        # boczne żebra (radiator od boku)
        for sx in (-1, 1):
            for k in range(3):
                yy = core_y0 + 0.02 + k * (y1 - core_y0 - 0.04) / 2
                b.box(sx * W / 2 - (0.012 if sx > 0 else 0), yy - 0.002, 0.05, sx * W / 2 + (0.0 if sx > 0 else 0.012), yy + 0.002, H - 0.05, body)
    # górna pokrywa (inny kolor u części producentów) i tabliczka marki
    if accent and style == 'modern':
        extrude(b, rounded_profile(W + 0.004, y0 - 0.002, y1 + 0.002, r + 0.002, 0.009), H - 0.06, H + 0.006, accent)
    label_quad(b, label, -W * 0.28, W * 0.28, H - 0.13, H - 0.13 + W * 0.56 * 120 / 640, y0 - 0.006 if fins else core_y0 - 0.002)
    b.box(-W / 2 - 0.003, core_y0 + 0.03, H - 0.16, -W / 2, y1 - 0.02, H - 0.06, 'Bialy_Plastik')   # naklejka z numerem
    if handle:
        yc_ = (core_y0 + y1) / 2
        hz = H + (0.012 if style == 'cabinet' else 0.006)
        for sx in (-0.075, 0.075):
            b.limb((sx, yc_, hz), (sx, yc_, hz + 0.045), 0.0075, 0.0075, 8, 'Kabel', 1.0)
        b.limb((-0.075, yc_, hz + 0.045), (0.075, yc_, hz + 0.045), 0.0095, 0.0095, 8, 'Kabel', 1.0)
    # płyta montażowa z tyłu i obejmy
    b.box(-0.08, y1, 0.04, 0.08, y1 + 0.012, H - 0.04, 'Stal_Ocynk')
    for zc in (0.1, H - 0.1):
        for sx in (-0.045, 0.045):
            b.box(sx - 0.006, y1 + 0.012, zc - 0.018, sx + 0.006, -PIPE_RAD - 0.006, zc + 0.018, 'Stal_Ocynk')
        clamp_on_pipe(b, (0.0, 0.0), zc, (0.0, -1.0))
    # panel złącz na dole
    yc = (core_y0 + y1) / 2
    b.box(-W / 2 + 0.015, core_y0 + 0.01, -0.006, W / 2 - 0.015, y1 - 0.01, 0.0, 'RRU_Ciemny' if body != 'RRU_Ciemny' else 'Kabel')
    out = []
    # złącza: nrf gniazd RF (2T2R / 4T4R / 8T8R) po lewej, światłowód CPRI i zasilanie po prawej
    plist = [('ant%d' % (k + 1), 'RRU – ANT %d (TX/RX)' % k if nrf > 2 else ('RRU – ANT 0 (TX/RX)' if k == 0 else 'RRU – ANT 1 (RX)'), 'rf')
             for k in range(nrf)] + [('cpri', 'RRU – CPRI (światłowód)', 'sfp'), ('dc', 'RRU – zasilanie −48 V', 'dc')]
    if nrf == 2:
        xs = [-W * 0.35, -W * 0.15, W * 0.08, W * 0.3]
    else:
        rf_x = np.linspace(-W / 2 + 0.03, W * (0.13 if nrf > 4 else 0.1), nrf)
        xs = list(rf_x) + [W * 0.22, W / 2 - 0.05]
    for (pid, pname, kind), x in zip(plist, xs):
        if kind == 'rf':
            b.limb((x, yc, -0.006), (x, yc, -0.02), 0.011, 0.011, 16, 'Zlacze', 1.0, caps=True)
            b.limb((x, yc, -0.02), (x, yc, -0.03), 0.0085, 0.0085, 16, 'Zlacze', 1.0, caps=True)
        elif kind == 'sfp':
            b.limb((x, yc, -0.006), (x, yc, -0.03), 0.011, 0.009, 12, 'Kabel', 1.0, caps=True)       # osłona SFP
            b.limb((x, yc, -0.014), (x, yc, -0.018), 0.012, 0.012, 12, 'Swiatlowod', 1.0, caps=True)
        else:
            b.limb((x, yc, -0.006), (x, yc, -0.03), 0.012, 0.012, 14, 'Kabel', 1.0, caps=True)        # dławnica kabla DC
            b.limb((x, yc, -0.008), (x, yc, -0.012), 0.0135, 0.0135, 14, 'Zacisk_Plus', 1.0, caps=True)
        out.append(dict(id=pid, name=pname, type=kind, local=[float(x), -0.032, float(-yc)], dir=[0.0, -1.0, 0.0]))
    b.limb((W / 2 - 0.03, yc, -0.006), (W / 2 - 0.03, yc, -0.02), 0.005, 0.005, 6, 'Zacisk_Plus', 1.0, caps=True)   # uziemienie
    b.box(W / 2 - 0.045, (y0 if fins else core_y0) - 0.001, H - 0.045, W / 2 - 0.03, (y0 if fins else core_y0) + 0.002, H - 0.03, 'LED_Green')
    PROTOS[name] = b.finish()
    MODEL_PORTS[name] = out
    return out


P_LB = [('lb1', 'Antena – pasmo niskie +45°', 'Zacisk_Plus'), ('lb2', 'Antena – pasmo niskie −45°', 'Zacisk_Plus')]
P_HB = [('hb1', 'Antena – pasmo wysokie +45°', 'CEE_Blue'), ('hb2', 'Antena – pasmo wysokie −45°', 'CEE_Blue')]
P_LB4 = P_LB + [('lb3', 'Antena – pasmo niskie 2 +45°', 'Zacisk_Plus'), ('lb4', 'Antena – pasmo niskie 2 −45°', 'Zacisk_Plus')]
P_HB4 = P_HB + [('hb3', 'Antena – pasmo wysokie 2 +45°', 'CEE_Blue'), ('hb4', 'Antena – pasmo wysokie 2 −45°', 'CEE_Blue')]
P_HB8 = P_HB4 + [('hb%d' % k, 'Antena – pasmo wysokie %d %s45°' % ((k + 1) // 2, '+' if k % 2 else '−'), 'CEE_Blue') for k in range(5, 9)]


def build_aau(name, H, W, D, label, body='RRU_Alu', radom='Bialy_Plastik', fins=18):
    """antena aktywna 5G (massive MIMO 32T32R / 64T64R): płaski panel – z przodu radom z polem promienników,
    z tyłu radiator z pionowych żeber; na dole tylko światłowód eCPRI i zasilanie (bez jumperów). Uchwyt z ramieniem
    do pochylania na rurze."""
    b = B(name, DEV3D_MATS)
    y1 = -0.11
    y0 = y1 - D
    yf = y1 - 0.045   # podstawa radiatora
    extrude(b, rounded_profile(W, y0, yf, 0.02, 0.006), 0.0, H, radom)
    extrude(b, rounded_profile(W - 0.02, yf - 0.002, y1 - 0.02, 0.004, 0.004), 0.02, H - 0.02, body)
    for i in range(fins):   # żebra radiatora z tyłu
        x = -W / 2 + 0.03 + i * (W - 0.06) / (fins - 1)
        b.box(x - 0.0025, y1 - 0.02, 0.05, x + 0.0025, y1 - 0.002, H - 0.05, body)
    for k in range(4):   # delikatna siatka promienników widoczna przez radom
        zz = 0.12 + k * (H - 0.24) / 3
        b.box(-W / 2 + 0.03, y0 - 0.0008, zz - 0.002, W / 2 - 0.03, y0, zz + 0.002, 'Radom_Kapsel')
    label_quad(b, label, -W * 0.25, W * 0.25, H - 0.11, H - 0.11 + W * 0.5 * 120 / 640, y0 - 0.0015)
    b.box(-0.07, y1 - 0.002, 0.08, 0.07, y1 + 0.012, H - 0.08, 'Stal_Ocynk')            # płyta montażowa
    for zc in (0.15, H - 0.15):
        for sx in (-0.05, 0.05):
            b.box(sx - 0.006, y1 + 0.012, zc - 0.02, sx + 0.006, -PIPE_RAD - 0.006, zc + 0.02, 'Stal_Ocynk')
        clamp_on_pipe(b, (0.0, 0.0), zc, (0.0, -1.0))
    b.box(-0.006, y1 + 0.012, H - 0.15, 0.006, -PIPE_RAD - 0.03, H - 0.05, 'Stal_Ocynk')   # ramię tiltu
    for sx in (-0.09, 0.09):   # uchwyty do podnoszenia
        b.limb((sx, (y0 + y1) / 2, H), (sx, (y0 + y1) / 2, H + 0.04), 0.008, 0.008, 8, 'Kabel', 1.0)
    b.limb((-0.09, (y0 + y1) / 2, H + 0.04), (0.09, (y0 + y1) / 2, H + 0.04), 0.009, 0.009, 8, 'Kabel', 1.0)
    out = []
    yc = (y0 + yf) / 2
    for pid, pname, kind, x in (('cpri', 'AAU – eCPRI (światłowód)', 'sfp', -0.06), ('dc', 'AAU – zasilanie −48 V', 'dc', 0.06)):
        if kind == 'sfp':
            b.limb((x, yc, 0.0), (x, yc, -0.03), 0.011, 0.009, 12, 'Kabel', 1.0, caps=True)
            b.limb((x, yc, -0.012), (x, yc, -0.016), 0.012, 0.012, 12, 'Swiatlowod', 1.0, caps=True)
        else:
            b.limb((x, yc, 0.0), (x, yc, -0.03), 0.012, 0.012, 14, 'Kabel', 1.0, caps=True)
            b.limb((x, yc, -0.004), (x, yc, -0.008), 0.0135, 0.0135, 14, 'Zacisk_Plus', 1.0, caps=True)
        out.append(dict(id=pid, name=pname, type=kind, local=[float(x), -0.032, float(-yc)], dir=[0.0, -1.0, 0.0]))
    b.limb((W / 2 - 0.03, yc, 0.0), (W / 2 - 0.03, yc, -0.015), 0.005, 0.005, 6, 'Zacisk_Plus', 1.0, caps=True)
    b.box(W / 2 - 0.05, y0 - 0.001, 0.04, W / 2 - 0.035, y0 + 0.002, 0.055, 'LED_Green')
    PROTOS[name] = b.finish()
    MODEL_PORTS[name] = out
    return out
build_antenna('ant_k739630', 1.93, 0.262, 0.116, P_LB, 'kathrein', ret=False)       # Kathrein 739 630 (GSM 900, X-pol 65°, tilt mechaniczny)
ant_ports = build_antenna('ant_k742215', 1.302, 0.155, 0.069, P_LB + P_HB, 'kathrein', ret=False)   # Kathrein 742 215 (900 / 1800–2100)
build_antenna('ant_k80010665', 1.95, 0.30, 0.15, P_LB + P_HB, 'kathrein')          # Kathrein 80010665 (790–960 / 1710–2690, RET)
build_antenna('ant_hw_asi4518', 2.0, 0.35, 0.16, P_LB + P_HB + [('hb3', 'Antena – pasmo wysokie 2 +45°', 'CEE_Blue'),
                                                               ('hb4', 'Antena – pasmo wysokie 2 −45°', 'CEE_Blue')], 'huawei', 'Bialy_Plastik', 'Radom', style='huawei')
rru_ports = build_rru('rru_nokia_metrosite', 0.50, 0.32, 0.17, 'RRU_Ciemny', 'nokia', fins=0, style='cabinet')   # Nokia MetroSite (GSM 900): szafka z drzwiami
build_rru('rru_ericsson_2111', 0.46, 0.30, 0.16, 'RRU_Ciemny', 'ericsson', fins=0, style='cabinet', accent='RRU_Alu')   # RBS 2111: obudowa zewnętrzna
build_rru('rru_hw_3908', 0.48, 0.30, 0.15, 'RRU_Alu', 'huawei', fins=14, accent='Bialy_Plastik')    # Huawei RRU3908: radiator + biała pokrywa
build_rru('rru_nokia_flexi', 0.42, 0.40, 0.115, 'RRU_Ciemny', 'nokia', fins=20)                       # Nokia Flexi: szeroki, płaski moduł
build_rru('rru_hw_3971', 0.40, 0.30, 0.10, 'RRU_Alu', 'huawei', fins=14, accent='Bialy_Plastik')
build_rru('rru_ericsson_2217', 0.351, 0.298, 0.127, 'RRU_Ciemny', 'ericsson', fins=11, accent='Kabel')  # Radio 2217: mały, czarna pokrywa
build_rru('rru_ericsson_3418', 0.44, 0.30, 0.15, 'RRU_Ciemny', 'ericsson', fins=0, style='cabinet', accent='Kabel')   # RBS 3418: zdalne radio WCDMA
build_rru('rru_ericsson_4415', 0.42, 0.342, 0.149, 'RRU_Ciemny', 'ericsson', fins=13, accent='Kabel', nrf=4)           # Radio 4415 / 4449 / 4419 / 4480: 4T4R
build_rru('rru_hw_5258', 0.56, 0.36, 0.17, 'RRU_Alu', 'huawei', fins=18, accent='Bialy_Plastik', nrf=4)              # RRU5258: 4T4R
build_rru('rru_ericsson_rrus', 0.50, 0.431, 0.182, 'RRU_Ciemny', 'ericsson', fins=12, accent='RRU_Alu')               # RRUS 01 / 11
build_rru('rru_nokia_airscale', 0.44, 0.33, 0.13, 'RRU_Ciemny', 'nokia', fins=17, accent='Kabel', nrf=4)             # AirScale: 4T4R
build_rru('rru_hw_5909', 0.62, 0.40, 0.18, 'RRU_Alu', 'huawei', fins=22, accent='Bialy_Plastik', nrf=8)              # RRU5909: 8T8R
build_aau('aau_huawei', 0.795, 0.395, 0.22, 'huawei', body='RRU_Alu', radom='Bialy_Plastik')                          # AAU5613 / 5636
build_aau('aau_ericsson', 0.74, 0.42, 0.13, 'ericsson', body='RRU_Ciemny', radom='Radom')                           # AIR 6449 / 3268
build_aau('aau_nokia', 0.70, 0.38, 0.12, 'nokia', body='RRU_Ciemny', radom='Radom', fins=16)                        # AirScale Habrok
build_antenna('ant_k741989', 1.30, 0.155, 0.069, P_HB, 'kathrein', ret=False)                                       # Kathrein 741 989 (1710–2170)
build_antenna('ant_commscope', 1.40, 0.30, 0.17, P_LB + P_HB, 'commscope')                                         # CommScope DBXLH-6565
build_antenna('ant_rfs', 1.35, 0.29, 0.15, P_LB + P_HB, 'rfs')                                                     # RFS APXVBB26
build_antenna('ant_k80010692', 1.95, 0.31, 0.15, P_LB + P_HB4, 'kathrein')                                         # Kathrein 80010692: 6 portów
build_antenna('ant_nnhh', 2.0, 0.37, 0.18, P_LB4 + P_HB4, 'commscope')                                             # CommScope NNHH: 8 portów
build_antenna('ant_hw_aqu4518', 2.1, 0.47, 0.18, P_LB4 + P_HB8, 'huawei', 'Bialy_Plastik', 'Radom', style='huawei')   # Huawei AQU4518: 12 portów
build_antenna('ant_ericsson8', 2.0, 0.38, 0.17, P_LB4 + P_HB4, 'ericsson')                                         # Ericsson Antenna 6888: 8 portów
build_antenna('ant_rfs8', 2.1, 0.46, 0.17, P_LB4 + P_HB8, 'rfs')                                                   # RFS APXVAARR24: 12 portów
# --- wymiary (wys. × szer. × gł.) z kart katalogowych producentów
build_antenna('ant_k739624', 2.58, 0.262, 0.116, P_LB, 'kathrein', ret=False)                                      # Kathrein 739 624
build_antenna('ant_k742212', 1.302, 0.155, 0.069, P_HB, 'kathrein', ret=True)                                      # Kathrein 742 212
build_antenna('ant_k742265', 1.916, 0.262, 0.139, P_LB + P_HB, 'kathrein')                                         # Kathrein 742 265
build_antenna('ant_hw_adu4518', 1.365, 0.269, 0.086, P_LB + P_HB, 'huawei', 'Bialy_Plastik', 'Radom', style='huawei')      # Huawei ADU4518R6
build_antenna('ant_hw_atr4518', 2.02, 0.349, 0.166, P_LB + P_HB4, 'huawei', 'Bialy_Plastik', 'Radom', style='huawei')      # Huawei ATR4518R6
build_antenna('ant_hw_asi37', 1.509, 0.469, 0.206, P_LB4 + P_HB8, 'huawei', 'Bialy_Plastik', 'Radom', style='huawei')      # Huawei ASI4518R37
build_antenna('ant_nnvv', 1.828, 0.498, 0.197, P_LB4 + P_HB4, 'commscope', 'Bialy_Plastik', 'Radom_Kapsel')          # CommScope NNVV-65B-R4
build_antenna('ant_rrv4', 1.848, 0.498, 0.197, P_LB4 + P_HB8, 'commscope', 'Bialy_Plastik', 'Radom_Kapsel')          # CommScope RRV4-65B-R6H4
build_antenna('ant_rfs_4l24', 2.436, 0.609, 0.215, P_LB4 + P_HB8, 'rfs', 'Bialy_Plastik')                          # RFS APXVAA4L24
build_antenna('ant_rfs_26b', 2.60, 0.499, 0.199, P_LB4 + P_HB4, 'rfs', 'Bialy_Plastik')                            # RFS APXVBB26B
build_antenna('ant_rfs_26h2', 2.498, 0.469, 0.205, P_LB4 + P_HB8, 'rfs', 'Radom')                                  # RFS APXVBB26H2


def build_omni(name, H, dia, ports):
    """antena dookólna: cienka rura z włókna szklanego, metalowa stopa z dwiema obejmami, złącze 7/16 od spodu"""
    b = B(name, DEV3D_MATS)
    y = -0.12
    b.limb((0, y, 0.0), (0, y, 0.36), 0.032, 0.032, 14, 'Stal_Ocynk', 1.0, caps=True)
    b.limb((0, y, 0.36), (0, y, 0.42), 0.032, dia / 2, 14, 'Kabel', 1.0)
    b.limb((0, y, 0.42), (0, y, H - 0.03), dia / 2, dia / 2, 14, 'Radom', 1.0)
    b.limb((0, y, H - 0.03), (0, y, H), dia / 2 + 0.002, dia / 3, 14, 'Radom_Kapsel', 1.0, caps=True)
    for zc in (0.08, 0.28):
        b.box(-0.03, y + 0.02, zc - 0.02, 0.03, -PIPE_RAD, zc + 0.02, 'Stal_Ocynk', skip_bottom=False)
        clamp_on_pipe(b, (0.0, 0.0), zc, (0.0, -1.0))
    out = []
    for i, (pid, pname, rng_) in enumerate(ports):
        x = (i - (len(ports) - 1) / 2) * 0.045
        b.limb((x, y, 0.0), (x, y, -0.034), 0.0125, 0.0095, 14, 'Zlacze', 1.0, caps=True)
        b.limb((x, y, -0.006), (x, y, -0.011), 0.0135, 0.0135, 14, rng_, 1.0, caps=True)
        out.append(dict(id=pid, name=pname, type='rf', local=[float(x), -0.036, float(-y)], dir=[0.0, -1.0, 0.0]))
    PROTOS[name] = b.finish()
    MODEL_PORTS[name] = out


build_omni('ant_k736347', 3.033, 0.051, P_LB)                                                                       # Kathrein 736 347 (dookólna)
build_rru('rru_hw_5901', 0.40, 0.30, 0.10, 'RRU_Alu', 'huawei', fins=16, accent='Bialy_Plastik')                    # RRU5901
build_rru('rru_hw_5502', 0.48, 0.356, 0.14, 'RRU_Alu', 'huawei', fins=20, accent='Bialy_Plastik', nrf=4)            # RRU5502
build_rru('rru_hw_3953', 0.40, 0.30, 0.15, 'RRU_Alu', 'huawei', fins=14, accent='Bialy_Plastik')                    # RRU3953 / RRU3939
build_rru('rru_ericsson_2219', 0.42, 0.32, 0.127, 'RRU_Ciemny', 'ericsson', fins=14, accent='Kabel')                 # Radio 2219 / 2212 (17 l)
build_rru('rru_ericsson_4499', 0.553, 0.38, 0.19, 'RRU_Ciemny', 'ericsson', fins=18, accent='Kabel', nrf=4)          # Radio 4499
build_rru('rru_nokia_rrh4', 0.336, 0.30, 0.12, 'RRU_Ciemny', 'nokia', fins=15, accent='Kabel', nrf=4)               # AirScale RRH 4T4R (12 l)
build_rru('rru_nokia_ahhb', 0.388, 0.30, 0.12, 'RRU_Ciemny', 'nokia', fins=15, accent='RRU_Alu', nrf=4)             # AirScale AHHB (14 l)
build_aau('aau_air6488', 0.80, 0.40, 0.15, 'ericsson', body='RRU_Ciemny', radom='Radom', fins=20)                   # AIR 6488
build_aau('aau_aeqe', 0.75, 0.45, 0.24, 'nokia', body='RRU_Ciemny', radom='Bialy_Plastik', fins=22)                 # AirScale AEQE
build_aau('aau_air6419', 0.73, 0.40, 0.13, 'ericsson', body='RRU_Alu', radom='Radom', fins=26)                      # AIR 6419 (ok. 20 kg)
build_aau('aau_air21', 1.42, 0.307, 0.20, 'ericsson', body='RRU_Ciemny', radom='Radom', fins=12)                    # AIR 21 (55 kg)
build_antenna('ant_k80010302', 2.254, 0.527, 0.099, P_HB, 'kathrein', ret=True)                                    # Kathrein 800 10302 (33°)
build_antenna('ant_hbxx', 1.297, 0.305, 0.166, P_HB4, 'commscope')                                                 # Andrew HBXX-6516DS
build_antenna('ant_dbxnh', 1.847, 0.301, 0.181, P_LB + P_HB, 'commscope')                                          # Andrew DBXNH-6565B
build_rru('rru_hw_3908v1', 0.485, 0.38, 0.17, 'RRU_Alu', 'huawei', fins=20, accent='Bialy_Plastik')                 # RRU3908 V1
build_rru('rru_zte_r8862', 0.422, 0.218, 0.133, 'RRU_Alu', 'zte', fins=12, accent='Bialy_Plastik')                  # ZXSDR R8862A
build_rru('rru_zte_r8882', 0.48, 0.32, 0.15, 'RRU_Alu', 'zte', fins=16, accent='Bialy_Plastik')                     # ZXSDR R8882
build_rru('rru_hw_3256', 0.48, 0.27, 0.14, 'RRU_Alu', 'huawei', fins=15, accent='Bialy_Plastik', nrf=4)             # RRU3256: TDD 2,6 GHz, 4T4R
build_rru('rru_alu_8x20', 0.663, 0.472, 0.17, 'RRU_Alu', 'alcatel', fins=24, accent='Bialy_Plastik', nrf=8)           # Alcatel-Lucent B41 RRH8x20-B
TD['models'] = MODEL_PORTS

for k in range(3):
    dev_catalog.append(dict(id='ant%d' % (k + 1), name='Kathrein 742 215 – antena X-pol 65° 900/1800–2100', units=0, proto='ant_k742215',
                            ports=ant_ports, category='antenna', box='item_box_ant', model='k742215'))
    dev_catalog.append(dict(id='rru%d' % (k + 1), name='Nokia MetroSite – radio GSM 900 (2 TRX)', units=0, proto='rru_nokia_metrosite',
                            ports=rru_ports, category='rru', box='item_box_rru', model='metrosite900'))


# kartony: długi na antenę, mniejszy na RRU
b = B('item_box_ant', ['Karton', 'Tasma', 'Logo_Dostawca'])
b.box(-1.02, -0.2, 0.0, 1.02, 0.2, 0.24, 'Karton')
for xx in (-0.7, 0.0, 0.7):
    b.box(xx - 0.03, -0.205, 0.0, xx + 0.03, 0.205, 0.245, 'Tasma')
b.box(-0.3, -0.205, 0.07, 0.3, -0.2, 0.17, 'Logo_Dostawca')
PROTOS['item_box_ant'] = b.finish()
b = B('item_box_rru', ['Karton', 'Tasma', 'Bialy_Plastik'])
b.box(-0.3, -0.22, 0.0, 0.3, 0.22, 0.6, 'Karton')
b.box(-0.3, -0.035, 0.6, 0.3, 0.035, 0.605, 'Tasma')
b.box(-0.1, -0.225, 0.3, 0.1, -0.22, 0.45, 'Bialy_Plastik')
PROTOS['item_box_rru'] = b.finish()

# miejsca montażu na masztach: antena (wyżej), RRU (niżej, za anteną)
tower_slots = []
for k in range(3):
    P = pipe_xy(k)
    rot = float(_TR + math.radians(SECTOR_ANG[k]) + math.pi / 2)
    tower_slots.append(dict(id='sec%d_ant' % k, accepts='antenna', units=0, sector=k, rot=rot,
                            origin=tower_world((P[0], P[1], ZT + 1.40))))
    tower_slots.append(dict(id='sec%d_rru' % k, accepts='rru', units=0, sector=k, rot=rot,
                            origin=tower_world((P[0], P[1], ZT + 0.45))))   # złącza RRU na wysokości pasa montera
    tower_slots.append(dict(id='sec%d_rru2' % k, accepts='rru', units=0, sector=k, rot=rot + math.pi,
                            origin=tower_world((P[0], P[1], ZT + 0.45))))   # drugie pasmo: RRU od strony podestu
    P2 = pipe2_xy(k)   # drugi maszt: druga antena i kolejne RRU
    tower_slots.append(dict(id='sec%d_ant2' % k, accepts='antenna', units=0, sector=k, rot=rot,
                            origin=tower_world((P2[0], P2[1], ZT + 1.40))))
    tower_slots.append(dict(id='sec%d_rru3' % k, accepts='rru', units=0, sector=k, rot=rot,
                            origin=tower_world((P2[0], P2[1], ZT + 0.45))))
    tower_slots.append(dict(id='sec%d_rru4' % k, accepts='rru', units=0, sector=k, rot=rot + math.pi,
                            origin=tower_world((P2[0], P2[1], ZT + 0.45))))
TD['tower_slots'] = tower_slots
# kartony z antenami i RRU przy podstawie wieży (po 3 sztuki na start)
for k in range(3):
    x, y = base_local(2.9, -6.6 - k * 0.48)
    items.append(dict(id='ant%d' % (k + 1), pos=[float(x), float(y), float(_TZ0)]))
    x, y = base_local(8.4, -6.9 - k * 0.55)
    items.append(dict(id='rru%d' % (k + 1), pos=[float(x), float(y), float(_TZ0)]))
# wciągarka
TD['hoist'] = dict(top=tower_world((hd[0] * HOIST_R, hd[1] * HOIST_R, ZT + 2.1)),
                   bottom=tower_world((hd[0] * HOIST_R, hd[1] * HOIST_R, 0.0)),
                   winch=tower_world((wc[0], wc[1], ZT + 0.85)))
TD['jumper_source'] = tower_world((jb[0], jb[1], ZT + 0.2))
# trasa kabli: wnętrze szafy -> dach -> most -> drabinka kablowa -> pod podest -> maszt
TD['cable_route'] = [cab_world(0.36, -0.22, CH_ - 0.08), cab_world(0.36, CD_ / 2 - 0.15, CH_ - 0.05), CAB_EXIT,
                     [CAB_EXIT[0], CAB_EXIT[1], float(_TZ0 + BR_H + 0.03)],
                     tower_world(ladder_pt(BR_H + 0.03, 0.6, 0.42)), tower_world(ladder_pt(ZT - 0.22, 0.6, 0.42))]
TD['sector_routes'] = []
for k in range(3):
    P = pipe_xy(k)
    a = math.radians(SECTOR_ANG[k])
    out = np.array([math.cos(a), math.sin(a)])
    TD['sector_routes'].append([tower_world((P[0], P[1], ZT - 0.22)), tower_world((P[0] + out[0] * 0.07, P[1] + out[1] * 0.07, ZT - 0.12))])
# bębny ze światłowodem i kablem zasilającym DC przy szafie
TD['drum_fiber'] = yard_world(9.3, -0.3, 0.35)
TD['drum_dc'] = yard_world(9.3, 0.9, 0.45)
b = B('base_drums_tower', ['Wood_Drum', 'Swiatlowod', 'Kabel', 'Stal_Ocynk'])
for (u_, v_, r_, mat_) in ((9.3, -0.3, 0.35, 'Swiatlowod'), (9.3, 0.9, 0.45, 'Kabel')):
    b.limb((u_ - 0.28, v_, r_), (u_ - 0.22, v_, r_), r_, r_, 16, 'Wood_Drum', 1.0, caps=True)
    b.limb((u_ + 0.22, v_, r_), (u_ + 0.28, v_, r_), r_, r_, 16, 'Wood_Drum', 1.0, caps=True)
    b.limb((u_ - 0.23, v_, r_), (u_ + 0.23, v_, r_), r_ * 0.7, r_ * 0.7, 14, mat_, 1.0, caps=True)
    b.limb((u_ - 0.4, v_, r_), (u_ + 0.4, v_, r_), 0.02, 0.02, 6, 'Stal_Ocynk', 1.0)       # oś
    for s_ in (-1, 1):                                                                        # stojak
        b.limb((u_ + s_ * 0.36, v_ - 0.25, 0.0), (u_ + s_ * 0.36, v_, r_), 0.018, 0.018, 4, 'Stal_Ocynk', 1.0)
        b.limb((u_ + s_ * 0.36, v_ + 0.25, 0.0), (u_ + s_ * 0.36, v_, r_), 0.018, 0.018, 4, 'Stal_Ocynk', 1.0)
PROTOS['base_drums_tower'] = b.finish()
inst.setdefault('base_drums_tower', []).append((BASE['x'], BASE['y'], BASE['h'] - 0.02, BASE['rot'], 1.0, 0.5))
for (u_, v_) in ((9.3, -0.3), (9.3, 0.9)):
    x_, y_ = base_local(u_, v_)
    BASE['colliders'].append([float(x_), float(y_), 0.42, 0.3, float(BASE['rot']), 0.0])
print('[map01] most kablowy: %.1f m, wciągarka dół' % Lbr, TD['hoist']['bottom'])
# =====================================================================================
# Iveco Daily III – osobny moduł (ten sam skrypt służy do podglądu w Blenderze)
# =====================================================================================
exec(open(os.path.join(PROJECT, 'tools', 'blender', 'van_iveco.py')).read())
# wieże z katalogu, radiolinie, wyposażenie ekipy PEM
exec(open(os.path.join(PROJECT, 'tools', 'blender', 'towers.py')).read())
TD['towers'] = TOWER_INFO
TD['growth'] = GROWTH


def vconv(p):
    return [float(p[0]), float(p[2]), float(-p[1])]   # lokalnie: Blender -> silnik

VAN_SPAWN = base_local(-3.2, -3.0)
TD['van'] = dict(
    wheels=[vconv((sx * 0.9, ay, WHEEL_R)) for ay in (AXLE_F, AXLE_R) for sx in (1, -1)],
    door_l=vconv((VW, DOOR_Y0, 0.0)), door_r=vconv((-VW, DOOR_Y0, 0.0)),
    slide=vconv((-VW, SLIDE_Y0, 0.75)), rear_l=vconv((VW, VL, 0.0)), rear_r=vconv((-VW, VL, 0.0)),
    steer=vconv((0.5, -1.6, 1.36)), eye=vconv((0.52, -1.05, 1.88)), exit=vconv((1.7, -1.5, 0.0)),
    cargo=vconv((0.0, VL + 1.2, 0.0)), wheelbase=float(AXLE_R - AXLE_F), wheel_r=WHEEL_R,
    spawn=[float(VAN_SPAWN[0]), float(VAN_SPAWN[1]), float(_TZ0)], spawn_rot=float(BASE['rot'] + math.pi),
    gate=list(base_local(0.0, -YD / 2)) + [float(_TZ0)], drop=list(base_local(1.5, -5.5)) + [float(_TZ0)])

bpy.data.objects['Base']['tower_data'] = _json.dumps(TD, ensure_ascii=False)
bpy.data.objects['Base']['colliders'] = [v for c_ in BASE['colliders'] for v in c_]

# kolekcja prototypów wyłączona z widoku
lc = bpy.context.view_layer.layer_collection.children['Map01'].children['Prototypes']
lc.exclude = True

# ---- instancery (Geometry Nodes)


def make_instancer(proto_name, data):
    data = [tuple(d) + (0.0,) * (7 - len(d)) for d in data]
    data = np.asarray(data, dtype=np.float64).reshape(-1, 7)
    name = 'Inst_' + proto_name
    me_ = bpy.data.meshes.new(name)
    me_.vertices.add(len(data))
    me_.vertices.foreach_set('co', data[:, :3].astype(np.float32).ravel())
    for k, an in ((3, 'rot'), (4, 'scale'), (5, 'tint'), (6, 'pitch')):
        at = me_.attributes.new(an, 'FLOAT', 'POINT')
        at.data.foreach_set('value', data[:, k].astype(np.float32))
    me_.update()
    ob_ = bpy.data.objects.new(name, me_)
    ob_['proto'] = proto_name
    C_INST.objects.link(ob_)
    ng = bpy.data.node_groups.new('GN_Inst_' + proto_name, 'GeometryNodeTree')
    ng.interface.new_socket('Geometry', in_out='INPUT', socket_type='NodeSocketGeometry')
    ng.interface.new_socket('Geometry', in_out='OUTPUT', socket_type='NodeSocketGeometry')
    nd = ng.nodes
    gi = nd.new('NodeGroupInput')
    go = nd.new('NodeGroupOutput')
    iop = nd.new('GeometryNodeInstanceOnPoints')
    oi = nd.new('GeometryNodeObjectInfo')
    oi.inputs['Object'].default_value = PROTOS[proto_name]
    if 'As Instance' in oi.inputs:
        oi.inputs['As Instance'].default_value = True
    na_r = nd.new('GeometryNodeInputNamedAttribute')
    na_r.data_type = 'FLOAT'
    na_r.inputs['Name'].default_value = 'rot'
    na_s = nd.new('GeometryNodeInputNamedAttribute')
    na_s.data_type = 'FLOAT'
    na_s.inputs['Name'].default_value = 'scale'
    cx_ = nd.new('ShaderNodeCombineXYZ')
    L_ = ng.links
    L_.new(gi.outputs[0], iop.inputs['Points'])
    L_.new(oi.outputs['Geometry'], iop.inputs['Instance'])
    L_.new(na_r.outputs['Attribute'], cx_.inputs['Z'])
    na_p = nd.new('GeometryNodeInputNamedAttribute')
    na_p.data_type = 'FLOAT'
    na_p.inputs['Name'].default_value = 'pitch'
    L_.new(na_p.outputs['Attribute'], cx_.inputs['X'])
    L_.new(cx_.outputs[0], iop.inputs['Rotation'])
    L_.new(na_s.outputs['Attribute'], iop.inputs['Scale'])
    L_.new(iop.outputs['Instances'], go.inputs[0])
    gi.location, oi.location, iop.location, go.location = (-400, 0), (-400, -150), (0, 0), (250, 0)
    mod = ob_.modifiers.new('Instances', 'NODES')
    mod.node_group = ng
    return ob_


for pn, data in inst.items():
    if len(data):
        make_instancer(pn, data)

# ---- światło, niebo, kamera, widok
sun = bpy.data.objects.get('Sun')
if sun is None:
    sd = bpy.data.lights.new('Sun', 'SUN')
    sun = bpy.data.objects.new('Sun', sd)
    bpy.context.scene.collection.objects.link(sun)
sun.data.energy = 4.0
sun.data.angle = math.radians(1.5)
sun.rotation_euler = (math.radians(50), 0, math.radians(35))

world = bpy.context.scene.world or bpy.data.worlds.new('World')
bpy.context.scene.world = world
world.use_nodes = True
bg = next((n_ for n_ in world.node_tree.nodes if n_.type == 'BACKGROUND'), None)
if bg:
    bg.inputs['Color'].default_value = (0.45, 0.62, 0.85, 1)
    bg.inputs['Strength'].default_value = 1.0

cam = bpy.data.objects.get('Camera')
if cam:
    cam.location = (900, -1700, 650)
    cam.rotation_euler = (math.radians(62), 0, math.radians(28))
    cam.data.clip_end = 12000
    cam.data.lens = 28
    bpy.context.scene.camera = cam

for scr in bpy.data.screens:
    for area in scr.areas:
        if area.type == 'VIEW_3D':
            for sp in area.spaces:
                if sp.type == 'VIEW_3D':
                    sp.clip_start = 1.0
                    sp.clip_end = 20000.0

ter['height_min'] = float(H.min())
ter['height_max'] = float(H.max())
print('[map01] gotowe. Wysokosci: %.1f .. %.1f m' % (H.min(), H.max()))
