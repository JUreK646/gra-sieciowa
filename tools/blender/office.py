"""Siedziba operatora: trzy poziomy rozbudowy bazy + plac budowy i ruchome części. Modele powstają w osobnej scenie i kolekcjach.
W żywym Blenderze:  exec(open('/home/jurek/Desktop/gra/tools/blender/office.py').read(), {'CO': ('1', '2', '3', 'czesci')})"""
import json, math, os, random, sys
_ns = {}
exec(compile(open('/home/jurek/Desktop/gra/tools/blender/office_lib.py').read(), 'office_lib.py', 'exec'), _ns)
globals().update({k: v for k, v in _ns.items() if not k.startswith('__')})
CO = globals().get('CO') or ('1', '2', '3', 'czesci')
META_PLIK = PROJECT + '/tools/blender/office_meta.json'
META = json.load(open(META_PLIK)) if os.path.exists(META_PLIK) else {}


class Poziom:
    """zbiera obiekty jednego poziomu, kolizje i punkty dla gry"""

    def __init__(s, nr):
        s.nr = nr; s.c = kolekcja('Biuro %s' % nr); s.g = {}; s.m = dict(kolizje=[], podlogi=[], lampy=[], komputery=[], szyldy=[], drzwi=[], wnetrza=[], przepusty=True)

    def __call__(s, nazwa, cz='meble'):
        if nazwa not in s.g: s.g[nazwa] = (G('B%s %s' % (s.nr, nazwa)), cz)
        return s.g[nazwa][0]

    def K(s, x0, y0, x1, y1, z0=-9, z1=99, brama=0): s.m['kolizje'].append([round(v, 3) for v in (min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1), z0, z1)] + [brama])

    def P(s, x0, y0, x1, y1, z): s.m['podlogi'].append([round(v, 4) for v in (min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1), z)])

    def koniec(s):
        obs = [g.finish(cz, s.c) for g, cz in s.g.values() if g.v]
        if str(s.nr) == '3':   # meble i ściany parteru nie mogą blokować piętra
            for c in s.m['kolizje']:
                if c[4] < -8 and c[5] > 90: c[5] = 3.0
        META[str(s.nr)] = s.m; json.dump(META, open(META_PLIK, 'w'), ensure_ascii=False, indent=0)
        n = {c: sum(len(p.vertices) - 2 for o in obs if o['cz'] == c for p in o.data.polygons) for c in ('bryla', 'meble')}
        print('Biuro', s.nr, 'obiektów', len(obs), 'trójkątów', n)


# ------------------------------------------------------------------ części wspólne
def techniczne(L, sciany=True, sufit=2.72, tyl=2.76):
    """pomieszczenie techniczne = dawny garaż: szafa, rozdzielnica i półka z kablami zostają dokładnie tam, gdzie były"""
    g = L('Pomieszczenie techniczne')
    g.box(-1.555, -2.2, F0 + 1.20, -1.28, -.9, F0 + 1.23, 'B_Fornir')                                        # półka (tu leżą patchcordy)
    for y in (-2.05, -1.05): g.tube([(-1.55, y, F0 + .98), (-1.31, y, F0 + 1.19), (-1.55, y, F0 + 1.195)], .009, 'B_Grafit', 6)
    g.box(-1.53, -2.1, F0 + 1.23, -1.32, -1.75, F0 + 1.45, 'B_Karton', .003); g.box(-1.53, -1.6, F0 + 1.23, -1.33, -1.3, F0 + 1.38, 'B_Karton', .003); g.box(-1.5, -2.1, F0 + 1.45, -1.35, -1.75, F0 + 1.452, 'B_Papier', 0)
    for k in range(5): g.lathe([(.075 + .008 * (k % 2), -.007), (.083 + .008 * (k % 2), 0), (.075 + .008 * (k % 2), .007)], ('B_Niebieski', 'B_Zolty', 'B_Szary')[k % 3], 20, T(-1.42, -1.10, F0 + 1.24 + k * .014), False)
    # regał magazynowy z pojemnikami
    for a in (-1.54, -1.17):
        for b in (-.52, .62): g.box(a - .018, b - .018, F0, a + .018, b + .018, F0 + 1.86, 'B_Niebieski', .003)
    R = random.Random(5)
    for k in range(4):
        z = F0 + .14 + k * .52; g.box(-1.555, -.54, z, -1.155, .64, z + .035, 'B_Stal', .003); y = -.49
        while y < .45 and k < 4:
            w = R.choice((.22, .26, .34)); h = R.uniform(.16, .30) if k < 3 else .2
            g.box(-1.52, y, z + .036, -1.19, y + w - .02, z + .036 + h, R.choice(('B_Karton', 'B_Szary', 'B_Niebieski', 'B_Karton', 'B_Czerwony')), .006); g.box(-1.19, y + .04, z + .06, -1.1885, y + w - .06, z + .12, 'B_Papier', 0); y += w + .01
    L.K(-1.6, -.55, -1.14, .66)
    # koryto kablowe pod sufitem nad szafą + zejście, świetlówki LED, gaśnica, tabliczki
    zk = sufit - .22
    for x in (.86, 1.36): g.box(x - .008, -.10, zk, x + .008, tyl - .02, zk + .06, 'B_Stal', .002)
    for k in range(12): g.box(.86, -.05 + k * .235, zk, 1.36, -.02 + k * .235, zk + .012, 'B_Stal', .001)
    for y in (.4, 1.9): [g.tube([(x, y, zk), (x, y, sufit)], .005, 'B_Stal', 6) for x in (.86, 1.36)]
    for k in range(7): g.tube([(.98 + k * .045, -.05, zk + .024), (.98 + k * .045, 1.2, zk + .026), (.98 + k * .045, 2.0, zk + .024), (.98 + k * .04, 2.35, zk - .04), (.98 + k * .04, 2.45, 2.13)], .009, ('B_Czarny', 'B_Niebieski', 'B_Szary', 'B_Zolty')[k % 4], 6)
    for y in (-1.2, 1.1): g.box(-.62, y - .045, sufit - .055, .62, y + .045, sufit - .006, 'B_Bialy', .008); g.box(-.60, y - .035, sufit - .060, .60, y + .035, sufit - .054, 'B_LED', 0)
    gasnica(g, T(1.44, -2.25, F0 + .75) @ RZ(-90)); g.box(1.545, -2.35, F0 + 1.45, 1.558, -2.15, F0 + 1.65, 'B_Czerwony', .002); gniazdko(g, T(1.555, .95, F0 + .35) @ RZ(-90), 3)
    # prowadnice bramy segmentowej
    for q in (-1, 1): g.tube([(q * 1.47, -2.68, F0), (q * 1.47, -2.68, 2.18), (q * 1.47, -2.62, 2.33), (q * 1.47, -2.48, 2.39), (q * 1.47, -.45, 2.40)], .018, 'B_Stal', 6); g.box(q * 1.47 - .008, -.6, 2.40, q * 1.47 + .008, -.57, sufit, 'B_Stal', .001)
    g.cyl(0, 0, -1.45, .045, 2.9, 'B_Stal', 14, .002, T(0, -2.60, 2.47) @ RY(90)); g.box(-.16, -.95, 2.42, .16, -.55, 2.56, 'B_Bialy', .02); g.box(-.012, -2.55, 2.45, .012, -.75, 2.48, 'B_Stal', .002)
    L.K(.72, 1.72, 1.6, 2.8, -9, 2.9)       # szafa


def sufit_kaseton(g, x0, y0, x1, y1, z, nx, ny, led=(), m='B_Sufit'):
    """sufit podwieszany: ruszt + panele LED w wybranych polach"""
    sx, sy = (x1 - x0) / nx, (y1 - y0) / ny
    for k in range(1, nx): g.box(x0 + k * sx - .012, y0, z - .004, x0 + k * sx + .012, y1, z + .002, 'B_Bialy', 0)
    for k in range(1, ny): g.box(x0, y0 + k * sy - .012, z - .0045, x1, y0 + k * sy + .012, z + .002, 'B_Bialy', 0)
    for i, j in led: panel_led(g, x0 + (i + .5) * sx, y0 + (j + .5) * sy, z - .002, sx - .03, sy - .03)


def obrobka(g, pts, z, w=.30, h=.045, m='B_Grafit', wys=.03):
    """obróbka blacharska attyki wzdłuż zamkniętej łamanej (lico zewnętrzne, przeciwnie do zegara)"""
    n = len(pts)
    for k in range(n):
        p, q = Vector((*pts[k], 0)), Vector((*pts[(k + 1) % n], 0)); d = (q - p); L_ = d.length; a = math.degrees(math.atan2(d.y, d.x)); g.box(-wys, -wys, z - .06, L_ + wys, -wys + .012, z + h, m, .002, T(p.x, p.y) @ RZ(a)); g.box(-wys, -wys, z, L_ + wys, w - wys, z + h, m, .003, T(p.x, p.y) @ RZ(a))


def rura_spust(g, x, y, z0, z1, m='B_Grafit', k=(0, -1)):
    g.tube([(x, y, z1), (x, y, z0 + .18), (x + k[0] * .06, y + k[1] * .06, z0 + .06), (x + k[0] * .14, y + k[1] * .14, z0 + .03)], .042, m, 14)
    for z in (z0 + .5, (z0 + z1) / 2, z1 - .4): g.lathe([(.043, -.012), (.050, -.010), (.050, .010), (.043, .012)], 'B_Stal', 14, T(x, y, z), False)


def chodnik(g, x0, y0, x1, y1, m='B_Beton', s=.60, z=.085):
    nx, ny = max(1, round((x1 - x0) / s)), max(1, round((y1 - y0) / s)); a, b = (x1 - x0) / nx, (y1 - y0) / ny
    for i in range(nx):
        for j in range(ny): g.box(x0 + i * a + .004, y0 + j * b + .004, -.05, x0 + (i + 1) * a - .004, y0 + (j + 1) * b - .004, z, m, .006)


def kinkiet(g, M):
    o = g.M; g.M = o @ M; g.box(-.045, -.09, -.11, .045, 0, .11, 'B_Grafit', .006); g.box(-.035, -.080, .1105, .035, -.012, .1115, 'B_LEDcieply', 0); g.box(-.035, -.080, -.1115, .035, -.012, -.1105, 'B_LEDcieply', 0); g.M = o


def kamera(g, M): g.lathe([(.055, 0), (.055, -.035), (.048, -.045)], 'B_Bialy', 18, M, False); g.lathe([(.046, -.045), (.038, -.075), (.001, -.088)], 'B_Czarny', 18, M, False)


def komoda(g, M, n=3, w=.68, h=.885, d=.41, m='B_Fornir', fr='B_Bialy'):
    """niska zabudowa: tył w y = 0, przód -Y, środek w x = 0"""
    o = g.M; g.M = o @ M; x0 = -n * w / 2
    for k in range(n):
        x = x0 + k * w; g.box(x, -d, .06, x + w, 0, h - .025, m, .003)
        for q in (0, 1): g.box(x + .006 + q * w / 2, -d - .018, .075, x + w / 2 - .004 + q * w / 2, -d, h - .04, fr, .003); g.box(x + w / 2 + (-.045 if q == 0 else .025), -d - .032, h - .19, x + w / 2 + (-.025 if q == 0 else .045), -d - .018, h - .07, 'B_Alu', .002)
    g.box(x0 - .01, -d - .025, h - .025, -x0 + .01, 0, h, m, .004); g.box(x0 + .02, -d + .04, 0, -x0 - .02, -.01, .06, 'B_Czarny', 0); g.M = o


