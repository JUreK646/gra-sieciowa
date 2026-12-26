"""Dokładne modele radiolinii: antena paraboliczna, jednostka zewnętrzna (ODU) i uchwyt na rurę. Wymiary i kształty z katalogów producentów.
W otwartym Blenderze: exec(compile(open('/home/jurek/Desktop/gra/tools/blender/radiolinie.py').read(), 'radiolinie.py', 'exec'), {'__name__': 'radiolinie'}) – scena „Operator – radiolinie”.
Bez okna (zapis do assets/radiolinie i blender/radiolinie.blend):
flatpak run org.blender.Blender -b --factory-startup --python /home/jurek/Desktop/gra/tools/blender/radiolinie.py -- eksport
Układ: rura uchwytu w osi z, oś anteny w z = 0, promieniowanie w −y. Antena wisi OBOK rury: zwykły model po stronie +x, „_lewa” po stronie −x
(gra wybiera stronę dalszą od wieży). Każdy model ma uproszczoną wersję „_l”.
Źródła: Andrew VHLPX2-13/A i VHLP4-7W/E (tabele A–E), Nokia FlexiHopper Product Description (rys. 49), Ericsson MINI-LINK High Capacity Product Catalog,
MINI-LINK 6352 Technical Presentation, Nokia Wavence UBT-S, Huawei RTN XMC ODU Product Description, strona Huawei RTN 380."""
import sys
_a = open('/home/jurek/Desktop/gra/tools/blender/anteny.py').read(); exec(compile(_a[:_a.index("\nMODELE = {\n    'ant_")], 'anteny.py', 'exec'), globals())   # wspólne narzędzia
SCN = 'Operator – radiolinie'
MATS.update({'L_Talerz': ((.74, .75, .74), .34, 0), 'L_Radom': ((.63, .65, .65), .62, 0), 'L_Plotno': ((.78, .79, .77), .75, 0), 'L_Rau': ((.62, .64, .63), .5, 0), 'L_Bialy': ((.72, .73, .74), .42, 0), 'L_Nokia': ((.66, .67, .65), .45, 0),
             'L_HW': ((.55, .57, .58), .42, .2), 'L_Odlew': ((.60, .61, .61), .5, .3), 'L_Rura': ((.48, .50, .51), .45, .75),
             'L_Czarny': ((.045, .046, .05), .5, 0), 'L_Granat': ((.05, .075, .13), .45, .1), 'L_Narz': ((.0, .20, .24), .45, 0), 'L_Dioda': ((.08, .85, .20), .4, 0), 'L_DiodaP': ((.95, .45, .03), .4, 0)})


class L(A):
    def obrot(s, P, X, m, seg=60):
        """bryła obrotowa wokół osi anteny (x = X, z = 0): P = [(r, y)…] od tyłu przez brzeg do przodu, ścianki na zewnątrz"""
        n = 20 if s.lo else seg; R = []
        for r, y in P: R.append([s.bm.verts.new((X, y, 0))] if r < 1e-6 else [s.bm.verts.new((X + r * math.cos(2 * math.pi * k / n), y, r * math.sin(2 * math.pi * k / n))) for k in range(n)])
        for (A_, (r0, y0)), (B_, (r1, y1)) in zip(zip(R, P), zip(R[1:], P[1:])):
            for k in range(n):
                j = (k + 1) % n; q = [A_[k], A_[j], B_[j], B_[k]] if len(A_) > 1 and len(B_) > 1 else [A_[k], A_[j], B_[0]] if len(A_) > 1 else [A_[0], B_[j], B_[k]]; q = s.f(q, m)
                if q:
                    q.normal_update(); t = 2 * math.pi * (k + .5) / n
                    if q.normal.dot(Vector((-(y1 - y0) * math.cos(t), r1 - r0, -(y1 - y0) * math.sin(t)))) < 0: q.normal_flip()

    def plyta(s, P, os, a, b, m):
        """płyta o obrysie P: os 'x' – P = (y, z), os 'y' – P = (x, z), os 'z' – P = (x, y); od a do b"""
        T = {'x': lambda p, t: (t, p[0], p[1]), 'y': lambda p, t: (p[0], t, p[1]), 'z': lambda p, t: (p[0], p[1], t)}[os]; N = Vector(T((0, 0), 1)); a, b = min(a, b), max(a, b); c = Vector((sum(p[0] for p in P) / len(P), sum(p[1] for p in P) / len(P))); n = len(P)
        s.plask([T(p, a) for p in P], -N, m); s.plask([T(p, b) for p in P], N, m); pole = sum(P[i][0] * P[(i + 1) % n][1] - P[(i + 1) % n][0] * P[i][1] for i in range(n))
        for i in range(n):
            p, q = P[i], P[(i + 1) % n]; d = (q[1] - p[1], p[0] - q[0]); d = d if pole > 0 else (-d[0], -d[1]); s.plask([T(p, a), T(q, a), T(q, b), T(p, b)], T(d, 0), m)

    def zebro(s, x0, z0, x1, z1, y0, y1, t, m, sc=.0):
        """żebro radiatora na ściance +y, w dowolnym kierunku; sc – ścięcie końców"""
        d = Vector((x1 - x0, z1 - z0)); l = d.length
        if l < .004: return
        d /= l; n = Vector((-d.y, d.x)) * t / 2; c = min(sc, l * .3); a, b = Vector((x0, z0)), Vector((x1, z1)); u = lambda p, q, y: (p.x + q.x, y, p.y + q.y); a2, b2 = a + d * c, b - d * c
        s.plask([u(a2, n, y1), u(b2, n, y1), u(b2, -n, y1), u(a2, -n, y1)], (0, 1, 0), m)
        for k in (1, -1): s.plask([u(a, n * k, y0), u(b, n * k, y0), u(b2, n * k, y1), u(a2, n * k, y1)], (n.x * k, 0, n.y * k), m)
        s.plask([u(a, n, y0), u(a, -n, y0), u(a2, -n, y1), u(a2, n, y1)], (-d.x, 0, -d.y), m); s.plask([u(b, n, y0), u(b, -n, y0), u(b2, -n, y1), u(b2, n, y1)], (d.x, 0, d.y), m)

    def skrzynia(s, X, W, z0, z1, y0, y1, r, m, faza=.004):
        """odlew: prostokąt W × (z1 − z0) z zaokrąglonymi narożnikami, wyciągnięty wzdłuż y"""
        n = 1 if s.lo else 5; P = []
        for cx, cz, a in ((W / 2 - r, z1 - r, 0), (-W / 2 + r, z1 - r, 90), (-W / 2 + r, z0 + r, 180), (W / 2 - r, z0 + r, 270)):
            for k in range(n + 1): t = math.radians(a + 90 * k / n); P.append((X + cx + r * math.cos(t), cz + r * math.sin(t)))
        c = (X, (z0 + z1) / 2); q = lambda f: [(c[0] + (x - c[0]) * (1 - f / (W / 2)), c[1] + (z - c[1]) * (1 - f / ((z1 - z0) / 2))) for x, z in P]
        W_ = [(P, y0), (P, y1)] if s.lo or not faza else [(q(faza), y0), (P, y0 + faza), (P, y1 - faza), (q(faza * .3), y1 - faza * .3), (q(faza), y1)]
        for (A_, ya), (B_, yb) in zip(W_, W_[1:]):
            for k in range(len(P)): j = (k + 1) % len(P); mx, mz = (P[k][0] + P[j][0]) / 2 - c[0], (P[k][1] + P[j][1]) / 2 - c[1]; s.plask([(A_[k][0], ya, A_[k][1]), (A_[j][0], ya, A_[j][1]), (B_[j][0], yb, B_[j][1]), (B_[k][0], yb, B_[k][1])], (P[j][1] - P[k][1], 0, P[k][0] - P[j][0]), m)
        s.plask([(x, y0, z) for x, z in W_[0][0]], (0, -1, 0), m); s.plask([(x, y1, z) for x, z in W_[-1][0]], (0, 1, 0), m)

    def luk(s, X, y, z, w, h, r, m, n=12, prosty=.0):
        """łukowy uchwyt do przenoszenia"""
        n = 5 if s.lo else n; s.rura([(X - w / 2, y, z - .004)] + [(X - w / 2 * math.copysign(abs(math.cos(t)) ** (1 - prosty), math.cos(t)), y, z + h * math.sin(t) ** (1 - prosty * .6)) for t in np.linspace(0.12, math.pi - .12, n)] + [(X + w / 2, y, z - .004)], r, 8, m)

    def wyjscie(s, pid, x, y, z, typ):
        """gniazdo od spodu z wpiętą wtyczką; koniec wtyczki = początek kabla w grze"""
        if typ == 'n':   # złącze N: kołnierz, gwint, nakrętka, osłona z gumy
            s.walec((x, y, z), (x, y, z - .004), .0145, .0145, 20, 'R_Nikiel', (0, 1)); s.walec((x, y, z - .004), (x, y, z - .012), .0078, .0078, 14, 'R_Nikiel', (0, 0)); s.walec((x, y, z - .010), (x, y, z - .028), .0112, .0112, 6, 'R_Nikiel', (1, 1), .001); s.walec((x, y, z - .028), (x, y, z - .036), .0090, .0090, 14, 'R_Nikiel', (0, 1)); s.walec((x, y, z - .034), (x, y, z - .070), .0100, .0066, 14, 'R_Guma', (1, 1)); e = z - .068
        elif typ == 'opt':   # hermetyczna wtyczka światłowodowa z pierścieniem
            s.walec((x, y, z), (x, y, z - .006), .0135, .0135, 18, 'R_Srebrny', (0, 1)); s.walec((x, y, z - .006), (x, y, z - .030), .0125, .0118, 18, 'R_Guma', (0, 1), .001); s.walec((x, y, z - .030), (x, y, z - .056), .0088, .0056, 14, 'R_Guma', (0, 1)); e = z - .054
            if not s.lo:
                for k in range(12): t = 2 * math.pi * k / 12; s.walec((x + .0124 * math.cos(t), y + .0124 * math.sin(t), z - .009), (x + .0124 * math.cos(t), y + .0124 * math.sin(t), z - .027), .0011, .0011, 5, 'R_Guma', (0, 1))
        elif typ == 'dc':
            s.walec((x, y, z), (x, y, z - .010), .0128, .0128, 6, 'R_Nikiel', (0, 1)); s.walec((x, y, z - .010), (x, y, z - .026), .0112, .0104, 18, 'R_Nikiel', (0, 1), .001); s.walec((x, y, z - .026), (x, y, z - .046), .0082, .0062, 14, 'R_Guma', (0, 1)); e = z - .044
        elif typ == 'gnd':
            s.walec((x, y, z), (x, y, z - .014), .0030, .0030, 8, 'R_Mosiadz', (0, 1)); s.sruba((x, y, z - .003), (0, 0, -1), .0052, 'R_Mosiadz'); s.walec((x, y, z - .009), (x, y, z - .012), .0068, .0068, 12, 'R_Nikiel', (1, 1)); s.walec((x + .004, y, z - .010), (x + .004, y, z - .026), .0036, .0034, 8, 'R_Mosiadz', (1, 1)); x += .004; e = z - .024
        else:   # wolne gniazdo z zaślepką na łańcuszku
            s.walec((x, y, z), (x, y, z - .008), .0125, .0125, 18, 'R_Srebrny', (0, 1)); s.walec((x, y, z - .008), (x, y, z - .022), .0138, .0130, 18, 'R_Guma', (0, 1), .0015); return
        N = {'n': ('Radiolinia – kabel IF', 'rf'), 'opt': ('Radiolinia – światłowód', 'sfp'), 'dc': ('Radiolinia – zasilanie −48 V', 'dc'), 'gnd': ('Radiolinia – uziemienie', 'dc')}[typ]; s.ports.append(dict(id=pid, name=N[0], type=N[1], local=[round(x, 4), round(e, 4), round(-y, 4)], dir=[0, -1, 0]))

    def paski_t(s, x, z, h, y, m='R_Napis'):
        if s.lo: return
        for k in range(3): q = z + (k - 1) * h * .36; s.plask([(x + h * .42, y, q - h * .16), (x - h * .42, y, q + h * .06), (x - h * .42, y, q + h * .24), (x + h * .42, y, q + h * .02)], (0, 1, 0), m)

    def znak_hw(s, x, z, h, y):
        if s.lo: return
        for i in range(8):
            t = math.radians(-6 + 27.4 * i); c, q = math.cos(t), math.sin(t); s.plask([(x - (c * a - q * b) * h, y, z + (q * a + c * b) * h) for a, b in ((.1, 0), (.45, -.13), (.8, -.12), (.95, 0), (.8, .12), (.45, .13))], (0, 1, 0), 'R_HW')
        s.napis_t('HUAWEI', h * .55, x, z - h * .62, y, 'R_Napis')

    def goracy(s, x, z, a, y):
        """żółty trójkąt „gorąca powierzchnia”"""
        if s.lo: return
        for k, m, d in ((1, 'R_Napis', 0), (.84, 'R_Zolty', .0002)): s.plask([(x + a * k * u, y + d, z + a * k * v) for u, v in ((-.5, -.29), (.5, -.29), (0, .577))], (0, 1, 0), m)
        for q in (-.14, 0, .14): s.plask([(x + q * a - a * .025, y + .0004, z - .17 * a), (x + q * a + a * .025, y + .0004, z - .17 * a), (x + q * a + a * .045, y + .0004, z + .10 * a), (x + q * a - a * .005, y + .0004, z + .10 * a)], (0, 1, 0), 'R_Napis')