def polac(g, p0, u, v, W_, L_, ukryte=lambda p: False, sx=.30, sy=.33, seed=1):
    """połać z płaskiej dachówki (każda osobno, na zakład); p0 = lewy dolny róg okapu, u wzdłuż okapu, v w górę połaci"""
    R = random.Random(seed); u, v = Vector(u).normalized(), Vector(v).normalized(); n = u.cross(v); p0 = Vector(p0); nx, ny = round(W_ / sx), math.ceil(L_ / sy); sx, sy = W_ / nx, L_ / ny; M = Matrix(((u.x, v.x, n.x, p0.x), (u.y, v.y, n.y, p0.y), (u.z, v.z, n.z, p0.z), (0, 0, 0, 1)))
    for j in range(ny):
        xs = [0] + [min(max((k + (.5 if j % 2 else 0)) * sx, 0), W_) for k in range(nx + 1)] + [W_]
        for a, b in zip(xs, xs[1:]):
            if b - a < .02 or ukryte(p0 + u * (a + b) / 2 + v * (j + .5) * sy): continue
            y0, y1 = j * sy - .015, (j + 1) * sy + .03; h0, h1 = .062 + R.uniform(-.003, .003), .022; a += .003; b -= .003
            g.add([(a, y0, h0 - .034), (b, y0, h0 - .034), (b, y0, h0), (a, y0, h0), (a, y1, h1), (b, y1, h1), (a, y1, 0), (b, y1, 0)], [(0, 1, 2, 3), (3, 2, 5, 4), (0, 3, 4, 6), (1, 7, 5, 2)], 'B_Dachowka' if R.random() < .6 else 'B_DachowkaB', M=M)


def gasiory(g, p, q, k=.36):
    p, q = Vector(p), Vector(q); d = q - p; n = max(1, round(d.length / k)); d /= n; a = math.degrees(math.atan2(d.y, d.x))
    for i in range(n): c = p + d * i; g.lathe([(.105, -.02), (.112, .0), (.100, d.length - .005)], 'B_Dachowka', 14, T(*c) @ RZ(a) @ RY(90), True)


def rynna(g, p, q, m='B_Grafit'):
    """półokrągła rynna z hakami; p→q, budynek po lewej"""
    p, q = Vector(p), Vector(q); d = q - p; L_ = d.length; a = math.degrees(math.atan2(d.y, d.x)); M = T(*p) @ RZ(a); r = .062; n = 9; v = []
    for x in (0, L_): v += [(x, -r * math.cos(math.pi * k / n), -r * math.sin(math.pi * k / n)) for k in range(n + 1)]
    g.add(v, [(k + 1, k, n + 1 + k, n + 2 + k) for k in range(n)] + [(k, k + 1, n + 2 + k, n + 1 + k) for k in range(n)], m, M=M)
    for x in (0, L_): g.lathe([(r, 0), (r, .004)], m, 18, M @ T(x - .002) @ RY(90) @ Matrix.Diagonal((1, 1, 1, 1))) if 0 else g.add([(x, 0, 0)] + [(x, -r * math.cos(math.pi * k / n), -r * math.sin(math.pi * k / n)) for k in range(n + 1)], [tuple(range(1, n + 2)), tuple(range(1, n + 2))[::-1]], m, M=M)
    g.tube([tuple(M @ Vector((0, -r, 0))), tuple(M @ Vector((L_, -r, 0)))], .008, m, 6)


def szklana(g, p, q, z0, z1, slupki=0, m='B_Grafit'):
    """ścianka szklana / balustrada od p do q"""
    d = Vector((q[0] - p[0], q[1] - p[1], 0)); L_ = d.length; M = T(p[0], p[1], 0) @ RZ(math.degrees(math.atan2(d.y, d.x))); g.box(0, -.022, z0, L_, .022, z0 + .05, m, .003, M); g.box(0, -.022, z1 - .045, L_, .022, z1, m, .004, M)
    for k in range(slupki + 1): x = L_ * k / max(1, slupki); g.box(min(max(x - .02, 0), L_ - .04), -.02, z0, min(max(x + .02, .04), L_), .02, z1, m, .003, M)
    g.add([(.02, 0, z0 + .04), (L_ - .02, 0, z0 + .04), (L_ - .02, 0, z1 - .04), (.02, 0, z1 - .04)], [(0, 1, 2, 3)], 'B_Szklo', M=M)


def lada(g, M, w=1.9, d=.72, h=1.08):
    """lada obsługi klienta: klient od -Y, pracownik od +Y"""
    o = g.M; g.M = o @ M; lamele(g, -w / 2 + .03, w / 2 - .03, .10, h - .04, -d / 2 + .07, .06, .036, .03, 'B_Lamela', 'B_Czarny'); g.box(-w / 2 + .03, -d / 2 + .07, .0, w / 2 - .03, -d / 2 + .11, h - .04, 'B_Bialy', .002); g.box(-w / 2 + .06, -d / 2 + .08, .0, w / 2 - .06, -d / 2 + .10, .09, 'B_Czarny', 0)
    for q in (-1, 1): g.box(q * w / 2, -d / 2 + .02, 0, q * (w / 2 - .035), d / 2, h - .035, 'B_Bialy', .004)
    g.box(-w / 2 - .02, -d / 2, h - .035, w / 2 + .02, -d / 2 + .32, h, 'B_Fornir', .005); g.box(-w / 2 + .035, -d / 2 + .11, .725, w / 2 - .035, d / 2 + .02, .75, 'B_Bialy', .003); g.box(-w / 2 + .05, -d / 2 + .072, h - .055, w / 2 - .05, -d / 2 + .080, h - .042, 'B_LEDcieply', 0)
    monitor(g, T(-.25, -.02, .75) @ RZ(180), 'poczta', .50, .30); g.box(-.42, .10, .75, .02, .25, .762, 'B_Czarny', .003); g.box(.35, -.02, .75, .56, .28, .765, 'B_Papier', .001); g.box(.30, -d / 2 + .05, h, .40, -d / 2 + .09, h + .14, 'B_Szklo', 0); g.img('plakat_oferta', .10, .14, T(.35, -d / 2 + .049, h + .07)); roslina_mala(g, T(w / 2 - .18, -d / 2 + .16, h), .23)
    g.box(-w / 2 + .10, .0, .02, -w / 2 + .50, .30, .70, 'B_Bialy', .004); g.M = o


def stol(g, M, w=2.0, d=1.0, h=.74, blat='B_Fornir', nogi='B_Czarny'):
    o = g.M; g.M = o @ M; g.miekki(-w / 2, -d / 2, h - .036, w / 2, d / 2, h, .017, blat, 2)
    for q in (-1, 1): g.tube([(q * (w / 2 - .16), -d / 2 + .10, .012), (q * (w / 2 - .30), -d / 2 + .22, h - .04), (q * (w / 2 - .30), d / 2 - .22, h - .04), (q * (w / 2 - .16), d / 2 - .10, .012)], .021, nogi, 10)
    g.box(-w / 2 + .3, -.03, h - .075, w / 2 - .3, .03, h - .036, nogi, .004); g.M = o


def drzwi_wew(g, x0, x1, y0, y1, z0=F0, h=2.10, m='B_Bialy'):
    """ościeżnica w ścianie między x0 a x1, otwór y0..y1"""
    for a, b in ((y0 - .035, y0 + .005), (y1 - .005, y1 + .035)): g.box(x0 - .015, a, z0, x1 + .015, b, z0 + h + .035, m, .003)   # 5 mm w świetle otworu: nie leży w płaszczyźnie muru
    g.box(x0 - .015, y0 - .035, z0 + h - .005, x1 + .015, y1 + .035, z0 + h + .035, m, .003); g.box(x0, y0, z0 + .001, x1, y1, z0 + .006, 'B_Alu', .001)


def wejscie(L, g, x0, x1, dx, y, h=2.35):
    """witryna x0..x1 z drzwiami przesuwnymi na końcu (dx = początek drzwi); y = lico ściany"""
    n = max(1, round((dx - x0) / .9)); okno(g, T(x0, y + .08, F0), dx - x0, h, n, klamka=False, par=False); g.box(x0, y + .03, F0 + h - .06, x1, y + .20, F0 + h, 'B_Grafit', .004); g.box(x1 - .04, y + .04, F0, x1, y + .16, F0 + h - .05, 'B_Grafit', .004)
    g.box(dx, y + .02, .10, x1, y + .20, .124, 'B_Alu', .002); g.box(dx - .15, y + .15, F0 + h - .11, x1 + .05, y + .23, F0 + h, 'B_Alu', .006); g.box((dx + x1) / 2 - .1, y + .21, F0 + h - .08, (dx + x1) / 2 + .1, y + .24, F0 + h - .04, 'B_Czarny', .003); g.img('bok', .24, .36, T(dx - .42, y + .072, 1.45))
    a, b = dx + .12, x1 - .07; g.box(a, y - .60, .085, b, y - .08, .095, 'B_CzarnyMat', .003); [g.box(a + .02, y - .58 + k * .04, .095, b - .02, y - .565 + k * .04, .100, 'B_Alu', .001) for k in range(12)]
    L.m['drzwi'].append([dx, y + .16, .125, x1 - dx + .01, -1])


def brama_osciez(g, Y0):
    for q in (-1, 1): g.box(q * 1.42, Y0 - .012, .10, q * 1.47, Y0 + .02, 2.37, 'B_Grafit', .003)
    g.box(-1.47, Y0 - .012, 2.32, 1.47, Y0 + .02, 2.38, 'B_Grafit', .003); g.box(-1.42, Y0, .09, 1.42, Y0 + .2, .121, 'B_Stal', .002)