# ---------------------------------------------------------------- rura i uchwyty
def maszt(s, Rp, h):
    """rura uchwytu z zaślepką i dwiema opaskami, do których dochodzą ramiona od wieży (z = ±0,45)"""
    s.walec((0, 0, -h), (0, 0, h), Rp, Rp, 28, 'L_Rura', (1, 1)); s.walec((0, 0, h - .004), (0, 0, h + .022), Rp + .003, Rp + .002, 28, 'R_Guma', (1, 1), .004)
    for z in (-.45, .45):
        s.walec((0, 0, z - .030), (0, 0, z + .030), Rp + .005, Rp + .005, 28, 'R_Ocynk', (1, 1), .001)
        for sx in (-1, 1): s.box(min(sx * (Rp + .002), sx * (Rp + .034)), -.011, z - .028, max(sx * (Rp + .002), sx * (Rp + .034)), .011, z + .028, 'R_Ocynk', .001, 1); s.sruba((sx * (Rp + .021), .011, z), (0, 1, 0), .0088); s.sruba((sx * (Rp + .021), -.011, z), (0, -1, 0), .0088)


def szczeki(s, g, Rp, hh, L_sr, m='L_Odlew', rzedy=(-.032, .032)):
    """dwie szczęki z wycięciem w V i cztery śruby biegnące w bok, prostopadle do osi anteny"""
    v = Rp * 1.4142; w = Rp + .026; u0 = Rp * .32; u1 = v + .012
    for k in (g, -g):
        P = [(k * u0, w), (k * (u1 - .010), w), (k * u1, w - .012), (k * u1, -w + .012), (k * (u1 - .010), -w), (k * u0, -w), (k * u0, -(v - u0)), (k * v, 0), (k * u0, v - u0)]; s.pryzmat(P, -hh, hh, m)
        if not s.lo:
            for z in (-hh * .55, 0, hh * .55): s.box(min(k * (u1 - .001), k * (u1 + .006)), -w + .014, z - .003, max(k * (u1 - .001), k * (u1 + .006)), w - .014, z + .003, m)
    for z in rzedy:
        for y in (-Rp - .013, Rp + .013): s.walec((g * (u1 + .010), y, z), (-g * (u1 + L_sr), y, z), .0050, .0050, 10, 'R_Alu', (1, 1), .001); s.sruba((g * (u1 - .009), y, z), (g, 0, 0), .0088); s.sruba((-g * (u1 - .009), y, z), (-g, 0, 0), .0088); s.sruba((-g * (u1 + .001), y, z), (-g, 0, 0), .0088, podk=False)
    return u1


def ramie_vhlp(s, X, rh, yb, Rp, duze=False):
    """uchwyt Andrew ValuLine: szczęki, blok przegubu z pionową śrubą, kątownik elewacji, śruby regulacji azymutu i elewacji, odlewane ramię do piasty"""
    g = 1 if X > 0 else -1; k = 1.25 if duze else 1.0; u = szczeki(s, g, Rp, .050 * k, .075, rzedy=(-.032 * k, .032 * k)); B = lambda a, b, y0, y1, z0, z1, m='L_Odlew', bev=.0015: s.box(min(g * a, g * b), y0, z0, max(g * a, g * b), y1, z1, m, bev, 1)
    up = u + .036; yp = min(yb - .030, -.012); xh = abs(X) - rh
    B(u - .002, up + .012, yp - .016, yp + .030, -.034 * k, .034 * k); s.walec((g * up, yp + .008, -.082 * k), (g * up, yp + .008, .082 * k), .0062, .0062, 12, 'R_Alu', (1, 1), .001)
    for z in (-.050 * k, .046 * k): B(u + .008, up + .040, yp - .020, yp + .032, z - .004, z + .008)
    for z, d in ((.066 * k, 1), (-.066 * k, -1)): s.sruba((g * up, yp + .008, z - d * .012), (0, 0, d), .0098)
    a = up + .034; B(a, a + .009, yp - .046, yp + .034, -.080 * k, .096 * k, 'R_Ocynk')   # pionowa płyta elewacji
    for z in (-.055, .004, .052): s.sruba((g * a, yp + .016, z * k), (-g, 0, 0), .0085)
    if not s.lo:   # śruba regulacji elewacji w uchu na górze i śruba oczkowa azymutu
        s.walec((g * (a - .012), yp - .030, .083 * k), (g * (a - .012), yp + .058, .083 * k), .0050, .0050, 10, 'R_Alu', (1, 1), .001); s.sruba((g * (a - .012), yp + .044, .083 * k), (0, 1, 0), .0092); s.sruba((g * (a - .012), yp - .020, .083 * k), (0, -1, 0), .0092); s.walec((g * (a - .012), yp + .002, .083 * k), (g * (a - .012), yp + .018, .083 * k), .0125, .0125, 6, 'R_Alu')
        s.walec((g * (u - .006), yp + .066, -.020 * k), (g * (a - .004), yp + .014, -.020 * k), .0046, .0046, 10, 'R_Alu', (1, 1), .001); s.sruba((g * (u + .012), yp + .054, -.020 * k), (-.87 * g, .5, 0), .0082)
    w = a + .009   # odlewane ramię: trzy poziome półki i ścianka
    if xh + rh * .5 > w:
        e = xh + rh * .42; ya, yc = yb - .052, yb - .004
        for z in ((-.052, 0, .052) if not s.lo else (0,)): s.pryzmat([(g * w, yp - .040), (g * w, yp + .026), (g * (w + (e - w) * .55), max(yc - .004, yp + .002)), (g * e, yc), (g * e, ya), (g * (w + (e - w) * .4), min(ya, yp - .040))], z * k - .0035, z * k + .0035, 'L_Odlew')
        s.plyta([(g * w, -.056 * k), (g * e, -.056 * k), (g * e, .056 * k), (g * w, .056 * k)], 'y', yp - .040, yp - .033, 'L_Odlew')
        B(w - .001, w + .009, yp - .042, yp + .030, -.060 * k, .060 * k)
    return g