# ================================================================== POZIOM 1: pawilon biurowy
def poziom1():
    L = Poziom(1); X0, X1, Y0, Y1, H, S = -5.30, 1.78, -2.92, 2.98, 3.22, 2.72
    g = L('Bryła', 'bryla')
    g.plate([(X0 - .03, Y0 - .03, X1 + .03, Y1 + .03)], [], .70, 'B_Beton', M=T(0, 0, -.60))
    g.plate([(-5.12, -2.80, -1.63, 2.78)], [], .02, 'B_Dab', M=T(0, 0, .10)); g.plate([(-1.63, -2.90, 1.58, 2.78)], [], .02, 'B_Epoksyd', M=T(0, 0, .10))
    W = 'B_GrafitPanel'; w = 'B_Sciana'
    g.wall((X0, Y0), (X1, Y0), .10, H, .20, [(.43, .12, 3.35, 2.47), (3.88, .12, 6.72, 2.32)], W, w, 'B_Grafit')
    g.wall((X1, Y0), (X1, Y1), .10, H, .22, [], W, w)
    g.wall((X1, Y1), (-1.63, Y1), .10, H, .22, [], W, w); g.wall((-1.63, Y1), (X0, Y1), .10, H, .22, [(1.07, 1.28, 3.07, 2.30)], W, 'B_ScianaZiel', 'B_Bialy')
    g.wall((X0, Y1), (X0, Y0), .10, H, .20, [(2.08, .95, 4.28, 2.32)], W, w, 'B_Bialy')
    g.wall((-1.56, -2.72), (-1.56, 2.76), .10, S + .05, .14, [(3.62, .12, 4.62, 2.22)], w, w, 'B_Bialy')
    g.plate([(-5.15, -2.75, 1.60, 2.80)], [], .08, 'B_Membrana', 'B_Sufit', M=T(0, 0, S)); g.plate([(X0 + .19, Y0 + .19, X1 - .20, Y1 - .20)], [], .04, 'B_Membrana', M=T(0, 0, 3.00))
    g = L('Elewacja')
    for x in (-5.285, 1.765): [g.box(x - .03, y - .03, .10, x + .03, y + .03, H, 'B_Grafit', .004) for y in (Y0 + .015, Y1 - .015)]
    for k in range(1, 6): g.box(X1, Y0 + k * .983 - .018, .13, X1 + .014, Y0 + k * .983 + .018, H - .06, 'B_Grafit', .003); g.box(X0 - .014, Y0 + k * .983 - .018, .13, X0, Y0 + k * .983 + .018, .94 if 1 < k < 5 else H - .06, 'B_Grafit', .003)
    for k in range(1, 7): x = X0 + k * 1.011; g.box(x - .018, Y1, .13, x + .018, Y1 + .014, H - .06 if not -4.75 < x < -2.65 else 1.25, 'B_Grafit', .003)
    for z in (2.62,): g.box(X1, Y0, z, X1 + .01, Y1, z + .02, 'B_Grafit', .002)
    obrobka(g, [(X0, Y0), (X1, Y0), (X1, Y1), (X0, Y1)], H); rura_spust(g, X1 + .07, Y1 - .25, 0, H - .1, k=(1, 0))
    # drewniany portal nad wejściem i witryną
    y1, y2 = Y0 + .01, Y0 - .62
    for x in (-5.02, -1.90): g.box(x - .045, y2, .02, x + .045, y1, 2.72, 'B_Grafit', .004)
    g.box(-5.065, y2, 2.63, -1.855, y1, 2.74, 'B_Grafit', .004); n = 30
    for k in range(n): x = -4.96 + 3.02 * (k + .5) / n; g.box(x - .032, y2 + .02, 2.605, x + .032, y1, 2.63, 'B_Lamela', .003)
    for q, x in ((1, -4.975), (-1, -1.945)): [g.box(x, y2 + .03 + k * .072, .03, x + q * .024, y2 + .085 + k * .072, 2.605, 'B_Lamela', .003) for k in range(8)]
    for x in (-4.4, -3.5, -2.55): oczko(g, x, -3.25, 2.604)
    # witryna: dwie stałe tafle, trzecia = drzwi przesuwne (część ruchoma)
    okno(g, T(-4.87, Y0 + .08, .12), 1.77, 2.35, 2, klamka=False, par=False); g.box(-4.87, Y0 + .03, 2.41, -1.95, Y0 + .20, 2.47, 'B_Grafit', .004); g.box(-1.99, Y0 + .04, .12, -1.95, Y0 + .16, 2.42, 'B_Grafit', .004)
    g.box(-3.10, Y0 + .02, .10, -1.95, Y0 + .20, .124, 'B_Alu', .002); g.box(-3.25, Y0 + .15, 2.36, -1.90, Y0 + .23, 2.47, 'B_Alu', .006); g.box(-2.62, Y0 + .21, 2.39, -2.42, Y0 + .24, 2.43, 'B_Czarny', .003)
    g.img('bok', .24, .36, T(-3.98 + .40, Y0 + .072, 1.45))
    okno(g, T(-4.70, Y1 - .10, 1.28) @ Matrix.Diagonal((1, -1, 1, 1)), 2.0, 1.02, 2, par=False); g.box(-4.72, 2.62, 1.25, -2.68, 2.80, 1.28, 'B_Bialy', .005)
    okno(g, T(X0 + .10, .90, .95) @ RZ(-90), 2.2, 1.37, 3)
    # drzwi garażowe – ościeże, kinkiety, numer; klimatyzator, skrzynka, kamera, wycieraczka
    for q in (-1, 1): g.box(q * 1.42, Y0 - .012, .10, q * 1.47, Y0 + .02, 2.37, 'B_Grafit', .003)
    g.box(-1.47, Y0 - .012, 2.32, 1.47, Y0 + .02, 2.38, 'B_Grafit', .003); kinkiet(g, T(1.62, Y0, 2.05)); kinkiet(g, T(-1.66, Y0, 2.05)); g.box(-1.42, Y0, .09, 1.42, Y0 + .2, .121, 'B_Stal', .002)
    for q in (.45, 1.15): g.box(X1, 1.82 + q - .72, 1.42, X1 + .42, 1.86 + q - .72, 1.46, 'B_Stal', .003)
    klima_zew(g, T(X1 + .06, 1.90, 1.46) @ RZ(90)); g.tube([(X1 + .1, 2.24, 1.75), (X1 + .04, 2.42, 1.75), (X1 + .04, 2.42, 2.4), (X1 - .02, 2.42, 2.45)], .022, 'B_Bialy', 8)
    kamera(g, T(-1.78, Y0 - .10, 2.97)); g.box(-1.80, Y0 - .16, 2.965, -1.76, Y0, 2.985, 'B_Bialy', .003)
    g.box(-2.98, Y0 - .55, .085, -2.02, Y0 - .06, .095, 'B_CzarnyMat', .003); [g.box(-2.96, Y0 - .53 + k * .04, .095, -2.04, Y0 - .515 + k * .04, .100, 'B_Alu', .001) for k in range(12)]
    # dach: kominki, wyłaz, maszt z anteną GPS i radiolinią zapasową
    for x, y in ((-3.6, 1.6), (.4, -1.2)): g.cyl(x, y, 3.04, .055, .32, 'B_SzaryCiemny', 16); g.cyl(x, y, 3.34, .085, .05, 'B_SzaryCiemny', 16)
    g.box(-1.0, .6, 3.04, -.1, 1.5, 3.20, 'B_Bialy', .01); g.box(-.95, .65, 3.20, -.15, 1.45, 3.26, 'B_Szklo', 0); g.tube([(1.4, 2.5, 3.04), (1.4, 2.5, 4.7)], .024, 'B_Stal', 10); g.lathe([(.04, 0), (.045, .02), (.035, .09), (.001, .11)], 'B_Bialy', 16, T(1.4, 2.5, 4.7)); g.box(1.25, 2.35, 3.04, 1.55, 2.65, 3.09, 'B_Beton', .006)
    g = L('Teren'); chodnik(g, -5.0, -4.75, -1.86, -2.96); chodnik(g, -1.45, -4.15, 1.45, -2.96); donica_zew(g, -5.05, -5.35, -3.55, -4.90, .46, 3); L.K(-5.05, -5.35, -3.55, -4.90)
    # --- wnętrze
    g = L('Sufit i listwy'); sufit_kaseton(g, -5.10, -2.72, -1.70, 2.76, S, 6, 9, ((1, 1), (4, 1), (1, 4), (4, 4), (1, 7), (4, 7)))
    listwa(g, [(-1.70, -2.72), (-1.70, .88)]); listwa(g, [(-1.70, 1.92), (-1.70, 2.76), (-5.10, 2.76), (-5.10, -2.72)])
    for y in (.90, 1.90): g.box(-1.715, y - .035 if y < 1 else y - .005, .12, -1.545, y + .005 if y < 1 else y + .035, 2.255, 'B_Bialy', .003)
    g.box(-1.715, .865, 2.215, -1.545, 1.935, 2.255, 'B_Bialy', .003); g.box(-1.70, .9, .121, -1.56, 1.9, .126, 'B_Alu', .001)
    g = L('Biurko szefa')
    stanowisko(g, T(-4.05, 2.32, F0), 'mapa', 'poczta', 1.8, .8); krzeslo(g, T(-4.0, 1.56, F0) @ RZ(190), 'B_TkaninaSzara'); L.m['komputery'].append([-4.05, 2.35, F0 + 1.05]); L.K(-4.96, 1.92, -3.14, 2.76); L.K(-4.22, 1.36, -3.80, 1.74)
    g.box(-5.0, .55, .1205, -3.05, 2.0, .128, 'B_TkaninaSzara', .003)
    g = L('Drugie biurko'); stanowisko(g, T(-4.68, -.62, F0) @ RZ(90), 'wykres', None, 1.4, .72, laptop=True); krzeslo(g, T(-3.98, -.66, F0) @ RZ(-82), 'B_TkaninaGranat'); L.K(-5.1, -1.33, -4.30, .09); L.K(-4.2, -.86, -3.80, -.46)
    g = L('Komoda i kawa'); komoda(g, T(-1.705, -.99, F0) @ RZ(-90)); ekspres(g, T(-1.92, -1.68, F0 + .885) @ RZ(-90)); drukarka(g, T(-1.95, -.32, F0 + .885) @ RZ(-90)); roslina_mala(g, T(-1.88, -1.22, F0 + .885), .11)
    for k in range(3): kubek(g, T(-2.0, -1.38 + .10 * k, F0 + .885) @ RZ(40 * k), ('B_Bialy', 'B_Pomarancz', 'B_Niebieski')[k])
    L.K(-2.16, -2.05, -1.7, .05); obraz(g, T(-1.70, -1.0, 1.72) @ RZ(-90), 'mapa_scienna', 1.32, .92, 'B_Orzech')
    g = L('Goście'); sofa(g, T(-4.62, -2.02, F0) @ RZ(90), 1.15, 'B_TkaninaMusz', None, 1); L.K(-5.1, -2.62, -4.2, -1.44); roslina(g, T(-2.02, 2.42, F0), 'monstera', 1.45, 3); L.K(-2.2, 2.2, -1.72, 2.72); wieszak(g, T(-2.62, 2.45, F0)); L.K(-2.75, 2.3, -2.48, 2.6)
    obraz(g, T(-5.10, -2.05, 1.72) @ RZ(90), 'plakat_wieza', .60, .90); zegar(g, T(-1.70, .42, 2.32) @ RZ(-90)); kosz(g, -2.93, 2.15); kosz(g, -5.0, .22)
    klima_wew(g, T(-3.05, 2.76, 2.36)); gniazdko(g, T(-3.0, 2.76, F0 + .32), 2); gniazdko(g, T(-1.70, .62, F0 + 1.05) @ RZ(-90), 1); obraz(g, T(-5.10, 1.62, 1.75) @ RZ(90), 'dyplom', .42, .32, 'B_Mosiadz')
    techniczne(L)
    # --- kolizje i punkty
    L.P(X0, Y0 - .05, X1, Y1, F0); L.P(-5.0, -4.75, -1.86, Y0, .085); L.P(-1.45, -4.15, 1.45, Y0, .085)
    for a in ((X0, Y0, -3.12, Y0 + .2), (-1.95, Y0, -1.42, Y0 + .2), (1.42, Y0, X1, Y0 + .2), (1.56, Y0, X1, Y1), (X0, 2.76, X1, Y1), (X0, Y0, -5.10, Y1), (-1.70, Y0, -1.56, .90), (-1.70, 1.90, -1.56, Y1), (-5.06, y2, -4.95, Y0), (-1.95, y2, -1.85, Y0)): L.K(*a)
    L.K(-1.42, -2.72, 1.42, -2.62, brama=1)
    L.m['drzwi'].append([-3.10, Y0 + .16, .125, 1.16, -1]); L.m['szyldy'].append(dict(p=[-3.46, Y0 - .001, 2.985], rot=0, h=.25, w=3.0, gl=.045)); L.m['lampy'] = [[-3.4, -1.3, 2.4], [-3.4, 1.4, 2.4], [0, 0, 2.4]]
    L.m['wnetrza'] = [[-5.10, -2.72, 1.56, 2.76, F0, S]]; L.koniec()



# ================================================================== POZIOM 2: murowane biuro z dachem dwuspadowym
def poziom2():
    L = Poziom(2); X0, X1, YF, Y0, Y1, WX, H, S = -5.38, 1.78, -4.40, -2.92, 4.60, -1.52, 3.10, 2.80; w = 'B_Sciana'; t, c = 'B_Tynk', 'B_Cegla'
    g = L('Bryła', 'bryla')
    g.plate([(X0 - .03, Y0 - .03, X1 + .03, Y1 + .03), (X0 - .03, YF - .03, WX + .03, Y0)], [], .70, 'B_Beton', M=T(0, 0, -.60))
    g.plate([(-5.20, -4.22, -1.68, -1.70)], [], .02, 'B_Gres', M=T(0, 0, .10)); g.plate([(-5.20, -1.70, -1.63, 4.42), (-1.63, 2.88, 1.58, 4.42)], [], .02, 'B_Dab', M=T(0, 0, .10)); g.plate([(-1.63, -2.90, 1.58, 2.78)], [], .02, 'B_Epoksyd', M=T(0, 0, .10))
    g.wall((X0, YF), (WX, YF), .10, H, .20, [(.48, .12, 3.43, 2.47)], c, w, 'B_Grafit'); g.wall((WX, YF), (WX, Y0), .10, H, .18, [], c, w)
    g.wall((WX, Y0), (X1, Y0), .10, H, .20, [(.10, .12, 2.94, 2.32)], t, w, 'B_Grafit'); g.wall((X1, Y0), (X1, Y1), .10, H, .22, [], t, w)
    g.wall((X1, Y1), (-1.63, Y1), .10, H, .20, [(.55, 1.38, 1.75, 2.30)], t, w, 'B_Bialy'); g.wall((-1.63, Y1), (X0, Y1), .10, H, .20, [(1.35, 1.28, 3.35, 2.40)], t, 'B_ScianaGranat', 'B_Bialy')
    g.wall((X0, Y1), (X0, Y0), .10, H, .20, [(2.70, .95, 4.90, 2.40)], t, w, 'B_Bialy'); g.wall((X0, Y0), (X0, YF), .10, H, .20, [(.32, .60, 1.12, 2.40)], c, w, 'B_Bialy')
    g.wall((-1.56, Y0), (-1.56, 2.90), .10, S + .05, .14, [(3.82, .12, 4.82, 2.22)], w, w, 'B_Bialy'); g.wall((1.56, 2.90), (-1.56, 2.90), .10, S + .05, .14, [], w, w)
    g.plate([(-5.20, -4.22, -1.68, 4.42), (-1.70, -2.75, 1.60, 4.42)], [], .06, 'B_Membrana', 'B_Sufit', M=T(0, 0, S))
    # szczyt frontowy i boczne
    kx = (X0 + WX) / 2; hw = (WX - X0) / 2; tg, tm = math.tan(math.radians(40)), math.tan(math.radians(28)); ym = (Y0 + Y1) / 2; hm = (Y1 - Y0) / 2; zg, zm = H + hw * tg, H + hm * tm
    g.prism([(-hw, 0), (hw, 0), (0, hw * tg)], .20, c, T(kx, YF + .20, H) @ RX(90)); 
    for x, q in ((X1 - .20, 1), (X0, -1)): g.prism([(-hm, 0), (hm, 0), (0, hm * tm)], .20, t, Matrix(((0, 0, 1, x), (1, 0, 0, ym), (0, 1, 0, H), (0, 0, 0, 1))))
    g = L('Dach'); ov, og = .45, .32; Lm = (hm + ov) / math.cos(math.radians(28)); Lg = (hw + ov) / math.cos(math.radians(40)); zmo, zgo = H - ov * tm, H - ov * tg; yk = Y0 + (zg - H) / tm + .05
    zMain = lambda y: H + (hm - abs(y - ym)) * tm
    zGab = lambda x: H + (hw - abs(x - kx)) * tg
    th = .13
    for q in (-1, 1):   # płyty połaci (deskowanie i podbitka)
        e = Vector((0, q * math.cos(math.radians(28)), -math.sin(math.radians(28)))); M = Matrix(((1, 0, 0, X0 - og), (0, -e.y, q * math.sin(math.radians(28)), ym + q * (hm + ov)), (0, -e.z, math.cos(math.radians(28)), zmo), (0, 0, 0, 1)))
        if q > 0: M = M @ T(X1 - X0 + 2 * og) @ Matrix.Diagonal((-1, 1, 1, 1))
        g.box(0, 0, 0, X1 - X0 + 2 * og, Lm + .02, th, 'B_Drewno', .002, M); g.box(-.012, -.02, -.03, .02, Lm + .02, th + .06, 'B_Grafit', .002, M); g.box(X1 - X0 + 2 * og - .02, -.02, -.03, X1 - X0 + 2 * og + .012, Lm + .02, th + .06, 'B_Grafit', .002, M); g.box(0, -.022, -.02, X1 - X0 + 2 * og, 0, th + .01, 'B_Grafit', .002, M)
        n = M.to_3x3() @ Vector((0, 0, 1)); p = M @ Vector((0, 0, th)); polac(g, p, M.to_3x3() @ Vector((1, 0, 0)) if q < 0 else (-1, 0, 0), M.to_3x3() @ Vector((0, 1, 0)), X1 - X0 + 2 * og, Lm, (lambda P: P.y < ym and zGab(P.x) + .2 > zMain(P.y) + .55) if q < 0 else (lambda P: False), seed=3 + q) if q < 0 else polac(g, M @ Vector((0, 0, th)), (-1, 0, 0), M.to_3x3() @ Vector((0, 1, 0)), X1 - X0 + 2 * og, Lm, seed=4)
        a = math.radians(40); M = Matrix(((0, -q * math.cos(a), q * math.sin(a), kx + q * (hw + ov)), (1, 0, 0, YF - og), (0, math.sin(a), math.cos(a), zgo), (0, 0, 0, 1)))
        W_ = yk + .5 - YF + og
        if q < 0: M = M @ T(W_) @ Matrix.Diagonal((-1, 1, 1, 1))
        ax = M.to_3x3() @ Vector((1, 0, 0)); ukr = lambda P: zMain(P.y) + .15 > P.z + .12
        kon = Y0 - ov + .04 - YF + og   # okap krótszego skrzydła kończy się na okapie dachu głównego
        g.box(0 if q > 0 else W_ - kon, 0, 0, kon if q > 0 else W_, Lg + .02, th, 'B_Drewno', .002, M)
        for x in ((-.012, .02) if q > 0 else (W_ - .02, W_ + .012),): g.box(x[0], -.02, -.03, x[1], Lg + .02, th + .06, 'B_Grafit', .002, M)
        g.box(0 if q > 0 else W_ - kon, -.022, -.02, kon if q > 0 else W_, 0, th + .01, 'B_Grafit', .002, M); polac(g, M @ Vector((0, 0, th)), ax, M.to_3x3() @ Vector((0, 1, 0)), W_, Lg, ukr, seed=7 + q)
    zr = zm + th / math.cos(math.radians(28)); gasiory(g, (X0 - og, ym, zr), (X1 + og, ym, zr)); zr2 = zg + th / math.cos(math.radians(40)); gasiory(g, (kx, YF - og, zr2), (kx, yk + .15, zr2))
    rynna(g, (WX + ov + .06, Y0 - ov - .07, zmo + .05), (X1 + og, Y0 - ov - .07, zmo + .05)); rynna(g, (X1 + og, Y1 + ov + .07, zmo + .05), (X0 - og, Y1 + ov + .07, zmo + .05)); rynna(g, (WX + ov + .07, YF - og, zgo + .05), (WX + ov + .07, Y0 - ov, zgo + .05)); rynna(g, (X0 - ov - .07, Y0 - ov, zgo + .05), (X0 - ov - .07, YF - og, zgo + .05))
    g.tube([(X1 + .20, Y0 - ov - .07, zmo), (X1 + .20, Y0 - ov - .07, zmo - .10), (X1 + .07, Y0 + .08, zmo - .50), (X1 + .07, Y0 + .08, .30), (X1 + .15, Y0 + .08, .06)], .04, 'B_Grafit', 12)
    g.box(-.95, 2.0, 3.6, -.35, 2.6, 5.75, 'B_Cegla', .004); g.box(-1.02, 1.93, 5.75, -.28, 2.67, 5.82, 'B_Beton', .008); g.cyl(-.65, 2.3, 5.82, .09, .22, 'B_Doniczka', 16)
    for x in (.45,):   # okno dachowe
        a = math.radians(28); y = -1.1; M = Matrix(((1, 0, 0, x), (0, math.cos(a), -math.sin(a), y), (0, math.sin(a), math.cos(a), zMain(y) + th / math.cos(a)), (0, 0, 0, 1))); g.box(-.42, -.6, 0, .42, .6, .12, 'B_Grafit', .012, M); g.box(-.35, -.53, .12, .35, .53, .122, 'B_SzaryCiemny', 0, M); g.box(-.34, -.52, .125, .34, .52, .127, 'B_Szklo', 0, M)
    g = L('Elewacja'); wejscie(L, g, -4.90, -1.95, -3.10, YF)
    g.box(-5.02, YF - .035, .10, -4.90, YF + .02, 2.60, 'B_Beton', .006); g.box(-1.95, YF - .035, .10, -1.83, YF + .02, 2.60, 'B_Beton', .006); g.box(-5.02, YF - .035, 2.47, -1.83, YF + .02, 2.62, 'B_Beton', .006)
    g.box(-5.10, YF - .95, 2.70, -1.75, YF, 2.80, 'B_Grafit', .006); [g.box(-5.06 + k * .0815, YF - .92, 2.682, -5.01 + k * .0815, YF - .02, 2.70, 'B_Lamela', .003) for k in range(40)]
    for x in (-4.4, -3.4, -2.4): oczko(g, x, YF - .5, 2.681)
    for x in (-4.95, -1.90): g.tube([(x, YF - .88, 2.80), (x, YF, 3.30)], .010, 'B_Stal', 8)
    okno(g, T(-2.98, Y1 - .10, 1.28) @ RZ(180), 2.0, 1.12, 2); okno(g, T(1.23, Y1 - .10, 1.38) @ RZ(180), 1.2, .92, 1); okno(g, T(X0 + .10, 1.90, .95) @ RZ(-90), 2.2, 1.45, 3); okno(g, T(X0 + .10, -3.24, .60) @ RZ(-90), .80, 1.80, 1, klamka=False)
    brama_osciez(g, Y0); kinkiet(g, T(1.62, Y0, 2.05)); kinkiet(g, T(-5.20, YF, 1.95)); kinkiet(g, T(-1.70, YF, 1.95))
    for (a, b, y) in ((WX, X1, Y0),): g.box(1.47, y - .02, .10, X1 + .02, y, .42, 'B_GresCiemny', .003)
    g.box(X1, Y0 - .02, .10, X1 + .02, Y1 + .02, .42, 'B_GresCiemny', .003); g.box(X0 - .02, Y0, .10, X0, Y1 + .02, .42, 'B_GresCiemny', .003); g.box(X0 - .02, Y1, .10, X1 + .02, Y1 + .02, .42, 'B_GresCiemny', .003)
    for q in (.45, 1.15): g.box(X1, 1.82 + q - .72, 1.42, X1 + .42, 1.86 + q - .72, 1.46, 'B_Stal', .003)
    klima_zew(g, T(X1 + .06, 1.90, 1.46) @ RZ(90)); g.tube([(X1 + .1, 2.24, 1.75), (X1 + .04, 2.42, 1.75), (X1 + .04, 2.42, 2.4), (X1 - .02, 2.42, 2.45)], .022, 'B_Bialy', 8); kamera(g, T(-1.62, Y0 - .11, 2.72)); g.box(-1.64, Y0 - .16, 2.715, -1.60, Y0, 2.735, 'B_Bialy', .003)
    g = L('Teren'); chodnik(g, -5.35, -6.55, -1.60, YF - .03, 'B_Kostka', .75); chodnik(g, -1.45, -4.15, 1.45, -2.96); donica_zew(g, -5.30, -7.10, -3.70, -6.60, .46, 3); donica_zew(g, -1.42, -4.36, -1.0, -3.2, .5, 9); L.K(-5.30, -7.10, -3.70, -6.60); L.K(-1.42, -4.36, -1.0, -3.2)
    for x in (-5.15,): g.cyl(x, -4.75, .08, .12, .82, 'B_Grafit', 20, .01); g.cyl(x, -4.75, .90, .125, .03, 'B_Alu', 20, .004); L.K(x - .13, -4.88, x + .13, -4.62)
    # --- wnętrze
    g = L('Sufit i listwy'); sufit_kaseton(g, -5.18, -1.70, -1.70, 4.40, S, 6, 10, ((1, 1), (4, 1), (1, 4), (4, 4), (1, 7), (4, 7), (1, 9), (4, 9))); sufit_kaseton(g, -1.70, 2.90, 1.56, 4.40, S, 5, 2, ((1, 0), (3, 0)))
    for x in (-4.6, -3.45, -2.3):
        for y in (-3.7, -2.6): oczko(g, x, y, S - .001, .055)
    listwa(g, [(-1.70, -4.20), (-1.70, .88)]); listwa(g, [(-1.70, 1.92), (-1.70, 2.90), (1.56, 2.90)][::1]); listwa(g, [(1.56, 4.40), (-5.18, 4.40), (-5.18, -4.20)]); drzwi_wew(g, -1.70, -1.56, .90, 1.90); g.box(-5.18, -1.71, .1201, -1.70, -1.69, .1225, 'B_Alu', 0)
    g = L('Salon klienta'); lada(g, T(-4.17, -1.95, F0), 1.9); krzeslo(g, T(-4.35, -1.15, F0) @ RZ(8), 'B_TkaninaGranat'); L.K(-5.18, -2.33, -3.20, -1.57); L.K(-4.55, -1.35, -4.15, -.95); krzeslo_gosc(g, T(-4.72, -3.72, F0) @ RZ(105)); krzeslo_gosc(g, T(-4.70, -2.85, F0) @ RZ(75)); L.K(-5.0, -4.0, -4.45, -2.6); roslina(g, T(-2.02, -2.35, F0), 'palma', 2.0, 5); L.K(-2.2, -2.55, -1.75, -2.15)
    tv(g, T(-1.70, -3.45, 1.70) @ RZ(-90), 'tv', 1.0, .57); obraz(g, T(-5.18, -2.0, 1.75) @ RZ(90), 'plakat_oferta', .60, .85); stolik(g, T(-3.9, -3.3, F0), .30); L.K(-4.18, -3.58, -3.62, -3.02)
    for x in (-4.75, -4.17, -3.59): lampa_wisz(g, x, -1.95, S, 2.05, .13, 'B_Mosiadz')
    g = L('Biuro i narada'); stol(g, T(-4.10, .85, F0), 1.5, .85, blat='B_Fornir'); L.K(-4.9, .38, -3.32, 1.32)
    for x, y, a in ((-4.45, .20, 180), (-3.72, .22, 172), (-4.47, 1.50, 5), (-3.74, 1.52, -6)): krzeslo_gosc(g, T(x, y, F0) @ RZ(a), 'B_TkaninaSzara' if x < -4 else 'B_TkaninaMusz')
    lampa_wisz(g, -4.10, .85, S, 1.75, .24, 'B_Czarny'); g.box(-4.45, .62, F0 + .741, -4.24, .92, F0 + .745, 'B_Papier', 0); g.box(-4.0, .70, F0 + .741, -3.67, .94, F0 + .757, 'B_Alu', .004, None); roslina_mala(g, T(-4.1, 1.05, F0 + .74), .61); g.box(-4.95, -.05, .1205, -3.25, 1.85, .127, 'B_TkaninaSzara', .003)
    komoda(g, T(-1.705, -.62, F0) @ RZ(-90), 3); drukarka(g, T(-1.95, -.05, F0 + .885) @ RZ(-90)); roslina_mala(g, T(-1.9, -1.4, F0 + .885), .31); L.K(-2.16, -1.66, -1.7, .42); obraz(g, T(-1.70, -.75, 1.78) @ RZ(-90), 'mapa_scienna', 1.5, 1.05, 'B_Orzech'); regal(g, T(-1.885, 2.38, F0) @ RZ(-90), .80, 2.0, .34, 5, zawartosc='mix', drzwi=1, seed=4); L.K(-2.07, 1.97, -1.7, 2.79)
    g = L('Biurko szefa'); stanowisko(g, T(-4.05, 3.94, F0), 'mapa', 'wykres', 1.9, .82, 'B_Orzech'); krzeslo(g, T(-4.02, 3.16, F0) @ RZ(186), 'B_Skora'); L.m['komputery'].append([-4.05, 3.97, F0 + 1.05]); L.K(-5.02, 3.52, -3.08, 4.40); L.K(-4.22, 2.98, -3.82, 3.34); g.box(-5.05, 2.35, .1205, -3.0, 3.85, .128, 'B_TkaninaGranat', .003)
    roslina(g, T(-2.62, 4.08, F0), 'monstera', 1.55, 3); L.K(-2.82, 3.88, -2.42, 4.3); obraz(g, T(-5.18, 3.2, 1.72) @ RZ(90), 'plakat_swiatlowod', .60, .85); obraz(g, T(-2.35, 4.40, 1.85) @ RZ(0), 'dyplom', .42, .32, 'B_Mosiadz'); zegar(g, T(-1.70, .42, 2.35) @ RZ(-90)); klima_wew(g, T(-5.18, -.55, 2.42) @ RZ(90)); wieszak(g, T(-4.93, 2.25, F0)); L.K(-5.1, 2.1, -4.78, 2.4); kosz(g, -2.92, 3.62)
    g = L('Kuchnia'); kuchnia(g, T(.28, 4.40, F0), 4); L.K(-.93, 3.78, 1.56, 4.40); g.box(.98, 3.76, F0, 1.555, 4.40, F0 + 1.85, 'B_Alu', .012); g.box(.978, 3.745, F0 + .68, 1.557, 3.76, F0 + .69, 'B_Czarny', 0); [g.box(1.03, 3.715, a, 1.05, 3.745, b, 'B_Czarny', .004) for a, b in ((F0 + .35, F0 + .62), (F0 + .75, F0 + 1.15))]; obraz(g, T(.1, 2.90, 1.65) @ RZ(180), 'tablica', 1.4, .85, 'B_Alu'); lampa_wisz(g, -.2, 3.45, S, 2.05, .14, 'B_Mosiadz'); dystrybutor(g, T(-1.35, 4.20, F0)); L.K(-1.52, 4.0, -1.18, 4.4)
    techniczne(L, sufit=S)
    L.P(X0, YF, X1, Y1, F0); L.P(-5.35, -6.55, -1.60, YF, .085); L.P(-1.45, -4.15, 1.45, Y0, .085)
    for a in ((X0, YF, -3.12, YF + .2), (-1.95, YF, WX, YF + .2), (-1.70, YF, WX, Y0), (WX, Y0, -1.42, Y0 + .2), (1.42, Y0, X1, Y0 + .2), (1.56, Y0, X1, Y1), (X0, 4.40, X1, Y1), (X0, YF, -5.18, Y1), (-1.70, Y0, -1.56, .90), (-1.70, 1.90, -1.56, 2.90), (-1.70, 2.76, 1.6, 2.90)): L.K(*a)
    L.K(-1.42, -2.72, 1.42, -2.62, brama=1); L.m['szyldy'].append(dict(p=[kx, YF - .001, 3.50], rot=0, h=.27, w=2.35, gl=.045)); L.m['lampy'] = [[-3.45, -3.0, 2.5], [-3.45, .85, 2.5], [-3.6, 3.2, 2.5], [0, 3.6, 2.5], [0, 0, 2.4]]
    L.m['wnetrza'] = [[-5.18, -4.20, 1.56, 4.40, F0, S]]; L.koniec()