def uchwyt_nokia(s, X, ya, Rp):
    """uchwyt FlexiHopper: użebrowane szczęki 153 mm i pionowy łuk elewacji 292 mm z podziałką"""
    g = 1 if X > 0 else -1; m = 'L_Nokia'; u = szczeki(s, g, Rp, .0765, .058, m, (-.048, .048)); B = lambda a, b, y0, y1, z0, z1, mm=m, bev=.002: s.box(min(g * a, g * b), y0, z0, max(g * a, g * b), y1, z1, mm, bev, 2)
    xs = abs(X) - .105 - .030; B(u - .002, xs - .004, -.030, .024, -.034, .034); s.walec((g * (u + .020), -.004, -.060), (g * (u + .020), -.004, .060), .0135, .0135, 16, m, (1, 1), .002); s.walec((g * (u + .020), -.004, -.072), (g * (u + .020), -.004, .074), .0050, .0050, 10, 'R_Alu')
    P = [(ya + .004, -.146), (ya + .030, -.146)] + [(ya + .030 + .092 * math.sin(t), -.146 * math.cos(t)) for t in np.linspace(.18, math.pi - .18, 5 if s.lo else 14)] + [(ya + .030, .146), (ya + .004, .146)]
    s.plyta(P, 'x', g * xs, g * (xs + .008), m); s.plyta([(y if y < ya + .02 else y - .016, z * .90) for y, z in P], 'x', g * (xs - .0006), g * xs, 'R_Srebrny')
    if not s.lo:
        for t in np.linspace(.35, math.pi - .35, 19): c, q = math.cos(t), math.sin(t); y0, z0 = ya + .030, 0; s.box(min(g * (xs - .0012), g * xs), y0 + .080 * q - .0008, -.128 * c - .0008, max(g * (xs - .0012), g * xs), y0 + .088 * q + .0008, -.128 * c + .0008, 'R_Napis')
        for z in (-.09, .09): s.sruba((g * xs, ya + .055, z), (-g, 0, 0), .0085)
        s.walec((g * (xs - .018), ya + .012, -.150), (g * (xs - .018), ya + .012, .110), .0042, .0042, 10, 'R_Alu', (1, 1)); s.walec((g * (xs - .018), ya + .012, -.166), (g * (xs - .018), ya + .012, -.150), .0088, .0088, 6, 'R_Nikiel')   # śruba elewacji
    B(xs, abs(X) - .060, ya + .002, ya + .034, -.040, .040); B(xs, abs(X) - .060, ya + .002, ya + .012, -.085, .085)


# ---------------------------------------------------------------- anteny
def wypukly(R, y, h, n): return [(R * (1 - k / n), y - h * (1 - (1 - k / n) ** 2)) for k in range(n + 1)]


def antena_vhlp2(s, X):
    """0,6 m: Ø 658 mm, przód 259 mm przed osią rury, oś 372 mm w bok (VHLPX2-13/A); wyoblony reflektor, radom z tworzywa na zatrzaskach"""
    R, yf, yb = .329, -.259, -.035; yv = yb - .030; yr = yf + .030; rh = .100; n = 4 if s.lo else 12
    s.obrot([(rh * .7, yv + .003)] + [(r, yv - (yv - yr) * (r / R) ** 2) for r in np.linspace(rh * .75, R - .007, n)] + [(R - .003, yr - .001), (R, yr - .005), (R, yf + .006), (R - .003, yf + .001), (R - .014, yf)], X, 'L_Talerz'); s.obrot(wypukly(R - .014, yf, .012, 2 if s.lo else 6), X, 'L_Radom')
    if not s.lo:
        s.obrot([(R + .0012, yf + .020), (R + .0012, yf + .009)], X, 'R_Srebrny')
        for k in range(8):   # zatrzaski radomu na obrzeżu
            t = math.pi / 8 + 2 * math.pi * k / 8; c, q = math.cos(t), math.sin(t); s.walec((X + (R + .003) * c, yf + .032, (R + .003) * q), (X + (R + .003) * c, yf - .001, (R + .003) * q), .0052, .0052, 8, 'R_Alu'); s.leb((X + (R - .012) * c, yf - .0006, (R - .012) * q), (0, -1, 0), .0045)
    piasta(s, X, yv - .012, yb, rh, 16); return rh, yb


def piasta(s, X, y0, y1, r, n):
    """odlewana piasta z żebrami; w środku kołnierz falowodu"""
    s.obrot([(r * .45, y1), (r * .62, y1), (r * .64, y1 - .010), (r * .92, y0 + .012), (r, y0 + .010), (r, y0)], X, 'L_Odlew', 40); s.obrot([(0, y1 - .002), (r * .45, y1 - .002)], X, 'R_Alu', 40)
    if s.lo: return
    for k in range(n):
        t = 2 * math.pi * k / n; d = Vector((math.cos(t), math.sin(t))); q = Vector((-d.y, d.x)) * .0028; P = [(r * .60, y1 - .003), (r * .985, y0 + .020), (r * .985, y0 + .008), (r * .60, y0 + .008)]; F = lambda p, w: (X + d.x * p[0] + w * q.x, p[1], d.y * p[0] + w * q.y)
        for w in (-1, 1): s.plask([F(p, w) for p in P], (q.x * w, 0, q.y * w), 'L_Odlew')
        s.plask([F(P[0], 1), F(P[1], 1), F(P[1], -1), F(P[0], -1)], (d.x, 1.5, d.y), 'L_Odlew'); s.plask([F(P[1], 1), F(P[2], 1), F(P[2], -1), F(P[1], -1)], (d.x, 0, d.y), 'L_Odlew')
        t += math.pi / n; s.leb((X + r * .90 * math.cos(t), y0 + .0135, r * .90 * math.sin(t)), (0, 1, 0), .0048)


def antena_vhlp4(s, X):
    """1,2 m: Ø 1291 mm, przód 767 mm przed rurą, długość 748 mm, oś 407 mm w bok (VHLP4-7W/E); walcowa osłona z czterech blach, płócienny radom, 24 i 32 śruby"""
    R, yf, yb = .6455, -.767, -.019; ys = yf + .455; yv = yb - .055; rh = .180; n = 5 if s.lo else 16; q = R - .016
    s.obrot([(rh * .7, yv + .004)] + [(r, yv - (yv - ys - .012) * (r / R) ** 2) for r in np.linspace(rh * .8, q, n)] + [(R, ys + .010), (R, ys - .003), (q, ys - .004)], X, 'L_Talerz', 72); s.obrot([(q, ys - .004), (q, yf + .024)], X, 'L_Talerz', 72)
    s.obrot([(q, yf + .024), (R - .002, yf + .023), (R, yf + .020), (R, yf + .003), (R - .003, yf), (R - .024, yf)], X, 'L_Talerz', 72); s.obrot([(R - .024, yf + .0005), (R - .026, yf + .003)] + [(r, yf + .003) for r in ((R * .5, 0) if s.lo else (R * .75, R * .5, R * .25, 0))], X, 'L_Plotno', 72)
    if not s.lo:
        for N, y, d in ((24, yf + .023, 1), (32, ys + .010, 1), (32, ys - .004, -1)):
            for k in range(N): t = 2 * math.pi * (k + .5) / N; s.sruba((X + (R - .008) * math.cos(t), y, (R - .008) * math.sin(t)), (0, d, 0), .0056, 'R_Alu')
        for k in range(24): t = 2 * math.pi * k / 24; s.leb((X + (R - .012) * math.cos(t), yf, (R - .012) * math.sin(t)), (0, -1, 0), .0060)
        for k in range(4):   # łączenia blach osłony: nakładka i dwa rzędy nitów
            for dt in (-.030, .030):
                t = math.pi / 4 + k * math.pi / 2 + dt
                for y in np.linspace(yf + .050, ys - .030, 6): s.leb((X + (q + .002) * math.cos(t), float(y), (q + .002) * math.sin(t)), (math.cos(t), 0, math.sin(t)), .0050)
            t0 = math.pi / 4 + k * math.pi / 2; T = [t0 - .042, t0 - .014, t0 + .014, t0 + .042]
            for a, b in zip(T, T[1:]): s.plask([(X + (q + .002) * math.cos(t), y, (q + .002) * math.sin(t)) for t, y in ((a, yf + .026), (b, yf + .026), (b, ys - .006), (a, ys - .006))], (math.cos(t0), 0, math.sin(t0)), 'L_Talerz')
    piasta(s, X, yv - .020, yb, rh, 18); return rh, yb


def zastrzal(s, X, rh, yb, Rp):
    """boczny zastrzał anteny 1,2 m: rura od wspornika po dalszej stronie piasty do obejmy na rurze"""
    g = 1 if X > 0 else -1; a = (X + g * rh * .80, yb - .010, -rh * .62); b = (g * (Rp + .020), -.036, -.60); s.box(min(a[0] - .030, a[0] + .030), yb - .040, a[2] - .040, a[0] + .030, yb - .034, a[2] + .040, 'R_Ocynk', .001, 1); s.walec((a[0], yb - .034, a[2]), (a[0], yb + .008, a[2]), .008, .008, 10, 'R_Alu'); s.walec(a, b, .0190, .0190, 14, 'R_Ocynk')
    for z in (-.60,): s.walec((0, 0, z - .026), (0, 0, z + .026), Rp + .006, Rp + .006, 24, 'R_Ocynk', (1, 1), .001); s.box(min(g * Rp, g * (Rp + .045)), -.046, z - .026, max(g * Rp, g * (Rp + .045)), .008, z + .026, 'R_Ocynk', .001, 1); s.sruba((g * (Rp + .045), -.036, z), (g, 0, 0), .0105)