def kuchnia(g, M, n=4, w=.60):
    """ciąg kuchenny: tył y = 0, przód -Y, od środka w obie strony; lodówka osobno po prawej"""
    o = g.M; g.M = o @ M; x0 = -n * w / 2 - 0; 
    g.box(x0, -.54, .09, x0 + (n - 1) * w + .10, -.0, .86, 'B_Bialy', .002); g.box(x0 + .02, -.50, 0, x0 + (n - 1) * w + .08, -.05, .09, 'B_Czarny', 0); W_ = (n - 1) * w + .10; s = W_ / (n - 1)
    for k in range(n - 1): g.box(x0 + k * s + .003, -.56, .10, x0 + (k + 1) * s - .003, -.54, .855, 'B_ScianaZiel', .003); g.box(x0 + k * s + s / 2 - .09, -.585, .78, x0 + k * s + s / 2 + .09, -.56, .795, 'B_Mosiadz', .004); g.box(x0 + k * s + .003, -.335, 1.42, x0 + (k + 1) * s - .003, -.0, 2.05, 'B_Fornir', .003)
    g.box(x0 - .01, -.60, .86, x0 + W_, 0, .895, 'B_GresCiemny', .004); g.box(x0, -.012, .895, x0 + W_, -.001, 1.42, 'B_Gres', 0); g.box(x0 + .05, -.30, 1.408, x0 + W_ - .05, -.27, 1.42, 'B_LEDcieply', 0)
    g.box(x0 + s * 1.5 - .22, -.50, .80, x0 + s * 1.5 + .22, -.14, .896, 'B_Chrom', .006); g.box(x0 + s * 1.5 - .20, -.48, .8965, x0 + s * 1.5 + .20, -.16, .8975, 'B_SzaryCiemny', 0); g.tube([(x0 + s * 1.5, -.09, .895), (x0 + s * 1.5, -.09, 1.16), (x0 + s * 1.5, -.13, 1.22), (x0 + s * 1.5, -.22, 1.22), (x0 + s * 1.5, -.25, 1.17)], .012, 'B_Chrom', 10)
    ekspres(g, T(x0 + s * .45, -.27, .895)); [kubek(g, T(x0 + s * 2.35 + .11 * k, -.20 - .05 * (k % 2), .895) @ RZ(50 * k), ('B_Bialy', 'B_Pomarancz', 'B_Bialy', 'B_Niebieski')[k]) for k in range(4)]; roslina_mala(g, T(x0 + s * 2.2, -.15, .895), .77); g.M = o