def antena_nokia30(s, X, ya=-.127, R=.195, m='L_Nokia', rad='L_Radom'):
    """0,3 m: Ø 390 mm, głębokość 165 mm, tył 127 mm przed osią rury, oś 272 mm w bok (Nokia, rys. 49)"""
    k = R / .195; y = lambda d: ya - d; s.obrot([(.040, y(0)), (.0925 * k, y(0)), (.0925 * k, y(.024)), (.112 * k, y(.036)), (.150 * k, y(.062)), (.171 * k, y(.092)), (.184 * k, y(.122)), (R - .001, y(.126)), (R, y(.130)), (R, y(.158)), (R - .004, y(.163)), (R - .012, y(.165))], X, m); s.obrot(wypukly(R - .012, y(.165), .008, 2 if s.lo else 6), X, rad)
    if not s.lo:
        for j in range(6): t = math.pi / 6 + j * math.pi / 3; c, q = math.cos(t), math.sin(t); s.leb((X + R * c, y(.144), R * q), (c, 0, q), .0045)


def antena_ericsson(s, X, R, H, W, ya=-.127):
    """antena kompaktowa MINI-LINK: reflektor z płytkim kołnierzem i rama, w którą wpina się RAU (cztery zatrzaski, ucho do podnoszenia)"""
    g = .250 if R > .25 else .165; yf = ya - g; yv = ya - .026; yr = yf + .034; n = 4 if s.lo else 12; r0 = .085
    s.obrot([(r0 * .6, yv + .002)] + [(r, yv - (yv - yr) * (r / R) ** 2) for r in np.linspace(r0 * .7, R - .008, n)] + [(R - .002, yr - .002), (R, yr - .006), (R, yf + .005), (R - .004, yf), (R - .014, yf)], X, 'L_Talerz'); s.obrot(wypukly(R - .014, yf, .010, 2 if s.lo else 6), X, 'L_Radom'); s.obrot([(.040, ya), (.078, ya), (.085, ya - .010), (.085, yv - .006)], X, 'L_Odlew', 32)
    s.skrzynia(X, W + .022, -H / 2 - .010, H / 2 + .006, ya - .016, ya + .001, .022, 'L_Odlew', .003)   # rama
    s.plyta([(X - .020, H / 2), (X + .020, H / 2), (X + .013, H / 2 + .052), (X - .013, H / 2 + .052)], 'y', ya - .014, ya - .008, 'L_Odlew')
    for sx in (-1, 1):
        for z in (-H * .28, H * .28):
            a, b = sorted((X + sx * (W / 2 + .002), X + sx * (W / 2 + .013))); s.box(a, ya - .010, z - .016, b, ya + .034, z + .016, 'R_Alu', .002, 1); c, d = sorted((X + sx * (W / 2 - .008), X + sx * (W / 2 + .013))); s.box(c, ya + .030, z - .012, d, ya + .036, z + .012, 'R_Alu', .001, 1)
            if not s.lo: s.sruba((X + sx * (W / 2 + .013), ya + .010, z), (sx, 0, 0), .0062)
    return yf


def ramie_ericsson(s, X, W, ya, Rp):
    """mocowanie MINI-LINK: dwuczęściowe szczęki z czterema śrubami, przegub i odlewany wspornik z półkami do ramy"""
    g = 1 if X > 0 else -1; u = szczeki(s, g, Rp, .046, .062, rzedy=(-.030, .030)); B = lambda a, b, y0, y1, z0, z1, m='L_Odlew', bev=.002: s.box(min(g * a, g * b), y0, z0, max(g * a, g * b), y1, z1, m, bev, 1); e = abs(X) - W / 2 - .008
    B(u - .002, u + .016, -.034, .026, -.052, .052); y0, y1 = ya - .014, -.020
    for z in (-.044, 0, .044) if not s.lo else (0,): s.pryzmat([(g * (u + .010), -.030), (g * (u + .010), .020), (g * (u + .040), .010), (g * (e + .030), ya + .001), (g * (e + .030), y0), (g * (u + .034), -.052)], z - .0035, z + .0035, 'L_Odlew')
    B(u + .006, e + .034, y0 - .004, y0 + .004, -.060, .060); s.walec((g * (u + .028), -.008, -.070), (g * (u + .028), -.008, .074), .0060, .0060, 12, 'R_Alu', (1, 1), .001); s.sruba((g * (u + .028), -.008, .052), (0, 0, 1), .0098)
    if not s.lo: s.walec((g * (u + .010), .034, .024), (g * (u + .062), -.046, .024), .0046, .0046, 10, 'R_Alu', (1, 1), .001); s.sruba((g * (u + .018), .022, .024), (-.5 * g, .85, 0), .0080)


# ---------------------------------------------------------------- jednostki zewnętrzne: przód (falowód) w y = y0, tył zwrócony w +y
def panel_dolny(s, X, W, z0, y0, y1, h, m):
    """wnęka gniazd między dwiema nóżkami obudowy; zwraca wysokość sufitu wnęki"""
    for sx in (-1, 1): a, b = sorted((X + sx * W / 2, X + sx * (W / 2 - .020))); s.box(a, y0 + .006, z0, b, y1 - .003, z0 + h + .004, m, .003, 2)
    s.box(X - W / 2 + .018, y0 + .004, z0 + .004, X + W / 2 - .018, y0 + .016, z0 + h + .004, m, .002, 1); return z0 + h


def rau1(s, X, y0):
    """RAU1: 411 × 326 × 144 mm z uchwytem; dwuczęściowa obudowa, trapezowy uchwyt, duży napis"""
    H, W, D = .411, .326, .144; zb = -.165; zt = zb + .322; y1 = y0 + D; m = 'L_Rau'; hp = .030; s.skrzynia(X, W, zb + hp, zt, y0, y0 + .030, .016, m, .003); s.skrzynia(X, W - .008, zb + hp, zt - .003, y0 + .029, y1, .022, m, .014); z = panel_dolny(s, X, W - .008, zb, y0, y1, hp, m); yc = y0 + .075
    s.wyjscie('if', X - .055, yc, z, 'n'); s.wyjscie('gnd', X + .020, yc, z, 'gnd'); s.wyjscie('', X + .072, yc, z, 'kor') if not s.lo else 0
    P = [(X - .105, zt - .004), (X - .052, zb + H - .004), (X + .052, zb + H - .004), (X + .105, zt - .004)]; I = [(X + .078, zt - .004), (X + .040, zb + H - .026), (X - .040, zb + H - .026), (X - .078, zt - .004)]; s.plyta(P + I, 'y', y0 + .012, y0 + .034, m)
    s.box(X - W / 2 + .004, y0 + .0295, zb + .075, X + W / 2 - .004, y0 + .0335, zb + .079, 'R_Srebrny') if not s.lo else 0
    s.napis_t('ERICSSON', .021, X + .020, .000, y1 + .0004, 'R_Napis'); s.paski_t(X - .084, 0, .030, y1 + .0004); s.napis_t('RADIO CABLE', .0055, X - .055, zb + hp + .010, y1 + .0004, 'R_Napis'); s.napis_t('ALIGNMENT', .0055, X + .072, zb + hp + .010, y1 + .0004, 'R_Napis')
    if not s.lo:
        for sx in (-1, 1):
            for q in (-.10, .0, .10): s.leb((X + sx * W / 2, y0 + .015, q), (sx, 0, 0), .0045)


def rau2(s, X, y0):
    """RAU2: 321 × 260 × 97 mm z uchwytem; gładka pokrywa, łukowy uchwyt, na dole ukośny pasek z gniazdami"""
    H, W, D = .321, .260, .097; zb = -.140; zt = zb + .268; y1 = y0 + D; m = 'L_Rau'; hp = .028; s.skrzynia(X, W, zb + hp, zt, y0, y0 + .022, .018, m, .003); s.skrzynia(X, W - .006, zb + hp, zt - .002, y0 + .021, y1, .020, m, .010); z = panel_dolny(s, X, W - .006, zb, y0, y1, hp, m); yc = y0 + .052
    s.wyjscie('if', X - .045, yc, z, 'n'); s.wyjscie('gnd', X + .015, yc, z, 'gnd'); s.wyjscie('', X + .062, yc, z, 'kor') if not s.lo else 0
    n = 5 if s.lo else 16; T = np.linspace(.0, math.pi, n); O = [(X - .118 * math.cos(t), zt - .010 + (zb + H - zt + .010) * math.sin(t) ** .8) for t in T]; I = [(X + .084 * math.cos(t), zt - .006 + (zb + H - zt - .012) * math.sin(t) ** .7) for t in T]; s.plyta(O + I, 'y', y0 + .010, y0 + .030, m)
    if not s.lo:
        for sx in (-1, 1): s.sruba((X + sx * .100, y0 + .030, zt + .008), (0, 1, 0), .0068)
        s.plask([(X - W / 2 + .026, y1 + .0003, zb + hp + .004), (X + W / 2 - .026, y1 + .0003, zb + hp + .004), (X + W / 2 - .026, y1 + .0003, zb + hp + .030), (X - W / 2 + .026, y1 + .0003, zb + hp + .030)], (0, 1, 0), 'L_Bialy')
        for x in (-.090, .090): s.leb((X + x, y1 + .0003, zb + hp + .017), (0, 1, 0), .0036)
    s.napis_t('ERICSSON', .0105, X - .058, zt - .030, y1 + .0004, 'R_Napis'); s.paski_t(X - .108, zt - .030, .017, y1 + .0004); s.napis_t('RADIO CABLE', .0052, X - .045, zb + hp + .017, y1 + .0006, 'R_Napis'); s.napis_t('ALIGNMENT', .0052, X + .055, zb + hp + .017, y1 + .0006, 'R_Napis')


def ml6352(s, X, y0):
    """MINI-LINK 6352: 321 × 259 × 108 mm, 18 pionowych żeber, pięć gniazd od spodu (O&M, trzy ruchowe, −48 V / PoE)"""
    H, W, D = .321, .259, .108; zb = -.140; zt = zb + .270; y1 = y0 + D; m = 'L_Bialy'; hp = .030; yk = y1 - .030; s.skrzynia(X, W, zb + hp, zt, y0, y0 + .040, .020, m, .004); s.skrzynia(X, W - .008, zb + hp, zt - .004, y0 + .039, yk, .018, m, .005); z = panel_dolny(s, X, W - .008, zb, y0, y1 - .006, hp, m); yc = y0 + .055
    s.box(X - W / 2 + .006, yk - .002, zb + hp + .001, X + W / 2 - .006, y1 - .004, zb + hp + .044, m, .004, 2)
    for sx in (-1, 1): a, b = sorted((X + sx * (W / 2 - .006), X + sx * (W / 2 - .024))); s.box(a, yk - .002, zb + hp + .03, b, y1 - .004, zt - .008, m, .004, 2)
    n = 8 if s.lo else 18
    for i in range(n): x = X - .096 + .192 * i / (n - 1); s.zebro(x, zb + hp + .040, x, zt - .006, yk - .001, y1, .0034, m, .010)
    q = 5 if s.lo else 16; T = np.linspace(0, math.pi, q); O = [(X - .112 * math.cos(t), zt - .012 + (zb + H - zt + .012) * math.sin(t) ** .75) for t in T]; I = [(X + .080 * math.cos(t), zt - .006 + (zb + H - zt - .010) * math.sin(t) ** .7) for t in T]; s.plyta(O + I, 'y', y0 + .040, y0 + .062, m)
    s.wyjscie('opt', X - .030, yc, z, 'opt'); s.wyjscie('dc', X + .078, yc, z, 'dc')
    if not s.lo:
        for x in (-.078, 0.004, .040): s.wyjscie('', X + x, yc, z, 'kor')
        s.uziom_(X + .100, y0 + .024, z)
        for sx in (-1, 1):
            for zz in (zt - .014, zb + hp + .012): s.leb((X + sx * (W / 2 - .014), y1 - .004, zz), (0, 1, 0), .0052)
            s.sruba((X + sx * .096, y0 + .062, zt + .010), (0, 1, 0), .0075)
            for zz in (-.052, .060): a, b = sorted((X + sx * W / 2, X + sx * (W / 2 + .003))); s.box(a, y0 + .008, zz - .017, b, y0 + .036, zz + .017, m, .002, 1); s.leb((X + sx * (W / 2 + .003), y0 + .015, zz), (sx, 0, 0), .0036); s.leb((X + sx * (W / 2 + .003), y0 + .029, zz), (sx, 0, 0), .0036)
    s.napis_t('ERICSSON', .0100, X + .010, zb + hp + .020, y1 - .0036, 'R_Srebrny'); s.paski_t(X - .042, zb + hp + .020, .016, y1 - .0036, 'R_Srebrny')


def flexihopper(s, X, y0):
    """FlexiHopper 18–26 GHz: 210 × 230 mm, z kołnierzem filtra 170 mm, żebra łuskowe, półokrągły uchwyt 45 mm od spodu, dwa złącza Flexbus"""
    W, H, D = .210, .230, .170; y1 = y0 + D; ys = y1 - .100; yk = y1 - .030; m = 'L_Nokia'; zb, zt = -H / 2, H / 2; s.obrot([(.030, ys + .002), (.066, ys + .002), (.066, y0 + .012), (.074, y0 + .010), (.074, y0)], X, m, 36)
    s.skrzynia(X, W, zb, zt, ys, yk, .020, m, .008); s.box(X - W / 2 + .012, yk - .002, zb + .006, X + W / 2 - .012, y1 - .006, zb + .040, m, .004, 2)
    if s.lo:
        for i in range(6): x = X - .080 + .032 * i; s.zebro(x, zb + .044, x, zt - .012, yk - .001, y1, .010, m)
    else:
        for i in range(9):   # rzędy wydłużonych łusek, co drugi przesunięty o pół
            x = X - .084 + .021 * i; z = zb + .046 - (.0125 if i % 2 else 0)
            while z < zt - .012:
                a, b = max(z, zb + .045), min(z + .021, zt - .010)
                if b - a > .006: c = (a + b) / 2; h = (b - a) / 2; s.plyta([(x, a), (x + .0048, c - h * .45), (x + .0048, c + h * .45), (x, b), (x - .0048, c + h * .45), (x - .0048, c - h * .45)], 'y', yk - .001, y1, m)
                z += .025
        for sx in (-1, 1): s.zebro(X + sx * (W / 2 - .008), zb + .03, X + sx * (W / 2 - .008), zt - .012, yk - .001, y1 - .004, .004, m, .010)
        for a in range(4): t = math.pi / 4 + a * math.pi / 2; s.sruba((X + .062 * math.cos(t), y0 + .012, .062 * math.sin(t)), (0, 1, 0), .0060)
    s.napis_t('NOKIA', .0125, X, zb + .022, y1 - .0056, 'R_Napis'); n = 6 if s.lo else 16; s.rura([(X - .078 * math.cos(t), yk - .012, zb + .004 - .049 * math.sin(t)) for t in np.linspace(0, math.pi, n)], .0065, 8, m); yc = ys + .024
    s.wyjscie('if', X - .036, yc, zb, 'n'); s.wyjscie('gnd', X + .050, yc, zb, 'gnd'); s.wyjscie('', X + .004, yc, zb, 'kor') if not s.lo else 0


def xmc2(s, X, y0):
    """Huawei XMC-2 (13/15/18/23 GHz): 222 × 222 × 75 mm, żebra na ukos, uchwyt u góry, cztery zatrzaski, od spodu IF, RSSI i uziemienie"""
    W, D = .222, .075; h = W / 2; y1 = y0 + D; yk = y0 + .046; m = 'L_HW'; s.skrzynia(X, W, -h, h, y0, y0 + .020, .014, m, .003); s.skrzynia(X, W - .010, -h + .005, h - .005, y0 + .019, yk, .012, m, .004); a = h - .009; n = 9 if s.lo else 25
    for i in range(n):
        c = -2 * a + 4 * a * (i + 1) / (n + 1); xa, xb = max(-a, c - a), min(a, c + a); pl = 0
        if xb - xa > .012: s.zebro(X + xa, c - xa, X + xb, c - xb, yk - .001, y1, .0026 if not s.lo else .005, m, .006)
    s.luk(X, y0 + .030, h - .006, .150, .040, .0058, m, 14, .45); yc = y0 + .033
    for sx in (-1, 1):
        for z in (-.066, .066):
            q, w = sorted((X + sx * (h - .004), X + sx * (h + .012))); s.box(q, y0 - .006, z - .013, w, y0 + .032, z + .013, 'R_Alu', .002, 1)
            if not s.lo: s.walec((X + sx * (h + .012), y0 + .022, z - .015), (X + sx * (h + .012), y0 + .022, z + .015), .0042, .0042, 8, 'R_Nikiel')
    s.wyjscie('if', X - .042, yc, -h + .003, 'n'); s.wyjscie('gnd', X + .066, yc, -h + .003, 'gnd'); s.wyjscie('', X + .012, yc, -h + .003, 'kor') if not s.lo else 0
    if not s.lo: s.box(X - .036, y1 - .012, -.022, X + .036, y1 + .0006, .026, 'R_Naklejka', .002, 1); s.znak_hw(X, .010, .015, y1 + .0010); s.napis_t('RTN XMC-2', .0055, X, -.014, y1 + .0010, 'R_Napis')


def rtn380(s, X, y0):
    """Huawei RTN 380AX: 265 × 320 × 73 mm, 22 pionowe żebra na całej wysokości, łukowy uchwyt, uszy po bokach, gniazda z zaślepkami na łańcuszkach"""
    W, H, D = .265, .320, .073; zb, zt = -.170, .150; y1 = y0 + D; yk = y0 + .036; m = 'L_HW'; s.skrzynia(X, W, zb, zt, y0, yk, .012, m, .003); n = 9 if s.lo else 22
    for i in range(n):
        x = X - W / 2 + .006 + (W - .012) * i / (n - 1); dol = zb + .062 if i == 0 else zb + .004; s.zebro(x, dol, x, zt - .004, yk - .001, y1, .0030, m, .008)
        if not s.lo and 0 < i < n - 1:
            for z in (zb + .028, zb + .076): s.box(x - .0028, y1 - .010, z - .004, x + .0028, y1 + .0008, z + .004, m, .001, 1)
    s.skrzynia(X, W - .02, zb + .006, zb + .050, yk - .002, yk + .012, .006, m, .002); O = [(X - .098 * math.cos(t), zt - .006 + .052 * math.sin(t) ** .85) for t in np.linspace(0, math.pi, 5 if s.lo else 16)]; I = [(X + .074 * math.cos(t), zt - .006 + .040 * math.sin(t) ** .85) for t in np.linspace(0, math.pi, 5 if s.lo else 16)]; s.plyta(O + I, 'y', y0 + .018, y0 + .040, m)
    for sx in (-1, 1):
        for z in (-.055, .065):
            a, b = sorted((X + sx * (W / 2 - .002), X + sx * (W / 2 + .014))); s.box(a, y0 + .002, z - .010, b, y0 + .024, z + .010, m, .004, 2); s.sruba((X + sx * (W / 2 + .007), y0 + .024, z), (0, 1, 0), .0058)
    yc = y0 + .038; s.wyjscie('dc', X + .106, yc, zb + .002, 'dc'); s.wyjscie('opt', X - .001, yc, zb + .002, 'opt')
    if not s.lo:
        for x in (.034, -.050, -.100): s.wyjscie('', X + x, yc, zb + .002, 'kor'); s.rura([(X + x + .013, yc + .006, zb), (X + x + .020, yc + .009, zb - .010), (X + x + .014, yc + .007, zb - .017)], .0009, 5, 'R_Nikiel')
        s.walec((X + .074, yc, zb + .002), (X + .074, yc, zb - .012), .0062, .0062, 6, 'R_Srebrny'); s.uziom_(X - .118, y0 + .012, zb + .001)
        s.box(X - W / 2 + .002, yk - .002, zb + .010, X - W / 2 + .016, yk + .016, zb + .054, m, .002, 1)
        for z in (zb + .022, zb + .042): s.sruba((X - W / 2 + .009, yk + .016, z), (0, 1, 0), .0050, 'R_Mosiadz')