# ================================================================== POZIOM 3: siedziba główna, piętro z centrum nadzoru sieci
def poziom3():
    L = Poziom(3); X0, X1, YF, Y0, Y1, WX, S = -5.38, 1.78, -4.40, -2.92, 4.60, -1.52, 2.80; F1 = 3.20; UX, UY, S1, HT = 2.30, -5.10, 5.98, 6.72
    w, p_, k_ = 'B_Sciana', 'B_GrafitPanel', 'B_Kompozyt'
    g = L('Bryła', 'bryla')
    g.plate([(X0 - .03, Y0 - .03, X1 + .03, Y1 + .03), (X0 - .03, YF - .03, WX + .03, Y0)], [], .70, 'B_Beton', M=T(0, 0, -.60))
    g.plate([(-5.20, -4.22, -1.68, 4.42), (-1.70, 2.88, 1.58, 4.42)], [], .02, 'B_Gres', M=T(0, 0, .10)); g.plate([(-1.63, -2.90, 1.58, 2.78)], [], .02, 'B_Epoksyd', M=T(0, 0, .10))
    HP = 2.86   # góra ścian parteru
    g.wall((X0, YF), (WX, YF), .10, HP, .20, [(.24, .12, 3.62, 2.62)], p_, w, 'B_Grafit'); g.wall((WX, YF), (WX, Y0), .10, HP, .18, [], p_, w)
    g.wall((WX, Y0), (X1, Y0), .10, HP, .20, [(.10, .12, 2.94, 2.32)], p_, w, 'B_Grafit'); g.wall((X1, Y0), (X1, Y1), .10, HP, .22, [], p_, w); g.wall((X1, Y1), (X0, Y1), .10, HP, .20, [], p_, w)
    g.wall((X0, Y1), (X0, Y0), .10, HP, .20, [(1.90, .95, 4.10, 2.45)], p_, w, 'B_Bialy'); g.wall((X0, Y0), (X0, YF), .10, HP, .20, [(.32, .12, 1.12, 2.62)], p_, w, 'B_Grafit')
    g.wall((-1.56, Y0), (-1.56, 2.90), .10, S + .05, .14, [(3.82, .12, 4.82, 2.22)], w, w, 'B_Bialy'); g.wall((1.56, 2.90), (-1.56, 2.90), .10, S + .05, .14, [], 'B_ScianaGranat', w)
    # strop z otworem na schody; piętro
    HX0, HX1, HY = -2.30, 1.00, 2.95; dziura = [(HX0, HY, HX1, 4.41)]
    g.plate([(-5.20, -4.22, -1.68, 4.42), (-1.70, -2.75, 1.60, 4.42)], dziura, .06, 'B_Membrana', 'B_Sufit', M=T(0, 0, S)); g.plate([(X0, UY, UX, Y1)], dziura, F1 - HP - .02, k_, k_, w, M=T(0, 0, HP))
    g.plate([(-5.20, UY + .18, UX - .18, 4.42)], dziura, .02, 'B_Dab', w, w, M=T(0, 0, F1 - .02))
    zt = HT; g.wall((X0, UY), (UX, UY), F1, zt, .20, [(.26, F1 + .02, 7.42, 5.94)], k_, w, 'B_Grafit'); g.wall((UX, UY), (UX, Y1), F1, zt, .20, [(.26, F1 + .02, 7.10, 5.94)], k_, w, 'B_Grafit')
    g.wall((UX, Y1), (X0, Y1), F1, zt, .20, [(.90, F1 + .95, 4.10, 5.70)], k_, w, 'B_Grafit'); g.wall((X0, Y1), (X0, UY), F1, zt, .20, [(2.9, F1 + .95, 5.1, 5.70)], k_, 'B_ScianaGranat', 'B_Grafit')
    g.plate([(-5.20, UY + .18, UX - .18, 4.42)], [], .06, 'B_Membrana', 'B_Sufit', M=T(0, 0, S1)); g.plate([(X0 + .19, UY + .19, UX - .19, Y1 - .19)], [], .04, 'B_Membrana', M=T(0, 0, 6.34))
    g = L('Elewacja')
    # ściana osłonowa: front i prawy bok
    def kurtyna(M, W_, pola, pas=.78):
        o = g.M; g.M = M; z0, z1 = F1 + .02, 5.94; g.box(0, -.05, z0, W_, .05, z0 + .06, 'B_Grafit', .003); g.box(0, -.05, z1 - .06, W_, .05, z1, 'B_Grafit', .003); s = W_ / pola
        for k in range(pola + 1): x = min(max(k * s, .03), W_ - .03); g.box(x - .028, -.085, z0, x + .028, .06, z1, 'B_Grafit', .003)
        g.box(0, -.055, z0 + pas - .025, W_, .05, z0 + pas + .025, 'B_Grafit', .003); g.add([(.03, 0, z0 + .05), (W_ - .03, 0, z0 + .05), (W_ - .03, 0, z1 - .05), (.03, 0, z1 - .05)], [(0, 1, 2, 3)], 'B_Szklo'); g.M = o
    kurtyna(T(X0 + .26, UY + .10), 7.16, 6); kurtyna(T(UX - .10, UY + .26) @ RZ(90), 6.84, 6)
    obrobka(g, [(X0, UY), (UX, UY), (UX, Y1), (X0, Y1)], HT)
    for x in (-4.0, -2.6, -1.2, .2, 1.5): g.box(x - .004, UY - .002, 5.98, x + .004, UY + .01, HT - .06, 'B_SzaryCiemny', 0)
    g.box(X0, UY - .004, HP - .004, UX, UY + .03, HP + .012, 'B_Grafit', .001); g.box(X0 + .1, UY + .06, HP - .012, UX - .1, UY + .09, HP + .001, 'B_LEDcieply', 0); g.box(X0 - .012, UY - .012, 5.945, UX + .012, UY + .02, 5.975, 'B_Pomarancz', .002); g.box(UX - .02, UY - .012, 5.945, UX + .012, Y1, 5.975, 'B_Pomarancz', .002)
    # słup, podcień, oprawy w podsufitce
    g.cyl(2.02, -4.82, .02, .095, HP - .02, 'B_Beton', 28, .004); g.cyl(2.02, -4.82, .0, .17, .08, 'B_Beton', 28, .01); L.K(1.91, -4.93, 2.13, -4.71)
    for x, y in ((-.9, -4.2), (.5, -4.2), (1.6, -3.5), (-4.6, -4.75), (-3.3, -4.75), (-2.1, -4.75)): oczko(g, x, y, HP - .001, .055)
    # parter: portal z lameli i witryna
    wejscie(L, g, -5.14, -1.76, -2.95, YF, 2.50)
    n = 18
    for k in range(n): y = YF + .03 + (Y0 - YF - .06) * (k + .5) / n; g.box(WX, y - .022, .14, WX + .035, y + .022, HP - .01, 'B_Lamela', .003)
    for x0_, x1_ in ((1.50, 1.76),):
        for k in range(4): x = x0_ + (k + .5) * (x1_ - x0_) / 4; g.box(x - .022, Y0 - .035, .14, x + .022, Y0, HP - .01, 'B_Lamela', .003)
    okno(g, T(X0 + .10, -3.24, .12) @ RZ(-90), .80, 2.5, 1, klamka=False, par=False); okno(g, T(X0 + .10, 2.70, .95) @ RZ(-90), 2.2, 1.5, 3); okno(g, T(1.40, Y1 - .10, F1 + .95) @ RZ(180), 3.2, 1.55, 4, klamka=False); okno(g, T(X0 + .10, 1.70, F1 + .95) @ RZ(-90), 2.2, 1.55, 3)
    brama_osciez(g, Y0); kamera(g, T(-1.40, -5.0, HP)); kinkiet(g, T(1.63, Y0 - .036, 2.05)); g.box(X1, Y0 - .02, .10, X1 + .02, Y1 + .02, .42, 'B_GresCiemny', .003)
    klima_zew(g, T(X1 + .06, 1.90, 1.46) @ RZ(90)); [g.box(X1, 1.82 + q - .72, 1.42, X1 + .42, 1.86 + q - .72, 1.46, 'B_Stal', .003) for q in (.45, 1.15)]
    g = L('Dach'); z = 6.38
    for y in (.6, 2.4):
        g.box(-1.3, y, z, 0.0, y + 1.1, z + .12, 'B_Stal', .005); g.box(-1.35, y - .02, z + .12, .05, y + 1.12, z + .95, 'B_Bialy', .02)
        for x in (-1.0, -.3): g.lathe([(.30, 0), (.31, .05), (.29, .06), (.28, .02)], 'B_SzaryCiemny', 30, T(x, y + .55, z + .95), False); g.lathe([(.001, .02), (.29, .02)], 'B_Czarny', 30, T(x, y + .55, z + .95), False); [g.box(-.28, -.02, .024, .28, .02, .03, 'B_Szary', 0, T(x, y + .55, z + .95) @ RZ(45 * k)) for k in range(4)]
        for k in range(14): g.box(-1.30 + k * .094, y - .024, z + .2, -1.25 + k * .094, y - .018, z + .88, 'B_Szary', 0)
    for i in range(3):
        for j in range(2):
            M = T(-4.6 + i * 1.12, -3.4 + j * 1.9, z + .12) @ RX(18); g.box(0, 0, 0, 1.04, 1.68, .035, 'B_Alu', .003, M); g.box(.02, .02, .035, 1.02, 1.66, .0365, 'B_ScianaGranat', 0, M); [g.box(.02 + .1667 * k - .003, .02, .0365, .02 + .1667 * k + .003, 1.66, .0372, 'B_Alu', 0, M) for k in range(1, 6)]; g.box(-4.55 + i * 1.12, -1.86 + j * 1.9, z, -4.50 + i * 1.12, -1.82 + j * 1.9, z + .6, 'B_Stal', .003)
    g.box(1.0, -4.1, z, 1.9, -3.2, z + .16, 'B_Bialy', .01); g.box(1.05, -4.05, z + .16, 1.85, -3.25, z + .24, 'B_Szklo', 0)
    g = L('Teren'); chodnik(g, -5.35, -7.1, -1.60, YF - .03, 'B_Kostka', .75); chodnik(g, -1.45, -5.3, 1.45, -2.96, 'B_Beton', .72); donica_zew(g, -5.35, -7.7, -3.6, -7.15, .5, 3); donica_zew(g, -1.42, -4.36, -1.0, -3.2, .5, 9); L.K(-5.35, -7.7, -3.6, -7.15); L.K(-1.42, -4.36, -1.0, -3.2)
    for x in (-5.15, -1.85): g.cyl(x, -6.7, .08, .07, .85, 'B_Alu', 20, .01); g.cyl(x, -6.7, .85, .071, .05, 'B_LEDcieply', 20, 0); L.K(x - .1, -6.8, x + .1, -6.6)
    # --- parter: salon
    g = L('Sufit i listwy'); listwa(g, [(-1.70, -4.20), (-1.70, .88)]); listwa(g, [(-1.70, 1.92), (-1.70, 2.90), (1.56, 2.90)]); listwa(g, [(1.56, 4.40), (-5.18, 4.40), (-5.18, -4.20)]); drzwi_wew(g, -1.70, -1.56, .90, 1.90)
    for x in (-4.5, -2.4): g.box(x - .03, -4.0, S - .012, x + .03, 2.6, S + .001, 'B_LED', 0); g.box(x - .045, -4.02, S - .008, x + .045, 2.62, S + .002, 'B_Czarny', .001)
    for k in range(22): y = -3.9 + k * .19; g.box(-4.10, y - .02, S - .16, -2.80, y + .02, S - .02, 'B_Lamela', .003)
    for x in (.2, 1.2): panel_led(g, x, 3.65, S - .002, .5, .5) if x > 1 else None
    g = L('Salon klienta'); lada(g, T(-4.05, -1.55, F0), 2.1, .76); krzeslo(g, T(-4.25, -.72, F0) @ RZ(8), 'B_TkaninaGranat'); L.K(-5.18, -1.95, -2.98, -1.15); L.K(-4.45, -.92, -4.05, -.52)
    sofa(g, T(-4.62, -3.25, F0) @ RZ(90), 1.65, 'B_TkaninaMusz', None, 2); L.K(-5.18, -4.1, -4.18, -2.4); stolik(g, T(-3.72, -3.25, F0), .30); L.K(-4.0, -3.53, -3.44, -2.97)

    komoda(g, T(-1.705, -2.65, F0) @ RZ(-90), 3, .62, .93, .36, 'B_Bialy', 'B_Bialy'); L.K(-2.12, -3.62, -1.7, -1.68); tv(g, T(-1.70, -2.65, 1.78) @ RZ(-90), 'tv', 1.42, .80)
    for k in range(5):   # telefony i router na podstawkach
        y = -3.38 + k * .36; g.box(-1.98, y - .05, F0 + .93, -1.86, y + .05, F0 + .945, 'B_Alu', .003); g.box(-1.925, y - .036, F0 + .945, -1.915, y + .036, F0 + 1.09, 'B_Czarny', .003, T(0, 0, 0)); g.img('telefon', .066, .135, T(-1.9255, y, F0 + 1.018) @ RZ(-90), 'B_Ekran')
    roslina(g, T(-2.02, -.95, F0), 'palma', 2.0, 5); L.K(-2.2, -1.15, -1.75, -.75); obraz(g, T(-1.70, -.2, 1.72) @ RZ(-90), 'plakat_swiatlowod', .62, .88, 'B_Alu'); obraz(g, T(-5.18, -.55, 1.72) @ RZ(90), 'plakat_oferta', .62, .88, 'B_Alu')
    g = L('Biuro parter'); stanowisko(g, T(-4.74, 1.55, F0) @ RZ(90), 'mapa', 'poczta', 1.7, .78); krzeslo(g, T(-3.98, 1.52, F0) @ RZ(-84), 'B_TkaninaSzara'); L.m['komputery'].append([-4.77, 1.55, F0 + 1.05]); L.K(-5.18, .70, -4.33, 2.40); L.K(-4.18, 1.32, -3.78, 1.72)
    regal(g, T(-1.885, 2.40, F0) @ RZ(-90), .80, 2.0, .34, 5, zawartosc='mix', drzwi=1, seed=4); L.K(-2.07, 1.99, -1.7, 2.81); regal(g, T(-4.55, 4.21, F0), 1.1, 2.0, .36, 5, zawartosc='segregatory', drzwi=1, seed=2); L.K(-5.12, 3.99, -3.98, 4.40); zegar(g, T(-1.70, .55, 2.38) @ RZ(-90)); dystrybutor(g, T(-4.98, 3.2, F0) @ RZ(90)); L.K(-5.18, 3.02, -4.8, 3.38)
    # --- schody policzkowe: 17 podstopnic
    g = L('Schody'); n = 17; h = (F1 - F0) / n; x0, x1 = -3.30, HX1; s = (x1 - x0) / (n - 1); ya, yb = 3.02, 4.36
    for k in range(n - 1):
        x, z = x0 + k * s, F0 + (k + 1) * h; g.box(x - .025, ya, z - .045, x + s + .005, yb, z, 'B_Fornir', .004); L.P(x, ya - .02, x + s + .001, 4.40, z); L.K(x, ya, x + s, 4.40, -9, z - .45)
        g.box(x + s * .5 - .05, ya + .02, z - .052, x + s * .5 + .05, yb - .02, z - .044, 'B_Grafit', 0)
    a = math.degrees(math.atan2(F1 - F0 - h, x1 - x0)); Ls = math.hypot(x1 - x0, F1 - F0 - h)
    for y in (ya + .03, yb - .03): g.box(-.05, -.02, -.20, Ls + .05, .02, -.03, 'B_Grafit', .004, T(x0, y, F0 + h) @ RY(-a))
    def porecz(y, gx0, gx1):
        zz = lambda x: F0 + h + (x - x0) * (F1 - F0 - h) / (x1 - x0)
        g.add([(gx0, y, zz(gx0) - .06), (gx1, y, zz(gx1) - .06), (gx1, y, zz(gx1) + .88), (gx0, y, zz(gx0) + .88)], [(0, 1, 2, 3)], 'B_Szklo'); g.tube([(gx0 - .02, y, zz(gx0) + .91), (gx1, y, zz(gx1) + .91)], .021, 'B_Orzech', 12)
        for q in range(5): x = gx0 + .1 + (gx1 - gx0 - .2) * q / 4; g.cyl(0, 0, -.02, .022, .04, 'B_Chrom', 14, .002, T(x, y, zz(x) - .02) @ RX(90))
    porecz(ya - .01, x0 + .05, HX1); L.K(x0 + .35, 2.955, HX1, 3.015, -9, F1 - .3)
    for k in range(n - 1): L.K(x0 + k * s, 2.96, x0 + (k + 1) * s, 3.02, F0 + (k + 1) * h - .5, F0 + (k + 1) * h + 1.0) if k > 1 else None
    szklana(g, (HX0, HY - .03), (HX1, HY - .03), F1, F1 + 1.02, 3); szklana(g, (HX0 - .03, 4.40), (HX0 - .03, HY - .03), F1, F1 + 1.02, 1); L.K(HX0 - .06, HY - .08, HX1, HY + .0, F1 - .1, F1 + 1.02); L.K(HX0 - .06, HY - .08, HX0, 4.40, F1 - .1, F1 + 1.02)
    for (a_, b_, c_, d_) in ((HX0 - .02, HY - .02, HX1 + .02, HY + .005), (HX0 - .02, HY, HX0 + .005, 4.40), (HX1 - .005, HY, HX1 + .02, 4.40)): g.box(a_, b_, S - .01, c_, d_, F1 + .004, 'B_Grafit', .002)
    lampa_wisz(g, -1.0, 3.7, S1, 4.3, .22, 'B_Mosiadz'); lampa_wisz(g, -.2, 3.62, S1, 3.85, .15, 'B_Mosiadz')
    # --- piętro: centrum nadzoru sieci
    Z = F1; g = L('Centrum nadzoru'); g.box(-5.18, 4.37, Z, -2.40, 4.40, Z + 2.75, 'B_CzarnyMat', 0)
    for i in range(3):
        for j in range(2): tv(g, T(-4.72 + i * .93, 4.37, Z + 1.28 + j * .545), (('mapa', 'alarmy', 'wykres'), ('slupki', 'mapa', 'alarmy'))[j][i], .92, .535)
    g.box(-5.18, 4.33, Z + .97, -2.40, 4.37, Z + .99, 'B_LEDnieb', 0); g.box(-5.18, 4.33, Z + 2.12, -2.40, 4.37, Z + 2.14, 'B_LEDnieb', 0); L.K(-5.18, 4.30, -2.36, 4.40, Z - .1)
    for k, x in enumerate((-4.35, -2.95)): stanowisko(g, T(x, 2.45, Z), ('alarmy', 'mapa')[k], ('wykres', 'slupki')[k], 1.38, .76, 'B_Bialy', 'B_Czarny', kontener=False); krzeslo(g, T(x + .03, 1.70, Z) @ RZ(186 - 14 * k), 'B_TkaninaGranat'); L.K(x - .69, 2.05, x + .69, 2.85, Z - .1); L.K(x - .18, 1.52, x + .22, 1.90, Z - .1)
    g.box(-5.1, 1.1, Z + .0005, -2.2, 2.92, Z + .008, 'B_Wykladzina', .003)
    # sala konferencyjna za szkłem
    g = L('Sala konferencyjna'); szklana(g, (-5.18, -1.55), (-2.05, -1.55), Z, S1, 3); szklana(g, (-2.05, -1.55), (-2.05, -2.0), Z, S1, 1); szklana(g, (-2.05, -2.95), (-2.05, -4.90), Z, S1, 2); g.box(-2.072, -2.95, Z + 2.12, -2.028, -2.0, Z + 2.17, 'B_Grafit', .003); g.add([(-2.05, -2.95, Z + 2.17), (-2.05, -2.0, Z + 2.17), (-2.05, -2.0, S1), (-2.05, -2.95, S1)], [(0, 1, 2, 3)], 'B_Szklo')
    o_ = g.M; g.M = T(-2.05, -2.95, Z) @ RZ(-152); g.box(0, -.02, .01, .93, .02, .06, 'B_Grafit', .003); g.box(0, -.02, 2.05, .93, .02, 2.10, 'B_Grafit', .003); g.box(0, -.02, .01, .04, .02, 2.10, 'B_Grafit', .003); g.box(.89, -.02, .01, .93, .02, 2.10, 'B_Grafit', .003); g.add([(.03, 0, .05), (.9, 0, .05), (.9, 0, 2.06), (.03, 0, 2.06)], [(0, 1, 2, 3)], 'B_Szklo'); g.tube([(.85, -.05, .85), (.85, -.05, 1.25)], .011, 'B_Chrom', 8); g.M = o_
    for a in ((-5.18, -1.60, -2.0, -1.50), (-2.10, -2.0, -2.0, -1.50), (-2.10, -4.90, -2.0, -2.95), (-2.90, -3.45, -2.05, -2.93)): L.K(*a, Z - .1)
    stol(g, T(-3.75, -3.25, Z), 1.9, .98, blat='B_Orzech'); L.K(-4.75, -3.8, -2.78, -2.7, Z - .1); g.box(-4.95, -4.5, Z + .0005, -2.35, -1.95, Z + .008, 'B_Wykladzina', .003)
    for i, x in enumerate((-4.40, -3.75, -3.10)):
        for q in (-1, 1): krzeslo(g, T(x, -3.25 + q * .86, Z) @ RZ((180 if q < 0 else 0) + (7, -5, 4)[i]), 'B_Skora', False, 'B_Czarny')
    tv(g, T(-5.18, -3.25, Z + 1.55) @ RZ(90), 'wykres', 1.42, .80); obraz(g, T(-5.18, -2.05, Z + 1.55) @ RZ(90), 'tablica', .8, .6, 'B_Alu'); g.box(-3.8, -3.3, Z + .74, -3.6, -3.1, Z + .775, 'B_Czarny', .02); [g.box(x, y, Z + .741, x + .21, y + .297, Z + .745, 'B_Papier', 0) for x, y in ((-4.45, -3.65), (-3.2, -3.62), (-3.85, -3.0))]
    for x in (-4.3, -3.2): lampa_wisz(g, x, -3.25, S1, Z + 1.95, .20, 'B_Czarny')
    # gabinet szefa przy przeszkleniu
    g = L('Gabinet szefa'); stanowisko(g, T(.45, -3.45, Z) @ RZ(180), 'mapa', 'wykres', 2.0, .88, 'B_Orzech', 'B_Czarny'); krzeslo(g, T(.40, -2.62, Z) @ RZ(6), 'B_SkoraBraz'); L.m['komputery'].append([.45, -3.50, Z + 1.05]); L.K(-.58, -3.92, 1.48, -2.98, Z - .1); L.K(.20, -2.82, .60, -2.42, Z - .1); g.box(-.75, -4.2, Z + .0005, 1.65, -1.75, Z + .010, 'B_TkaninaGranat', .003)
    for x, a in ((-.05, 172), (.95, 190)): krzeslo_gosc(g, T(x, -4.42, Z) @ RZ(a), 'B_SkoraBraz')
    roslina(g, T(1.80, -4.58, Z), 'palma', 2.1, 8); roslina(g, T(-1.72, -4.55, Z), 'monstera', 1.7, 6); L.K(1.6, -4.8, 2.1, -4.38, Z - .1); L.K(-1.95, -4.8, -1.5, -4.32, Z - .1); L.K(-.3, -4.7, 1.2, -4.2, Z - .1)
    # strefa odpoczynku z aneksem
    g = L('Strefa odpoczynku'); g.box(-.55, -.65, Z + .0005, 1.75, 1.95, Z + .010, 'B_TkaninaJasna', .003); sofa(g, T(1.50, .65, Z) @ RZ(-90), 2.1, 'B_TkaninaSzara', 'B_TkaninaMusz', 3); L.K(1.05, -.42, 2.1, 1.72, Z - .1); stolik(g, T(.40, .65, Z), .42, .38, 'B_Orzech'); L.K(.02, .27, .78, 1.03, Z - .1); sofa(g, T(-.45, 1.45, Z) @ RZ(42), .98, 'B_TkaninaGranat', 'B_TkaninaMusz', 1); L.K(-.85, 1.05, -.05, 1.85, Z - .1)
    roslina(g, T(1.80, 2.15, Z), 'monstera', 1.65, 12); L.K(1.76, 1.95, 2.1, 2.28, Z - .1); roslina(g, T(-5.0 + .1, .62, Z), 'sansewieria', 1.2, 4); L.K(-5.1, .4, -4.7, .82, Z - .1)
    komoda(g, T(-3.75, -1.49, Z) @ RZ(180), 3, .66, .92, .42, 'B_Orzech', 'B_Bialy'); L.K(-4.78, -1.55, -2.72, -1.02, Z - .1); ekspres(g, T(-4.4, -1.25, Z + .92) @ RZ(180)); [kubek(g, T(-4.02 + .1 * k, -1.22 - .06 * (k % 2), Z + .92) @ RZ(60 * k), ('B_Bialy', 'B_Niebieski', 'B_Bialy', 'B_Pomarancz')[k]) for k in range(4)]; roslina_mala(g, T(-3.0, -1.25, Z + .92), .9)
    for x in (-3.6, .2): 
        for k in range(16): y = -.75 + k * .17; g.box(x - .9, y - .018, S1 - .19, x + .9, y + .018, S1 - .03, 'B_Lamela', .003)
        for y in (-.4, 1.5): g.tube([(x, y, S1 - .03), (x, y, S1)], .004, 'B_Stal', 5)
    for x in (-1.45,): g.box(x - .03, -4.6, S1 - .010, x + .03, 2.6, S1 + .002, 'B_LED', 0); g.box(x - .045, -4.62, S1 - .006, x + .045, 2.62, S1 + .003, 'B_Czarny', .001)
    for x, y in ((.5, -4.2), (.5, -2.4), (1.6, 3.7), (-4.8, 3.7), (-3.6, 3.7), (-4.6, .3), (-3.6, -4.4), (-3.6, -2.2)): oczko(g, x, y, S1 - .001, .055)
    listwa(g, [(2.10, 2.02), (2.10, 4.40), (1.0, 4.40)], Z); listwa(g, [(-5.18, 4.3), (-5.18, -4.9)], Z); wieszak(g, T(1.85, 4.12, Z)); L.K(1.7, 3.97, 2.0, 4.27, Z - .1); obraz(g, T(2.10, 3.25, Z + 1.55) @ RZ(-90), 'plakat_wieza', .72, 1.05, 'B_Alu')
    techniczne(L, sufit=S)
    L.P(X0, YF, X1, Y1, F0); L.P(-5.35, -7.1, -1.60, YF, .085); L.P(-1.45, -5.3, 1.45, Y0, .085); [L.P(*q, F1) for q in ((X0, UY, UX, HY), (X0, HY, HX0, Y1), (HX1, HY, UX, Y1))]
    for a in ((X0, YF, -2.97, YF + .2), (-1.80, YF, WX, YF + .2), (-1.70, YF, WX, Y0), (WX, Y0, -1.42, Y0 + .2), (1.42, Y0, X1, Y0 + .2), (1.56, Y0, X1, Y1), (X0, 4.40, X1, Y1), (X0, YF, -5.18, Y1), (-1.70, Y0, -1.56, .90), (-1.70, 1.90, -1.56, 2.90), (-1.70, 2.76, 1.6, 2.90)): L.K(*a, -9, F1 - .2)
    for a in ((X0, UY, UX, UY + .2), (UX - .2, UY, UX, Y1), (X0, 4.40, UX, Y1), (X0, UY, -5.18, Y1)): L.K(*a, F1 - .3, 9)
    L.K(-1.42, -2.72, 1.42, -2.62, -9, F1 - .2, brama=1); L.m['szyldy'].append(dict(p=[-1.54, UY - .001, 6.35], rot=0, h=.40, w=5.2, gl=.07))
    L.m['lampy'] = [[-3.45, -2.6, 2.5], [-3.45, 1.2, 2.5], [0, 0, 2.4], [-3.6, 1.5, 5.6], [-3.7, -3.2, 5.4], [.6, -3.0, 5.7], [.6, 1.0, 5.7], [-1.0, 3.6, 4.6]]; L.m['wnetrza'] = [[-5.18, -4.20, 1.56, 4.40, F0, S], [-5.18, -4.90, 2.10, 4.40, F1, S1]]; L.koniec()