def ubt(s, X, y0):
    """Nokia Wavence UBT-S: 240 × 220 × 80 mm; żebra schodzące się do okrągłej pokrywy, szeroki uchwyt, pięć czarnych gniazd (zasilanie i Port 1–4)"""
    H, W, D = .240, .220, .080; zb, zt = -H / 2, H / 2; y1 = y0 + D; yk = y0 + .046; m = 'L_Nokia'; s.skrzynia(X, W, zb, zt, y0, yk, .010, m, .003); r0 = .036; k = H / W; st = .024 if s.lo else .0098; zp = zb + .038
    n = int((W / 2 - .008) / st)
    for i in range(-n, n + 1):   # sektory górny i dolny – żebra pionowe
        x = i * st; q = max(math.sqrt(max(r0 ** 2 - x * x, 0)), abs(x) * k * .97 + .002); s.zebro(X + x, q, X + x, zt - .004, yk - .001, y1, .0034, m, .006)
        if -q > zp + .008: s.zebro(X + x, -q, X + x, zp, yk - .001, y1, .0034, m, .003)
    n = int((H / 2 - .010) / st)
    for i in range(-n, n + 1):   # sektory boczne – żebra poziome
        z = (i + .5) * st; q = max(math.sqrt(max(r0 ** 2 - z * z, 0)), abs(z) / k * 1.03 + .003)
        for sx in (-1, 1):
            if z > zp - .004: s.zebro(X + sx * q, z, X + sx * (W / 2 - .003), z, yk - .001, y1, .0034, m, .005)
    s.walec((X, yk, 0), (X, y1 - .002, 0), r0 - .002, r0 - .004, 30, m, (0, 1), .002); s.plask([(X + a, y1 - .0014, b) for a, b in ((-.0015, -r0 * .8), (.0015, -r0 * .8), (.0015, r0 * .8), (-.0015, r0 * .8))], (0, 1, 0), 'R_Srebrny')
    X5 = [.084, .042, 0, -.042, -.084]; yc = y0 + .044
    for i, x in enumerate(X5):   # nakładki nad gniazdami i czarne wtyki
        s.box(X + x - .0165, yk - .002, zb + .002, X + x + .0165, y1 - .004, zp + (.004 if i else .012), m, .003, 1); s.box(X + x - .0180, y0 + .010, zb - .024, X + x + .0180, y1 - .002, zb + .003, 'R_Guma', .005, 2); s.napis_t('PWR' if i == 0 else 'Port %d' % i, .0062, X + x, zb + .012, y1 - .0036, 'R_Srebrny')
    for pid, i, t in (('dc', 0, 'dc'), ('opt', 1, 'opt')): s.wyjscie(pid, X + X5[i], yc, zb - .022, t)
    s.goracy(X + X5[1], zb + .028, .017, y1 - .0036)
    for sx in (-1, 1):
        for z in (zt - .008, zb + .008, .078, -.070): a, b = sorted((X + sx * (W / 2 - .004), X + sx * (W / 2 + .008))); s.box(a, y0 + .006, z - .009, b, y0 + .030, z + .009, m, .003, 1); s.sruba((X + sx * (W / 2 + .001), y0 + .030, z), (0, 1, 0), .0052)
    s.luk(X, y0 + .036, zt - .010, .190, .042, .0060, m, 16, .60)
    if not s.lo: s.walec((X + .062, y1 - .004, .072), (X + .062, y1 + .006, .072), .0075, .0068, 14, 'R_Nikiel'); s.box(X + .040, y1 + .004, .066, X + .064, y1 + .009, .071, 'R_Guma', .001, 1)


def uziom_(s, x, y, z): s.walec((x, y, z), (x, y, z - .010), .0028, .0028, 8, 'R_Mosiadz', (0, 1)); s.sruba((x, y, z - .003), (0, 0, -1), .0046, 'R_Mosiadz')


L.uziom_ = uziom_


# ---------------------------------------------------------------- zestawy
def zestaw(typ, odu):
    def dla(g):
        def f(s):
            Rp = .0575 if typ == 'a12' else RURA; maszt(s, Rp, .68 if typ == 'a12' else .60)
            if typ == 'a06': X = g * .372; rh, yb = antena_vhlp2(s, X); ramie_vhlp(s, X, rh, yb, Rp); odu(s, X, yb)
            elif typ == 'a12': X = g * .407; rh, yb = antena_vhlp4(s, X); ramie_vhlp(s, X, rh, yb, Rp, True); zastrzal(s, X, rh, yb, Rp); odu(s, X, yb)
            elif typ == 'n03': X = g * .272; antena_nokia30(s, X); uchwyt_nokia(s, X, -.127, Rp); odu(s, X, -.127)
            elif typ == 'a03': X = g * .272; antena_nokia30(s, X, -.127, .195, 'L_Talerz'); s.obrot([(.040, -.105), (.070, -.105), (.092, -.127), (.092, -.150)], X, 'L_Odlew', 36); ramie_vhlp(s, X, .080, -.105, Rp); odu(s, X, -.105)
            else: R, H, W, X = {'e06d': (.330, .322, .326, g * .290), 'e06': (.330, .268, .260, g * .272), 'e03': (.190, .270, .259, g * .272)}[typ]; antena_ericsson(s, X, R, H * .86, W, -.127); ramie_ericsson(s, X, W, -.127, Rp); odu(s, X, -.127)
        return f
    return dla


Z = {'rl_minilink_e': zestaw('e06d', rau1), 'rl_flexihopper': zestaw('n03', flexihopper), 'rl_minilink_tn': zestaw('e06', rau2), 'rl_rtn950': zestaw('a06', xmc2), 'rl_ml6352': zestaw('e03', ml6352), 'rl_wavence': zestaw('a03', ubt), 'rl_tn7': zestaw('a12', rau2), 'rl_rtn13': zestaw('a12', xmc2), 'rl_eband6': zestaw('a06', rtn380)}


def ramie(s):
    """ramię od rury uchwytu do wieży: 1 m wzdłuż −y, w grze skalowane do odległości (zwykle ok. 0,4 m – stąd dzielenie wymiarów wzdłuż ramienia)"""
    d = 1 / .4; s.walec((0, -.040 * d, 0), (0, -1, 0), .0245, .0245, 16, 'R_Ocynk', (0, 1))
    s.box(-.074, -.052 * d, -.034, .074, -.040 * d, .034, 'R_Ocynk', .002, 1); s.box(-.050, -.054 * d - .010, -.040, -.043, -.040 * d, .040, 'R_Ocynk'); s.box(.043, -.054 * d - .010, -.040, .050, -.040 * d, .040, 'R_Ocynk')
    s.box(-.070, -1, -.055, .070, -1 + .010 * d, .055, 'R_Ocynk', .002, 1); s.box(-.070, -1 + .070 * d, -.055, .070, -1 + .080 * d, .055, 'R_Ocynk', .002, 1)
    if s.lo: return
    for sx in (-1, 1):
        for z in (-.038, .038): s.walec((sx * .056, -1 - .010 * d, z), (sx * .056, -1 + .105 * d, z), .0050, .0050, 8, 'R_Alu'); s.walec((sx * .056, -1 + .080 * d, z), (sx * .056, -1 + .088 * d, z), .0098, .0098, 6, 'R_Alu'); s.walec((sx * .056, -1 + .088 * d, z), (sx * .056, -1 + .096 * d, z), .0098, .0098, 6, 'R_Alu')


# ---------------------------------------------------------------- maszt na ścianie firmy (łącza biznesowe)
SCIANA = .45   # oś masztu przed ścianą; ściana po stronie +y


def firma_uchwyt(s):
    """wspornik ścienny: blacha na czterech kotwach, dwa ramiona z kątownika, zastrzał i obejma U-bolt na rurę 76 mm"""
    m = 'R_Ocynk'; s.box(-.13, SCIANA - .008, -.15, .13, SCIANA, .15, m, .003, 1)
    for sx in (-1, 1):
        x = sx * .062; s.box(x - .022, .030, -.003, x + .022, SCIANA - .008, .003, m, .001, 1); s.box(x + sx * .018, .030, -.040, x + sx * .022, SCIANA - .008, .003, m)
        s.walec((x + sx * .012, .075, -.012), (x + sx * .012, SCIANA - .010, -.128), .011, .011, 10, m, (0, 0))
        if not s.lo:
            for z in (-.115, .115): s.sruba((sx * .100, SCIANA - .008, z), (0, -1, 0), .0115); s.walec((sx * .100, SCIANA - .008, z), (sx * .100, SCIANA - .045, z), .006, .006, 8, 'R_Alu')
    s.box(-.088, .034, -.032, .088, .042, .032, m, .002, 1)
    for z in (-.018, .018):   # pręt w kształcie U wokół rury
        n = 5 if s.lo else 14; s.rura([(-.044, .066, z), (-.044, 0, z)] + [(-.044 * math.cos(t), -.044 * math.sin(t), z) for t in np.linspace(0, math.pi, n)[1:-1]] + [(.044, 0, z), (.044, .066, z)], .0052, 8, 'R_Alu')
        for sx in (-1, 1): s.sruba((sx * .044, .042, z), (0, 1, 0), .0098)


def firma_rura(s):
    """odcinek masztu 1 m (w grze rozciągany w pionie) z przewodem uziemiającym (kable anteny układa gra)"""
    s.walec((0, 0, 0), (0, 0, 1), .034, .034, 24, 'L_Rura', (1, 0)); s.walec((-.012, .0385, 0), (-.012, .0385, 1), .0040, .0040, 8, 'R_Zielony', (0, 0))


def firma_opaska(s):
    """opaska stalowa trzymająca kable przy maszcie"""
    s.walec((0, 0, -.006), (0, 0, .006), .0355, .0355, 20, 'R_Nikiel', (1, 1)); s.box(-.022, .030, -.006, .022, .048, .006, 'R_Nikiel', .002, 1)


def firma_czub(s):
    """iglica odgromowa na boku masztu"""
    s.walec((-.052, .010, -.40), (-.052, .010, 1.10), .0080, .0080, 10, 'R_Alu', (1, 1)); s.walec((-.052, .010, 1.10), (-.052, .010, 1.22), .0080, .0012, 10, 'R_Alu', (0, 1))
    for z in (-.34, -.12): s.walec((0, 0, z - .014), (0, 0, z + .014), .0370, .0370, 20, 'R_Ocynk', (1, 1)); s.box(-.068, -.010, z - .014, -.030, .026, z + .014, 'R_Ocynk', .002, 1)
    s.walec((0, 0, -.004), (0, 0, .014), .0375, .0365, 24, 'R_Guma', (1, 1), .003)


def firma_skrzynka(s):
    """hermetyczna skrzynka 400 × 500 × 200 mm na ścianie, otwarty front (drzwi to osobny model): zasilacz −48 V, bezpieczniki, modem z gniazdami od spodu,
    listwa zaciskowa i dławiki; front w stronę −y, ściana y = SCIANA. Gniazda (z = −0,07) i dławiki muszą się zgadzać z bizBoxPt() w bizlink.cpp"""
    y1 = SCIANA; y0 = y1 - .20; b = 'L_Bialy'; f = y0 + .020; w = .20; h = .25; g = .004
    s.box(-w, y1 - .012, -h, w, y1 - .006, h, b)                                                     # plecy
    s.box(-w, f, -h, -w + g, y1 - .010, h, b, .001, 1); s.box(w - g, f, -h, w, y1 - .010, h, b, .001, 1)
    s.box(-w, f, h - g, w, y1 - .010, h, b, .001, 1); s.box(-w, f, -h, w, y1 - .010, -h + g, b, .001, 1)
    s.box(-.215, y0 - .006, .257, .215, y1, .266, b, .003, 1)                                         # daszek
    for sx in (-1, 1): s.box(min(sx * .176, sx * w), f - .001, -h, max(sx * .176, sx * w), f + .002, h, b); s.box(min(sx * .180, sx * .186), f - .005, -.236, max(sx * .180, sx * .186), f, .236, 'R_Guma')   # kołnierz i uszczelka
    for sz in (-1, 1): s.box(-.186, f - .005, min(sz * .230, sz * .236), .186, f, max(sz * .230, sz * .236), 'R_Guma')
    for i, x in enumerate((-.12, -.06, 0, .06)):   # dławiki kablowe od spodu
        s.walec((x, y1 - .10, -.25), (x, y1 - .10, -.268), .016, .016, 6, 'R_Guma', (0, 1)); s.walec((x, y1 - .10, -.268), (x, y1 - .10, -.284), .0125, .0100, 14, 'R_Guma', (0, 1))
    s.walec((-.12, y1 - .010, -.45), (-.12, y1, -.45), .022, .026, 16, b, (1, 0)); s.rura([(.06, y1 - .10, -.28), (.06, y1 - .10, -.34), (.14, y1 - .03, -.40), (.14, y1 - .018, -.60), (.14, y1 - .018, -1.30)], .0045, 8, 'R_Zielony')
    p = y1 - .014; s.box(-.185, p - .002, -.225, .185, p, .235, 'R_Ocynk')                             # płyta montażowa
    s.box(-.178, p - .052, -.060, -.078, p - .002, .175, 'L_Czarny', .003, 1)                         # zasilacz
    s.box(-.050, p - .046, -.060, .172, p - .002, .020, 'L_Granat', .003, 1)                          # modem radiolinii
    for x in (-.150, -.110): s.walec((x, p - .028, -.060), (x, p - .028, -.070), .0075, .0075, 12, 'R_Zielony', (0, 1))
    if s.lo: return
    for z in (-.55, -.85, -1.15): s.box(.128, y1 - .026, z - .006, .152, y1, z + .006, 'R_Nikiel', .001, 1)
    q = p - .052                                                                                     # zasilacz: żeberka, tabliczka, diody
    for k in range(9): s.box(-.170, q - .0008, .085 + k * .009, -.086, q, .089 + k * .009, 'R_Wneka')
    s.box(-.168, q - .0010, -.010, -.088, q, .062, 'R_Naklejka'); s.napis('ZASILACZ', .0105, -.128, .044, q - .0014, 'R_Napis'); s.napis('230 V / −48 V', .0085, -.128, .024, q - .0014, 'R_Napis'); s.napis('150 W', .0085, -.128, .006, q - .0014, 'R_Napis')
    s.box(-.160, q - .0016, -.036, -.154, q, -.030, 'L_Dioda'); s.napis('−48 V', .0070, -.130, -.046, q - .0004, 'R_Naklejka')
    q = p - .046                                                                                     # modem: opisy, diody, gniazda od spodu
    s.napis('RADIO', .0110, -.010, .000, q - .0004, 'R_Naklejka'); s.napis('MODEM RADIOLINII', .0062, .092, .006, q - .0004, 'R_Naklejka')
    for k in range(5): s.box(.040 + k * .014, q - .0016, -.012, .046 + k * .014, q, -.007, 'L_Dioda' if k < 4 else 'L_DiodaP')
    for x, o in ((-.030, 'ZAS'), (.020, 'OPT'), (.070, 'IF'), (.115, 'LAN 1'), (.148, '2')): s.napis(o, .0066, x, -.050, q - .0004, 'R_Naklejka')
    yp = p - .028; s.box(-.041, yp - .008, -.066, -.019, yp + .008, -.060, 'R_Zielony', .001, 1); s.box(.012, yp - .008, -.064, .028, yp + .008, -.060, 'R_Srebrny', .001, 1)
    s.walec((.070, yp, -.060), (.070, yp, -.070), .0078, .0078, 14, 'R_Nikiel', (0, 1)); s.walec((.070, yp, -.060), (.070, yp, -.0625), .0135, .0135, 16, 'R_Nikiel', (0, 1))
    for x in (.115, .148): s.box(x - .009, yp - .008, -.064, x + .009, yp + .008, -.060, 'R_Srebrny', .001, 1); s.box(x - .006, yp - .005, -.0646, x + .006, yp + .005, -.0640, 'R_Wneka')
    s.box(-.055, p - .012, .112, .175, p - .002, .147, 'R_Ocynk', .001, 1)                            # szyna DIN z zabezpieczeniami i ochronnikiem
    for k in range(5):
        x = -.045 + k * .036; w2 = .0175 if k < 3 else .034; x = x if k < 3 else .066 + (k - 3) * .040
        s.box(x, p - .062, .088, x + w2, p - .010, .172, 'L_Bialy' if k < 3 else 'L_Rau', .002, 1); s.box(x + .003, p - .070, .108, x + w2 - .003, p - .061, .150, 'L_Bialy' if k < 3 else 'L_Rau', .002, 1)
        if k < 3: s.box(x + .004, p - .079, .128, x + w2 - .004, p - .069, .140, 'L_Granat', .001, 1)
        else: s.box(x + .010, p - .0712, .118, x + w2 - .010, p - .070, .134, 'L_DiodaP')
        for z in (.094, .166): s.walec((x + w2 / 2, p - .0625, z), (x + w2 / 2, p - .0618, z), .0034, .0034, 10, 'R_Nikiel', (1, 0))
    for k in range(3): c = ('L_Czarny', 'R_Niebieski', 'R_Zielony')[k]; x = -.036 + k * .036; s.rura([(x, p - .040, .086), (x, p - .040, .070), (x - .010, p - .030, .056), (-.066, p - .026, .050 - k * .006), (-.079, p - .026, .050 - k * .006)], .0021, 6, c)
    s.box(-.060, p - .010, -.150, .175, p - .002, -.128, 'R_Ocynk', .001, 1)                           # listwa z uchwytami na kable
    for k in range(6): s.box(-.050 + k * .038, p - .024, -.147, -.040 + k * .038, p - .010, -.131, 'R_Guma', .002, 1)
    s.box(.150, p - .018, -.205, .178, p - .002, -.180, 'R_Mosiadz', .001, 1); s.sruba((.164, p - .018, -.192), (0, -1, 0), .0046, 'R_Nikiel'); s.rura([(.060, y1 - .10, -.245), (.060, y1 - .10, -.215), (.110, p - .026, -.200), (.164, p - .024, -.192)], .0035, 8, 'R_Zielony')
    for sz in (-.16, .16): s.walec((-.200, f - .004, sz - .022), (-.200, f - .004, sz + .022), .0045, .0045, 10, 'R_Nikiel', (1, 1))