if '1' in CO: poziom1()
if '2' in CO: poziom2()
if '3' in CO: poziom3()


# ================================================================== części: brama segmentowa, drzwi przesuwne, przepust kablowy, plac budowy
def czesci():
    c = kolekcja('Biuro części'); W = 'B_GrafitPanel'

    def segment(nazwa, dol):
        g = G(nazwa); h = .447; g.box(-1.45, -.020, -h / 2 + .002, 1.45, .020, h / 2 - .002, W, .004)
        for z in (-.115, .0, .115): g.box(-1.45, -.0245, z - .003, 1.45, -.0195, z + .003, 'B_Grafit', 0)
        for x in (-1.40, -.47, .47, 1.40): g.box(x - .03, .020, -h / 2 + .01, x + .03, .026, h / 2 - .01, 'B_Stal', .001); g.lathe([(.020, -.012), (.022, 0), (.020, .012)], 'B_Bialy', 12, T(1.47 if x > 0 else -1.47, .0, -h / 2) @ RY(90)) if abs(x) > 1 else 0
        if dol: g.box(-1.45, -.018, -h / 2 - .018, 1.45, .018, -h / 2 + .002, 'B_Czarny', .006); g.box(-.16, -.05, .05, .16, -.035, .075, 'B_Alu', .005); [g.box(q * .15 - .01, -.05, .05, q * .15 + .01, -.02, .075, 'B_Alu', .003) for q in (-1, 1)]; g.box(-.05, -.028, .09, .05, -.02, .19, 'B_Alu', .006); g.cyl(0, 0, 0, .012, .012, 'B_Chrom', 14, .001, T(0, -.028, .155) @ RX(90))
        g.finish('czesc', c)
    segment('siedziba_brama', False); segment('siedziba_brama_dol', True)
    g = G('siedziba_drzwi'); w, h = 1.17, 2.24
    for a in ((0, 0, .05, h), (w - .05, 0, w, h), (.05, 0, w - .05, .07), (.05, h - .05, w - .05, h)): g.box(a[0], -.022, a[1], a[2], .022, a[3], 'B_Grafit', .004)
    g.add([(.04, 0, .06), (w - .04, 0, .06), (w - .04, 0, h - .04), (.04, 0, h - .04)], [(0, 1, 2, 3)], 'B_Szklo'); g.box(.05, -.004, 1.10, w - .05, .004, 1.13, 'B_Pomarancz', 0); g.box(.02, -.05, .95, .035, -.022, 1.35, 'B_Alu', .005)
    g.finish('czesc', c)
    g = G('siedziba_przepust'); M = RY(90); g.lathe([(.055, -.002), (.055, .008), (.040, .012)], 'B_Szary', 22, M, False); g.lathe([(.040, .010), (.042, .035), (.030, .045)], 'B_Czarny', 18, M, False); g.lathe([(.031, .030), (.031, .030)], 'B_Czarny', 18, M)
    for k in range(4): a = k * math.pi / 2 + .78; g.cyl(0, 0, 0, .006, .004, 'B_Chrom', 8, 0, M @ T(.047 * math.cos(a), .047 * math.sin(a), .008))
    g.finish('czesc', c)
    # --- fundament pod nowe skrzydło (rozbudowa blaszaka): szalunek, zbrojenie, pierwsze pustaki
    R = random.Random(3); g = G('siedziba_fundament'); x0, x1, y0, y1 = -5.2, -1.85, -2.8, 2.9
    g.box(x0, y0, -.3, x1, y1, .10, 'B_Beton', .006)
    for a in ((x0 - .05, y0 - .05, x1 + .05, y0), (x0 - .05, y1, x1 + .05, y1 + .05), (x0 - .05, y0, x0, y1), (x1, y0, x1 + .05, y1)): g.box(a[0], a[1], -.05, a[2], a[3], .16, 'B_Drewno', .003)
    for k in range(9): y = y0 + .3 + k * .62; [g.box(x, y - .02, -.1, x + .04, y + .02, .22, 'B_Drewno', .002) for x in (x0 - .09, x1 + .05)]
    for k in range(17): y = y0 + .15 + k * .335; g.tube([(-3.4, y, .125), (x1 - .15, y, .125)], .005, 'B_StalRdza', 5)
    for k in range(5): x = -3.3 + k * .31; g.tube([(x, y0 + .1, .135), (x, y1 - .1, .135)], .005, 'B_StalRdza', 5)
    for (xa, ya) in ((x0 + .12, y0 + .12), (x0 + .12, y1 - .12), (x1 - .12, y0 + .12), (x1 - .12, y1 - .12)): [g.tube([(xa + p, ya + q, .05), (xa + p, ya + q, .85 + R.uniform(-.05, .05))], .007, 'B_StalRdza', 5) for p in (-.05, .05) for q in (-.05, .05)]
    for j in range(4):   # narastająca ściana z pustaków
        n = 9 - j * 2
        for k in range(n): y = y1 - .55 - k * .505 - (.25 if j % 2 else 0); g.box(x0 + .02, y - .248, .10 + j * .243, x0 + .26, y + .248, .338 + j * .243, 'B_Pustak', .006)
        for k in range(max(0, 6 - j * 2)): x = x0 + .54 + k * .505 + (.25 if j % 2 else 0); g.box(x - .248, y1 - .26, .10 + j * .243, x + .248, y1 - .02, .338 + j * .243, 'B_Pustak', .006)
    g.box(x0 + .55, .9, .10, x0 + .95, 1.3, .28, 'B_Szary', .02); g.box(x0 + .60, .95, .27, x0 + .90, 1.25, .285, 'B_Beton', 0); g.box(-4.2, .2, .10, -4.13, 2.2, .14, 'B_Alu', .003)
    g.finish('czesc', c)
    # --- zaplecze budowy: palety, piasek, betoniarka, ogrodzenie, tablica
    g = G('siedziba_budowa')

    def paleta(x, y, a, m, nx, ny, nz, d):
        o = g.M; g.M = T(x, y) @ RZ(a)
        for q in (-.35, 0, .35): g.box(-.6, q - .05, 0, .6, q + .05, .10, 'B_Drewno', .003)
        for k in range(6): g.box(-.6 + k * .22, -.4, .10, -.5 + k * .22, .4, .122, 'B_Drewno', .002)
        sx, sy = 1.16 / nx, .78 / ny
        for k in range(nz):
            for i in range(nx):
                for j in range(ny):
                    if k == nz - 1 and (i + j * nx) >= nx * ny * .55: continue
                    g.box(-.58 + i * sx + .003, -.39 + j * sy + .003, .124 + k * d, -.58 + (i + 1) * sx - .003, -.39 + (j + 1) * sy - .003, .122 + (k + 1) * d - .002, m, .005)
        g.M = o
    paleta(-4.7, -9.0, 4, 'B_Pustak', 2, 3, 4, .243); paleta(-3.2, -9.15, -7, 'B_CeglaPal', 5, 6, 8, .068); paleta(-4.75, -10.35, 88, 'B_Papier', 3, 2, 5, .13)
    v = []; n = 26; pr = [(1.02, 0), (.86, .13), (.62, .30), (.36, .46), (.14, .56)]
    for r, z in pr: v += [((r * (1 + .10 * math.sin(3 * k * .2417 + z * 5) + R.uniform(-.03, .03))) * math.cos(k * .24166) - 2.0, r * .85 * math.sin(k * .24166) - 10.5, z) for k in range(n)]
    v.append((-2.0, -10.5, .60)); f = [(j * n + k, j * n + (k + 1) % n, (j + 1) * n + (k + 1) % n, (j + 1) * n + k) for j in range(4) for k in range(n)] + [(4 * n + k, 4 * n + (k + 1) % n, 5 * n) for k in range(n)]; g.add(v, f, 'B_Piasek')
    # betoniarka
    o = g.M; g.M = T(-3.35, -10.55) @ RZ(35)
    for q in (-1, 1): g.tube([(q * .34, -.42, .03), (q * .30, 0, .72), (q * .34, .42, .03)], .022, 'B_Pomarancz', 8); g.lathe([(.05, -.035), (.17, -.03), (.18, 0), (.17, .03), (.05, .035)], 'B_Czarny', 22, T(q * .40, .42, .18) @ RY(90))
    g.tube([(-.34, 0, .72), (.34, 0, .72)], .02, 'B_Pomarancz', 8); g.tube([(-.34, -.42, .04), (.34, -.42, .04)], .02, 'B_Pomarancz', 8)
    M = T(0, .02, .78) @ RX(38); g.lathe([(.13, -.36), (.30, -.30), (.38, -.05), (.38, .10), (.22, .42), (.235, .44)], 'B_Pomarancz', 26, M, False); g.lathe([(.225, .43), (.36, .10), (.35, -.05), (.05, -.28)], 'B_SzaryCiemny', 26, M, False); g.lathe([(.385, -.02), (.40, .0), (.40, .03), (.385, .05)], 'B_Czarny', 26, M, False); g.box(.30, -.16, .52, .50, .16, .86, 'B_Pomarancz', .03); g.lathe([(.17, -.014), (.18, 0), (.17, .014)], 'B_Czarny', 20, T(-.42, 0, .74) @ RY(90)); g.M = o
    # taczka
    g.M = T(-2.35, -9.0) @ RZ(-60); g.add([(-.28, -.35, .32), (.28, -.35, .32), (.22, .35, .30), (-.22, .35, .30), (-.36, -.48, .60), (.36, -.48, .60), (.30, .50, .58), (-.30, .50, .58)], [(0, 3, 2, 1), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 1, 0), (5, 6, 2, 1), (6, 7, 3, 2), (7, 4, 0, 3), (0, 1, 2, 3)], 'B_Zielony')
    for q in (-1, 1): g.tube([(q * .06, .66, .20), (q * .22, .30, .30), (q * .26, -.45, .36), (q * .29, -1.05, .56)], .016, 'B_Czarny', 7); g.tube([(q * .24, -.42, .34), (q * .24, -.50, .02)], .014, 'B_Czarny', 6)
    g.lathe([(.06, -.04), (.18, -.045), (.20, 0), (.18, .045), (.06, .04)], 'B_Czarny', 22, T(0, .66, .20) @ RY(90)); g.M = o
    # deski, rury, ogrodzenie tymczasowe, tablica
    for k in range(9): g.box(-5.2 + (k % 3) * .16, -8.35, .06 + (k // 3) * .045, -5.06 + (k % 3) * .16, -5.75 if 0 else -7.95 + .0, .10 + (k // 3) * .045, 'B_Drewno', .003) if 0 else g.box(-5.0 + R.uniform(-.05, .05), -8.28 + (k % 3) * .15, .05 + (k // 3) * .045, -2.4 + R.uniform(-.1, .1), -8.15 + (k % 3) * .15, .092 + (k // 3) * .045, 'B_Drewno', .003)
    for x in (-4.6, -3.0): g.box(x, -8.32, 0, x + .08, -7.82, .05, 'B_Drewno', .003)

    def plot_(x, y, a, W_=2.0):
        g.M = T(x, y) @ RZ(a); g.tube([(0, 0, .12), (0, 0, 1.95), (W_, 0, 1.95), (W_, 0, .12), (0, 0, .12)], .019, 'B_Stal', 7); [g.tube([(0, 0, z), (W_, 0, z)], .006, 'B_Stal', 5) for z in (.5, 1.0, 1.5)]; [g.tube([(W_ * k / 20, 0, .12), (W_ * k / 20, 0, 1.95)], .0032, 'B_Stal', 4, False) for k in range(1, 20)]
        for q in (.0, W_): g.box(q - .11, -.32, 0, q + .11, .32, .13, 'B_Pomarancz', .03)
        g.M = o
    plot_(-5.2, -11.35, 0); plot_(-3.12, -11.35, 2); plot_(-1.05, -11.25, 92, 1.9)
    for q in (-.45, .45): g.box(-2.05 + q - .035, -11.44, 0, -2.05 + q + .035, -11.38, 2.35, 'B_Drewno', .003) if 0 else None
    g.box(-4.75, -11.40, 1.02, -3.65, -11.375, 1.78, 'B_Zolty', .004); g.box(-4.71, -11.403, 1.06, -3.69, -11.399, 1.74, 'B_Bialy', 0); g.box(-4.71, -11.405, 1.52, -3.69, -11.402, 1.74, 'B_Niebieski', 0)
    for k in range(4): g.box(-4.63, -11.405, 1.42 - k * .085, -4.63 + (.72, .85, .55, .78)[k], -11.402, 1.45 - k * .085, 'B_SzaryCiemny', 0)
    g.finish('czesc', c)
    print('części:', [(o.name, sum(len(p.vertices) - 2 for p in o.data.polygons)) for o in c.objects])


if 'czesci' in CO: czesci()