def firma_drzwi(s):
    """drzwi skrzynki: zawias w osi z (x = 0, y = 0), drzwi w prawo (+x), zamknięte leżą w płaszczyźnie frontu; tabliczki od przodu, uszczelka i kieszeń na schemat od środka"""
    b = 'L_Bialy'; W = .414; H = .257; s.box(0, -.020, -H, W, -.016, H, b, .002, 1)
    for x0, x1 in ((0, .004), (W - .004, W)): s.box(x0, -.018, -H, x1, 0, H, b, .001, 1)
    for z0, z1 in ((-H, -H + .004), (H - .004, H)): s.box(0, -.018, z0, W, 0, z1, b, .001, 1)
    X = W / 2
    for z in (-.16, .16): s.walec((.383, -.024, z), (.383, -.014, z), .012, .012, 14, 'R_Nikiel', (1, 1), .001); s.box(-.007, -.018, z - .030, .002, .004, z + .030, 'R_Nikiel', .002, 1)
    if s.lo: return
    for z in (-.16, .16): s.box(.3815, -.0246, z - .007, .3845, -.0240, z + .007, 'R_Wneka'); s.box(.352, -.014, z - .008, .392, -.010, z + .008, 'R_Nikiel', .001, 1)
    s.box(X - .085, -.0212, .040, X + .085, -.020, .165, 'R_Naklejka'); n = lambda t, h, z: s.napis(t, h, X, z, -.0216, 'R_Napis'); n('RADIOLINIA', .020, .140); n('ŁĄCZE BIZNESOWE', .0125, .112); n('Urządzenie operatora – nie otwierać', .0072, .090)
    s.ostrzezenie(X, -.05, .075, -.0212); s.box(X - .11, -.0155, -.10, X + .11, -.010, .06, 'R_Naklejka', .001, 1)


def firma_drabina(s):
    """odcinek 1 m aluminiowej drabiny przystawnej: podłużnice 65 × 25 mm co 400 mm, ryflowane szczeble co 250 mm (w grze układany jeden na drugim)"""
    for sx in (-1, 1):
        x = sx * .200; s.box(x - .0125, -.0325, 0, x + .0125, .0325, 1, 'R_Alu', .003 if not s.lo else 0, 1)
        if not s.lo: s.box(min(x + sx * .0120, x + sx * .0135), -.018, 0, max(x + sx * .0120, x + sx * .0135), .018, 1, 'R_Srebrny')
    for k in range(4):
        z = .125 + k * .25; s.walec((-.188, 0, z), (.188, 0, z), .0155, .0155, 8 if s.lo else 14, 'R_Alu')
        if s.lo: continue
        for a in range(6): t = math.radians(30 + a * 24); s.box(-.186, .0155 * math.cos(t) - .0010, z + .0155 * math.sin(t) - .0010, .186, .0155 * math.cos(t) + .0010, z + .0155 * math.sin(t) + .0010, 'R_Srebrny')
        for sx in (-1, 1): s.walec((sx * .186, 0, z), (sx * .180, 0, z), .021, .018, 14, 'R_Alu', (0, 1))


def firma_stopy(s):
    """gumowe stopy drabiny z przegubem"""
    for sx in (-1, 1):
        x = sx * .200; s.box(x - .020, -.045, 0, x + .020, .045, .022, 'R_Guma', .005, 2); s.box(x - .017, -.026, .020, x + .017, .026, .085, 'R_Guma', .004, 1)
        if not s.lo: s.sruba((x + sx * .017, 0, .055), (sx, 0, 0), .0085)


def firma_lacznik(s):
    """dystans drabiny: dwie rurki od podłużnic do ściany (y = SCIANA) z gumowymi stopkami"""
    for sx in (-1, 1):
        x = sx * .200; s.walec((x, .020, 0), (x, SCIANA - .020, 0), .0125, .0125, 14, 'R_Alu', (1, 1)); s.walec((x, SCIANA - .024, 0), (x, SCIANA, 0), .022, .034, 18, 'R_Guma', (1, 1), .002); s.box(x - .018, -.036, -.020, x + .018, .038, .020, 'R_Ocynk', .002, 1)
        if not s.lo: s.sruba((x, -.036, 0), (0, -1, 0), .0085)
    s.walec((-.200, .230, 0), (.200, .230, 0), .0100, .0100, 12, 'R_Alu')


def rura_uchwytu(s):
    """sama rura uchwytu na wieży – wisi na ramionach, zanim trafi na nią antena"""
    maszt(s, RURA, .60)


def wiertarka(s):
    """akumulatorowa wiertarka udarowa z wiertłem do muru; wiertło w stronę −y, dłoń w punkcie zerowym"""
    c, g = 'L_Narz', 'R_Guma'; z = .115
    s.walec((0, .085, z), (0, -.060, z), .036, .034, 24, c, (1, 1), .006); s.walec((0, .092, z), (0, .070, z), .030, .0372, 24, g, (1, 0), .004); s.walec((0, -.060, z), (0, -.098, z), .031, .026, 24, 'L_Czarny', (0, 1), .003)
    s.walec((0, -.098, z), (0, -.142, z), .0215, .0150, 20, 'L_Czarny', (0, 1), .002); s.walec((0, -.142, z), (0, -.152, z), .010, .008, 14, 'R_Nikiel', (0, 1))
    P = [(.040, .090), (.052, -.030), (.050, -.062), (-.006, -.062), (.000, -.030), (-.016, .060), (-.030, .090)]; s.plyta(P, 'x', -.0165, .0165, c); s.plyta([(.053, .070), (.058, -.028), (.046, -.028), (.034, .070)], 'x', -.0150, .0150, g)
    s.box(-.036, -.040, -.115, .036, .078, -.062, 'L_Czarny', .008, 2); s.box(-.030, -.0415, -.104, .030, -.040, -.078, c, .001, 1)
    s.walec((0, -.150, z), (0, -.265, z), .0052, .0052, 12, 'R_Srebrny'); s.walec((0, -.265, z), (0, -.274, z), .0066, .0030, 12, 'R_Nikiel', (1, 1))
    if s.lo: return
    for k in range(16): t = 2 * math.pi * k / 16; s.box(.0195 * math.cos(t) - .0014, -.136, z + .0195 * math.sin(t) - .0014, .0195 * math.cos(t) + .0014, -.104, z + .0195 * math.sin(t) + .0014, g)
    s.rura([(.0062 * math.cos(a), -.155 - .105 * a / 34, z + .0062 * math.sin(a)) for a in np.linspace(0, 34, 150)], .0011, 5, 'R_Nikiel')
    s.box(-.010, -.034, .058, .010, -.014, .086, 'L_Czarny', .004, 2)
    for sx in (-1, 1):
        for k in range(5): s.box(min(sx * .0345, sx * .0368), .020 + k * .010, z - .016, max(sx * .0345, sx * .0368), .025 + k * .010, z + .016, 'R_Wneka')
    s.box(-.012, .020, z + .034, .012, .052, z + .0385, 'L_Czarny', .002, 1)


def klucz(s):
    """grzechotka 1/2″ z nasadką: nasadka w stronę −y, rękojeść w dół od osi śruby (punkt zerowy)"""
    s.walec((0, .014, 0), (0, -.014, 0), .0225, .0225, 28, 'R_Nikiel', (1, 1), .003); s.walec((0, -.014, 0), (0, -.052, 0), .0145, .0130, 24, 'R_Nikiel', (0, 1), .002); s.walec((0, .0145, 0), (0, .019, 0), .0120, .0110, 18, 'L_Czarny', (0, 1), .001)
    s.walec((0, 0, -.018), (0, 0, -.110), .0092, .0080, 16, 'R_Nikiel'); s.walec((0, 0, -.108), (0, 0, -.235), .0145, .0160, 18, 'L_Narz', (1, 1), .004); s.walec((0, 0, -.228), (0, 0, -.243), .0168, .0150, 18, 'R_Guma', (1, 1), .003)
    if s.lo: return
    for z in (-.125, -.145, -.165, -.185, -.205): s.walec((0, 0, z - .0035), (0, 0, z + .0035), .0162, .0162, 18, 'R_Guma', (1, 1), .001)
    s.box(-.004, .012, .006, .004, .020, .024, 'L_Czarny', .001, 1)


MODELE = {k + e: f(g) for k, f in Z.items() for e, g in (('', 1), ('_lewa', -1))}
MODELE['rl_arm'] = ramie
MODELE.update(rl_firma_uchwyt=firma_uchwyt, rl_firma_rura=firma_rura, rl_firma_opaska=firma_opaska, rl_firma_czub=firma_czub, rl_firma_skrzynka=firma_skrzynka, rl_firma_drzwi=firma_drzwi, rl_firma_drabina=firma_drabina, rl_firma_stopy=firma_stopy, rl_firma_lacznik=firma_lacznik, rl_rura=rura_uchwytu, rl_wiertarka=wiertarka, rl_klucz=klucz)

sc, porty = buduj(L, 6, 2.3)
if 'eksport' in sys.argv:
    eksport(sc, porty, 'radiolinie')
    for q in list(bpy.data.scenes):
        if q is not sc: bpy.data.scenes.remove(q)
    bpy.ops.wm.save_as_mainfile(filepath=PROJECT + '/blender/radiolinie.blend', compress=True)
