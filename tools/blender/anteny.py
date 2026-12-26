"""Dokładne modele anten (wymiary i rozkład gniazd z kart katalogowych, wygląd ze zdjęć producentów).
W otwartym Blenderze: exec(compile(open('/home/jurek/Desktop/gra/tools/blender/anteny.py').read(), 'anteny.py', 'exec'), {'__name__': 'anteny'}) – osobna scena „Operator – anteny”.
Bez okna (zapis do assets/anteny i blender/anteny.blend):
flatpak run org.blender.Blender -b --factory-startup --python /home/jurek/Desktop/gra/tools/blender/anteny.py -- eksport
Układ jak w radia.py: rura Ø 76 mm w osi z, antena od strony −y, dolna zaślepka w z = 0. Tył anteny w y = TYL. Każdy model ma uproszczoną wersję „_l”."""
import sys
_src = open('/home/jurek/Desktop/gra/tools/blender/radia.py').read(); exec(compile(_src[:_src.index('\nsc, porty = buduj()')], 'radia.py', 'exec'), globals())   # wspólne narzędzia
SCN = 'Operator – anteny'; TYL = -.115; JAW = .060
MATS.update({'A_Kathrein': ((.47, .49, .48), .55, 0), 'A_7035': ((.60, .63, .60), .5, 0), 'A_Huawei': ((.72, .73, .68), .48, 0), 'A_Ericsson': ((.68, .69, .69), .48, 0), 'A_Biel': ((.80, .81, .80), .42, 0),
             'A_Spod': ((.56, .58, .57), .6, 0), 'A_SpodHW': ((.68, .69, .63), .55, 0), 'A_Cien': ((.20, .21, .22), .6, .4), 'A_Kapturek': ((.66, .67, .65), .4, 0), 'A_ZoltyP': ((.88, .68, .02), .5, 0), 'A_CzerwonyP': ((.72, .03, .03), .5, 0),
             'A_Zebra': ((.42, .43, .44), .45, .55), 'A_ZebraJ': ((.63, .64, .63), .5, .25), 'A_Roz': ((.70, .16, .32), .5, 0)})
R, Y = 'A_CzerwonyP', 'A_ZoltyP'


def nazwa_portu(i):
    k = int(i[2:]); p = (k + 1) // 2; return 'Antena – pasmo %s %s%s45°' % ('niskie' if i[0] == 'l' else 'wysokie', '%d ' % p if p > 1 else '', '+' if k % 2 else '−')


class A(M):
    def __init__(s, lo): super().__init__(lo); s.ret = []

    def plask(s, P, N, m):
        q = s.f([s.bm.verts.new(p) for p in P], m)
        if q:
            q.normal_update()
            if q.normal.dot(Vector(N)) < 0: q.normal_flip()

    def pryzmat(s, P, z0, z1, m, cien=None):
        """graniastosłup o dowolnym (także wklęsłym) obrysie xy; cien – ciemniejsze wnętrze profilu na czołach"""
        n = len(P); a = [s.bm.verts.new((x, y, z0)) for x, y in P]; b = [s.bm.verts.new((x, y, z1)) for x, y in P]
        if sum(P[i][0] * P[(i + 1) % n][1] - P[(i + 1) % n][0] * P[i][1] for i in range(n)) < 0: a.reverse(); b.reverse()
        for k in range(n): s.f((a[k], a[(k + 1) % n], b[(k + 1) % n], b[k]), m)
        s.f(a[::-1], m); s.f(b, m)
        if cien and not s.lo:
            for z, N in ((z0 - .0003, -1), (z1 + .0003, 1)): s.plask([(x, y, z) for x, y in cien], (0, 0, N), 'A_Cien')

    def napis_t(s, t, h, x, z, y, m):
        """tekst na tylnej ściance (czytany od strony wieży)"""
        if s.lo: return
        c = bpy.data.curves.new('t', 'FONT'); c.body = t; c.size = h * 1.38; c.resolution_u = 2; c.align_x = 'CENTER'; c.align_y = 'CENTER'; o = bpy.data.objects.new('t', c); bpy.context.scene.collection.objects.link(o); bpy.context.view_layer.update(); me = o.to_mesh(); V = [(x - v.co.x, y, z + v.co.y) for v in me.vertices]
        for p in me.polygons: s.plask([V[i] for i in p.vertices], (0, 1, 0), m)
        o.to_mesh_clear(); bpy.data.objects.remove(o); bpy.data.curves.remove(c)

    def tabliczka(s, typ, x, z, w, y):
        """tabliczka znamionowa z tyłu: typ, wiersze i kod kreskowy"""
        h = w * .62; k = lambda x0, x1, z0, z1, m, d=.0004: s.plask([(x0, y + d, z0), (x1, y + d, z0), (x1, y + d, z1), (x0, y + d, z1)], (0, 1, 0), m); k(x - w / 2, x + w / 2, z - h / 2, z + h / 2, 'R_Naklejka')
        if s.lo: return
        s.napis_t(typ, w * .085, x, z + h * .33, y + .0007, 'R_Napis')
        for i in range(4): k(x - w * (.18 + .06 * (i % 3)), x + w * .42, z + h * (.13 - i * .095), z + h * (.155 - i * .095), 'R_Napis', .0007)
        xx = x - w * .42; i = 0
        while xx < x + w * .40: g = w * (.008, .02, .008, .03, .014)[i % 5]; k(xx, xx + g, z - h * .42, z - h * .27, 'R_Napis', .0007); xx += g + w * (.015, .01, .022)[i % 3]; i += 1

    def pole(s, x, y, m, kw, r0, r1, z=0.0):
        """kolorowe pole pasma nadrukowane wokół gniazda: pierścień albo zaokrąglony kwadrat"""
        n = 12 if s.lo else 32; f = (lambda t, r: (x + r * math.copysign(abs(math.cos(t)) ** .42, math.cos(t)), y + r * math.copysign(abs(math.sin(t)) ** .42, math.sin(t)))) if kw else (lambda t, r: (x + r * math.cos(t), y + r * math.sin(t)))
        P = [2 * math.pi * k / n for k in range(n)]
        for a, b in zip(P, P[1:] + P[:1]): s.plask([(*f(a, r0), z - .0005), (*f(b, r0), z - .0005), (*f(b, r1), z - .0005), (*f(a, r1), z - .0005)], (0, 0, -1), m)

    def gniazdo(s, pid, x, y, typ, kol, kw=False, opis=''):
        """złącze żeńskie w dół: typ '716' (7/16 DIN, gwint M29) albo '43' (4.3-10, gwint M20) z kolorem pasma; czubek na z = −0,030"""
        s.ports.append(dict(id=pid, name=nazwa_portu(pid), type='rf', local=[round(x, 4), -.032, round(-y, 4)], dir=[0, -1, 0])); d = typ == '716'; nk = 'R_Nikiel'
        if kol: s.pole(x, y, kol, kw, *((.0172, .0212) if not kw else (.0150, .0190) if not d else (.0172, .0212)))
        k = .0165 if d else .0130; rg = .0132 if d else .0098
        if kw or not d:
            s.box(x - k, y - k, -.0035, x + k, y + k, 0, nk, .0015, 1, ('z1',))
            for a in (-1, 1):
                for b in (-1, 1): s.leb((x + a * k * .74, y + b * k * .74, -.0035), (0, 0, -1), .0022)
        else: s.walec((x, y, 0), (x, y, -.0045), .0165, .0165, 24, nk, (0, 1), .001)
        s.walec((x, y, -.0035), (x, y, -.0095), rg + .0022, rg + .0022, 6, nk, (0, 1))
        if s.lo: s.walec((x, y, -.0095), (x, y, -.03), rg, rg, 12, nk, (0, 1)); return
        n = 5; g = .0185 / n; zz = -.0095
        for i in range(n): s.walec((x, y, zz - i * g), (x, y, zz - i * g - g / 2), rg - .001, rg, 18, nk, (0, 0)); s.walec((x, y, zz - i * g - g / 2), (x, y, zz - (i + 1) * g), rg, rg - .001, 18, nk, (0, 0))
        ri = rg * .74; s.walec((x, y, -.028), (x, y, -.03), rg - .001, rg - .0016, 18, nk, (0, 0)); s.walec((x, y, -.03), (x, y, -.0299), rg - .0016, ri, 18, nk, (0, 0)); s.walec((x, y, -.0299), (x, y, -.018), ri, ri, 18, 'R_Wneka', (0, 1)); s.walec((x, y, -.018), (x, y, -.0285), .0034 if d else .0022, .0034 if d else .0022, 8, 'R_Mosiadz', (0, 1))
        if opis: s.napis(opis, .0052, x, y - .0262, -.0005, 'R_Napis', 'z')

    def uziom(s, x, y):
        s.walec((x, y, 0), (x, y, -.010), .0025, .0025, 8, 'R_Nikiel', (0, 1)); s.sruba((x, y, -.002), (0, 0, -1), .0042, 'R_Mosiadz')

    def aisg(s, x, y, zas=False, z=0.0):
        """gniazdo sterowania tiltem AISG (8-stykowe, IEC 60130-9)"""
        s.walec((x, y, z), (x, y, z - .003), .0118, .0118, 6, 'R_Nikiel', (0, 1)); s.walec((x, y, z - .003), (x, y, z - .013), .0088, .0088, 18, 'R_Nikiel', (0, 1), .0006)
        if s.lo: return
        if zas: s.walec((x, y, z - .010), (x, y, z - .020), .0104, .0100, 18, 'R_Guma', (1, 1), .001); return
        s.walec((x, y, z - .0131), (x, y, z - .0132), .0070, .0070, 16, 'R_Wneka', (0, 1))
        for k in range(7): t = 2 * math.pi * k / 7; s.walec((x + .0042 * math.cos(t), y + .0042 * math.sin(t), z - .0132), (x + .0042 * math.cos(t), y + .0042 * math.sin(t), z - .0140), .0007, .0007, 5, 'R_Mosiadz', (0, 1))

    def kapturek(s, x, y, L=.112, r=.0150):
        """osłona wrzeciona tiltu: zakrętka z karbami i długi stożkowy kapturek"""
        s.walec((x, y, 0), (x, y, -.010), r * 1.16, r * 1.16, 18, 'A_Spod', (0, 1)); s.walec((x, y, -.010), (x, y, -.026), r * 1.12, r * 1.08, 20, 'A_Kapturek', (0, 1), .001); s.walec((x, y, -.026), (x, y, -L), r * .92, r * .72, 20, 'A_Kapturek', (0, 1), .003); s.ret.append([round(x, 4), round(-y, 4), r * 1.16, L])
        if not s.lo:
            for k in range(14): t = 2 * math.pi * k / 14; s.walec((x + r * 1.1 * math.cos(t), y + r * 1.1 * math.sin(t), -.011), (x + r * 1.1 * math.cos(t), y + r * 1.1 * math.sin(t), -.025), .0011, .0011, 5, 'A_Kapturek', (0, 1))

    def rcu(s, x, y, L=.128, r=.0175):
        """silnik zdalnego tiltu (RCU) nakręcony na wrzeciono: nakrętka 41 mm, korpus i dwa gniazda AISG od spodu"""
        s.walec((x, y, 0), (x, y, -.012), r * .95, r * .95, 18, 'A_Spod', (0, 1)); s.walec((x, y, -.012), (x, y, -.026), r * 1.10, r * 1.10, 6, 'R_Nikiel', (1, 1)); s.box(x - r, y - r * 1.05, -L, x + r, y + r * 1.05, -.026, 'R_Alu', .005, 3); s.ret.append([round(x, 4), round(-y, 4), r * 1.18, L])
        if not s.lo: s.walec((x, y, -L), (x, y, -L - .011), .0078, .0078, 16, 'R_Nikiel', (0, 1)); s.walec((x, y, -L - .0111), (x, y, -L - .0112), .006, .006, 14, 'R_Wneka', (0, 1)); s.ramka(x - r * .7, x + r * .7, -L + .03, -L + .055, y - r * 1.05 - .0004, 'R_Naklejka'); s.napis('RCU', .0055, x, -L + .0425, y - r * 1.05 - .0007, 'R_Napis')

    def obejma(s, zc, h=.020):
        """obejma masztowa: dwie szczęki z ceownika 40 × 40 z wycięciem w V, pręty M10 co 125 mm, nakrętki z podkładkami"""
        for k in (-1, 1):
            H = [(0, .044), (.0135, .044), (.0345, .0185), (.076, .0185), (.076, .027), (.050, JAW), (0, JAW)]; P = [(x, k * y) for x, y in H] + [(-x, k * y) for x, y in H[::-1] if x]
            C = [(.017, .0475), (.040, .0235), (.070, .0235), (.070, .026), (.047, JAW - .0045)]; s.pryzmat(P, zc - h, zc + h, 'R_Ocynk', [(x, k * y) for x, y in C] + [(-x, k * y) for x, y in C[::-1]])
        for sx in (-1, 1):
            x = sx * .0625; s.walec((x, -.046, zc), (x, .078, zc), .005, .005, 10, 'R_Alu', (1, 1), .001); s.sruba((x, .0305, zc), (0, 1, 0), .0088); s.sruba((x, .040, zc), (0, 1, 0), .0088, podk=False); s.sruba((x, -.0305, zc), (0, -1, 0), .0088)

    def przedluzka(s, zc):
        """rury masztów mają 1,85–2,35 m ponad dolną krawędź anteny – do dłuższych anten dochodzi przedłużenie rury, żeby górna obejma miała się czego trzymać"""
        if zc > 1.72: s.walec((0, 0, 1.45), (0, 0, zc + .11), RURA + .0004, RURA + .0004, 24, 'R_Ocynk', (1, 1))

    def ramie(s, zc, y0, gora):
        """łącznik obejmy z anteną: na dole zawias, u góry składane ramiona ze skalą tiltu mechanicznego"""
        w = .034; ye = -JAW
        s.box(-w - .006, ye - .004, zc - .020, w + .006, ye, zc + .020, 'R_Ocynk', .001, 1)
        for sx in (-1, 1):
            x = sx * w; a, b = sorted((x, x + sx * .004)); s.box(a, y0, zc - .019, b, ye - .003, zc + .019, 'R_Ocynk', .001, 1)
            if gora:
                a, b = sorted((x + sx * .0045, x + sx * .0085)); s.box(a, y0 + .003, zc - .013, b, ye - .008, zc + .062, 'R_Ocynk', .0015, 1)
                if not s.lo:
                    for k in range(6): z = zc + .012 + k * .0085; s.walec((b if sx > 0 else a, (y0 + ye) / 2 - .003, z), ((b if sx > 0 else a) + sx * .0004, (y0 + ye) / 2 - .003, z), .0026, .0026, 10, 'R_Wneka', (0, 1))
            s.sruba((x + sx * (.0085 if gora else .004), (y0 + ye) / 2 - .003, zc), (sx, 0, 0), .0075)
        s.walec((-w, (y0 + ye) / 2 - .003, zc), (w, (y0 + ye) / 2 - .003, zc), .005, .005, 10, 'R_Alu', (0, 0))
        for sx in (-1, 1): s.sruba((sx * .018, ye - .004, zc), (0, -1, 0), .0065)


def profil(W, D, luk, n, tyl, seg):
    """przekrój radomu: łuk frontu (superelipsa o strzałce „luk” i wykładniku n), boki i ścięte / zaokrąglone tylne narożniki tyl = (dx, dy, segmenty)"""
    y0 = TYL - D; ys = y0 + luk; P = []
    for k in range(seg + 1): t = math.pi / 2 * k / seg; P.append((W / 2 * math.sin(t) ** (2 / n) if k else 0.0, ys - luk * max(math.cos(t), 0) ** (2 / n) if k < seg else ys))
    dx, dy, m = tyl
    for k in range(m + 1): t = math.pi / 2 * k / m; P.append((W / 2 - dx * (1 - math.cos(t)), TYL - dy * (1 - math.sin(t))) if m > 1 else ((W / 2, TYL - dy), (W / 2 - dx, TYL))[k])
    return P + [(-x, y) for x, y in P[::-1] if x > 1e-9]


def skaluj(P, d):
    c = (0, sum(p[1] for p in P) / len(P)); hx = max(p[0] for p in P); hy0 = c[1] - min(p[1] for p in P); hy1 = max(p[1] for p in P) - c[1]; return [(x * (hx + d) / hx, c[1] + (y - c[1]) * ((hy1 if y > c[1] else hy0) + d) / (hy1 if y > c[1] else hy0)) for x, y in P]


def radom(s, W, H, D, luk, n, tyl, mat, spod, seg=14, kapa=.022, tylm=None, listwy=True):
    """korpus: radom z włókna szklanego, dwie zaślepki z wkrętami po obwodzie, z tyłu profil reflektora z rowkami"""
    if s.lo: seg = 5; tyl = (tyl[0], tyl[1], min(tyl[2], 2))
    P = profil(W, D, luk, n, tyl, seg); Q = skaluj(P, -.0022); slup(s, Q, kapa - .001, H - kapa + .001, mat)
    for z0, z1 in ((0, kapa), (H - kapa, H)): slup(s, P, z0, z1, spod, .0025)
    if s.lo: return P
    I = skaluj(P, -.0085); L = [0]
    for a, b in zip(I, I[1:] + I[:1]): L.append(L[-1] + math.hypot(a[0] - b[0], a[1] - b[1]))
    m = max(8, int(L[-1] / .085)); j = 0
    for k in range(m):   # wkręty zaślepek
        d = L[-1] * (k + .5) / m
        while L[j + 1] < d: j += 1
        a, b = I[j], I[(j + 1) % len(I)]; t = (d - L[j]) / max(L[j + 1] - L[j], 1e-9); x, y = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t; s.leb((x, y, 0), (0, 0, -1), .0032, 'R_Alu'); s.leb((x, y, H), (0, 0, 1), .0032, 'R_Alu')
    w = W / 2 - tyl[0] - .004; yt = TYL - .0022
    if tylm: s.box(-w, yt - .001, kapa, w, TYL - .0004, H - kapa, tylm, .0008, 1)   # aluminiowy reflektor widoczny z tyłu
    if listwy:
        yy = (TYL - .0004 if tylm else yt) + .0003
        for x in (-w * .82, -w * .30, w * .30, w * .82): s.plask([(x - .0016, yy, kapa), (x + .0016, yy, kapa), (x + .0016, yy, H - kapa), (x - .0016, yy, H - kapa)], (0, 1, 0), 'A_Cien')
        for z in np.arange(.12, H - .08, .24):
            for sx in (-1, 1): s.leb((sx * w * .93, yy, float(z)), (0, 1, 0), .0030, 'R_Alu')
    for x in (-W * .36, W * .36): s.walec((x, TYL - .018, -.0002), (x, TYL - .018, -.0006), .0028, .0028, 10, 'R_Wneka', (0, 1))   # otwory odpływowe
    return P


def ucho(s, H, wys, w0, w1, gl):
    """tłoczone ucha montażowe wystające ponad i pod antenę (Kathrein): rozstaw śrub 64 mm"""
    for z0, z1, zc in ((-wys, .040, -wys + .020), (H - .040, H + wys, H + wys - .020)):
        t = .003; O = [(-w0, TYL), (-w1, TYL + gl), (w1, TYL + gl), (w0, TYL)]; s.pryzmat(O + [(w0 - .006, TYL), (w1 - .002, TYL + gl - t), (-w1 + .002, TYL + gl - t), (-w0 + .006, TYL)], z0, z1, 'R_Ocynk'); s.box(-w0 - .016, TYL - .0005, max(z0, .004), w0 + .016, TYL + .003, min(z1, H - .004), 'R_Ocynk', .001, 1)
        for sx in (-1, 1): s.sruba((sx * (w0 + .008), TYL + .003, .022 if zc < 0 else H - .022), (0, 1, 0), .0065)
        s.ramie(zc, TYL + gl, zc > 0); s.obejma(zc); s.przedluzka(zc)


def plyty(s, zd, zg, w=.055, h=.046, hw=False):
    """płyty montażowe przykręcone do pleców anteny (Huawei, CommScope, RFS, Ericsson)"""
    for zc, g in ((zd, False), (zg, True)):
        P = [(-w, -h + .012), (-w + .012, -h), (w - .012, -h), (w, -h + .012), (w, h - .012), (w - .012, h), (-w + .012, h), (-w, h - .012)]; a = [s.bm.verts.new((x, TYL - .001, zc + z)) for x, z in P]; b = [s.bm.verts.new((x, TYL + .004, zc + z)) for x, z in P]
        s.f(b[::-1], 'R_Ocynk'); [s.f((a[k], b[k], b[(k + 1) % 8], a[(k + 1) % 8])[::-1], 'R_Ocynk') for k in range(8)]
        for sx in (-1, 1):
            for sz in (-1, 1): s.sruba((sx * (w - .013), TYL + .004, zc + sz * (h - .012)), (0, 1, 0), .0065)
        s.ramie(zc, TYL + .004, g); s.obejma(zc); s.przedluzka(zc)


def tylne(s, typ, H, W, zt, gora=True):
    if s.lo: s.tabliczka(typ, 0, zt, min(.11, W * .42), TYL); return
    s.tabliczka(typ, 0, zt, min(.11, W * .42), TYL); a = .034; z = zt + .13
    for k, m, d in ((1, 'R_Napis', .0004), (.8, 'R_Zolty', .0006)): s.plask([(a * k * u, TYL + d, z + a * k * v) for u, v in ((-.5, -.29), (.5, -.29), (0, .577))], (0, 1, 0), m)
    for z0, z1 in ((-.02, .26), (-.13, -.06)): s.plask([(-a * .04, TYL + .0008, z + z0 * a), (a * .04, TYL + .0008, z + z0 * a), (a * .04, TYL + .0008, z + z1 * a), (-a * .04, TYL + .0008, z + z1 * a)], (0, 1, 0), 'R_Napis')
    z = zt + .22; s.plask([(-.012, TYL + .0004, z), (.012, TYL + .0004, z), (0, TYL + .0004, z + .022)], (0, 1, 0), 'R_Napis'); s.napis_t('UP', .010, 0, z - .010, TYL + .0004, 'R_Napis')


# ---------------------------------------------------------------- Kathrein
def kat_a(H, D, typ, uklad, mat='A_Kathrein'):
    """A-Panel 262 mm z katalogu 2002: łukowy front, płaskie plecy z aluminium, ucha +54/+94 mm; 2 złącza co 58 mm albo 4 z dwoma wrzecionami tiltu"""
    def f(s):
        W = .262; radom(s, W, H, D, D * .66, 2.7, (.022, .020, 3), mat, 'A_Spod', tylm='R_Alu', kapa=.014)
        if not s.lo:   # zakładka radomu i klamry wzdłuż boków
            for sx in (-1, 1):
                for z in np.arange(.10, H - .05, .40): s.box(min(sx * (W / 2 - .003), sx * (W / 2 + .0015)), TYL - .034, float(z), max(sx * (W / 2 - .003), sx * (W / 2 + .0015)), TYL - .020, float(z) + .045, 'R_Alu', .001, 1)
        ucho(s, H, .047, .050, .036, .016); yc = TYL - .046; y2 = TYL - D + .040
        if uklad == 2: P = (('lb1', -.029, None), ('lb2', .029, None))
        else: P = (('lb1', -.026, None), ('lb2', .026, None), ('hb1', .078, None), ('hb2', -.078, None))
        for i, x, k in P: s.gniazdo(i, x, yc, '716', k, True, {'lb1': '+45', 'lb2': '-45', 'hb1': '+45', 'hb2': '-45'}[i])
        if uklad == 4:
            for x in (-.052, .052): s.kapturek(x, y2)
        if uklad == 5:
            for x in (-.052, .052): s.rcu(x, y2)
        s.uziom(-.106, TYL - .040); s.napis('KATHREIN', .009, 0, TYL - D + .022, -.0005, 'R_Napis', 'z'); tylne(s, typ, H, W, .42)
        if uklad > 2: s.napis('824-960', .0055, 0, yc + .024, -.0005, 'R_Napis', 'z'); s.napis('1710-2180', .0055, .078, yc + .024, -.0005, 'R_Napis', 'z')
    return f


def kat_f(typ, tilt):
    """F-Panel 1302 × 155 × 69 mm: wąski radom z zaokrąglonymi bokami, ucha +54/+84 mm, dwa złącza, przy wersji 742 212 wrzeciono tiltu 0–8°"""
    def f(s):
        W, H, D = .155, 1.302, .069; radom(s, W, H, D, D * .55, 4.2, (.016, .022, 3), 'A_Kathrein', 'A_Spod', tylm='R_Alu', kapa=.012, listwy=False); ucho(s, H, .042, .040, .034, .014); yc = TYL - .034; x0 = -.0245 if tilt else 0
        for i, x, t in (('hb1', x0 - .027, '+45'), ('hb2', x0 + .027, '-45')): s.gniazdo(i, x, yc, '716', None, True, '')
        if tilt: s.rcu(.054, yc, .118, .0150)
        s.uziom(-.012 if tilt else 0, TYL - .009); tylne(s, typ, H, W, .40)
    return f


def kat_800(H, typ, sz, D=.152):
    """seria 800 106xx: 300 × 152 mm, spód dokładnie z rysunku „Layout of interface”: złącza na 46/49/84 mm, wrzeciona tiltu na 108 mm od uchwytu"""
    def f(s):
        W = .300; radom(s, W, H, D, .058, 3.0, (.030, .024, 4), 'A_Ericsson', 'A_Spod', kapa=.020); ucho(s, H, .035, .082, .047, .021); g = lambda i, x, y, k: s.gniazdo(i, x, TYL - y, '716', k)
        g('lb1', -.0505, .025, R); g('lb2', -.1105, .028, R); g('hb1', .1105, .028, Y); g('hb2', .0505, .025, Y)
        if sz == 6: g('hb3', .024, .063, Y); g('hb4', -.024, .063, Y)
        for x, k in ((-.122, R), (.122, Y)) + (((.0655, Y),) if sz == 6 else ()): s.pole(x, TYL - .087, k, False, .0205, .0232); s.rcu(x, TYL - .087, .105, .0165)
        if not s.lo:
            s.box(-.034, TYL - D + .003, -.0006, .034, TYL - D + .014, 0, 'A_Spod', 0, 1, ('z1',)); s.napis('KATHREIN', .0075, 0, TYL - D + .0145, -.0007, 'R_Napis', 'z'); s.napis('TRIPLE' if sz == 6 else 'DUAL', .007, 0, TYL - .024, -.0005, 'R_Napis', 'z')
            for x, y, r in ((-.065, .087, .020), (-.024, .113, .0155), (.024, .113, .0155)): s.walec((x, TYL - y, 0), (x, TYL - y, -.0008), r, r, 24, 'A_Spod', (0, 1), .0004)
            for t, x, y in (('R1 -', -.139, .010), ('R1 +', -.078, .010), ('Y1 -', .078, .010), ('Y1 +', .139, .010)): s.napis(t, .0062, x, TYL - y, -.0005, 'R_Napis', 'z')
        s.uziom(0, TYL - .012); tylne(s, typ, H, W, .46)
    return f


def k80010302(s):
    """wąska wiązka 33°: szeroki, płaski panel 2254 × 527 × 99 mm"""
    W, H, D = .527, 2.254, .099; radom(s, W, H, D, .040, 4.5, (.022, .020, 3), 'A_Kathrein', 'A_Spod', tylm='R_Alu', kapa=.018); ucho(s, H, .047, .082, .047, .021)
    s.gniazdo('hb1', -.029, TYL - .045, '716', None, True, '+45'); s.gniazdo('hb2', .029, TYL - .045, '716', None, True, '-45'); s.kapturek(.095, TYL - .048); s.uziom(-.12, TYL - .03); s.napis('KATHREIN', .010, 0, TYL - .084, -.0005, 'R_Napis', 'z'); tylne(s, '800 10302', H, W, .46)


def k736347(s):
    """dookólna 3033 mm, radom Ø 51 mm, stopa z aluminium boczna na rurze: dwa jarzma co 118 mm, złącze 7/16 od spodu"""
    y = TYL + .005; H = 3.033; s.walec((0, y, 0), (0, y, .012), .030, .030, 24, 'R_Alu', (1, 1), .002); s.walec((0, y, .012), (0, y, .235), .0275, .0275, 24, 'R_Alu', (0, 1), .002); s.walec((0, y, .235), (0, y, .262), .0315, .0315, 24, 'R_Alu', (1, 1), .003); s.walec((0, y, .262), (0, y, H - .022), .0255, .0255, 24, 'A_Kathrein', (0, 0)); s.walec((0, y, H - .022), (0, y, H - .003), .0268, .0262, 24, 'R_Alu', (1, 1), .004); s.walec((0, y, H - .003), (0, y, H), .006, .004, 10, 'R_Alu', (0, 1))
    if not s.lo:
        for z in (1.02, 2.02): s.walec((0, y, z), (0, y, z + .004), .0257, .0257, 24, 'A_Spod', (1, 1))   # łączenia radomu
    for z in (.058, .176):   # jarzma U przez płytę dystansową
        s.box(-.050, y + .020, z - .022, .050, y + .040, z + .022, 'R_Ocynk', .002, 1); s.ramie(z, y + .040, False); s.obejma(z, .018)
        if not s.lo:
            U = [(-.034, y + .044)] + [(-.034 * math.cos(t), y - .034 * math.sin(t)) for t in np.linspace(0, math.pi, 13)] + [(.034, y + .044)]; s.rura([(a, b, z) for a, b in U], .004, 8, 'R_Alu')
    s.pryzmat([(-.040, y - .021), (.040, y - .021), (.040, y + .021), (-.040, y + .021)], -.0005, .010, 'R_Alu'); s.gniazdo('lb1', -.020, y, '716', None); s.gniazdo('lb2', .020, y, '716', None)   # prawdziwa ma jedno złącze; w grze radio ma dwa tory, więc są dwa
    s.tabliczka('736 347', 0, .14, .040, y + .0277)


# ---------------------------------------------------------------- Huawei
def hw_plytka(s, y, w=.150):
    """płytka z gniazdami AISG IN / OUT i zatrzaskiem w środku"""
    s.box(-w / 2, y - .015, -.0035, w / 2, y + .015, 0, 'R_Srebrny' if w < .12 else 'A_SpodHW', .0015, 1, ('z1',)); s.aisg(-.032, y, False, -.0035); s.aisg(.032, y, True, -.0035)
    if s.lo: return
    s.box(-.003, y - .010, -.010, .003, y + .010, -.0035, 'A_SpodHW', .001, 1, ('z1',)); s.napis('AISG IN', .0042, -.055 if w > .12 else -.032, y - .0 if w > .12 else y + .018, -.0038, 'R_Napis', 'z'); s.napis('AISG OUT', .0042, .055 if w > .12 else .032, y + .0 if w > .12 else y + .018, -.0038, 'R_Napis', 'z')
    for sx in (-1, 1):
        for q in (-.009, .009): s.leb((sx * (w / 2 - .006), y + q, -.0035), (0, 0, -1), .0026)


def hw_atr(H, typ, zl):
    """EasyRET 349 × 166 mm, 6 portów: rozkład ze zdjęcia spodu – pasmo niskie w środku od frontu, pasma wysokie po bokach, środkiem płytka AISG"""
    def f(s):
        W, D = .349, .166; radom(s, W, H, D, .070, 3.4, (.055, .050, 6), 'A_Huawei', 'A_SpodHW', kapa=.018, listwy=False); plyty(s, .14, min(H - .16, .14 + 1.885), hw=True)
        for i, x, y, k in (('lb1', -.030, .132, R), ('lb2', .030, .132, R), ('hb1', -.137, .097, Y), ('hb2', -.129, .045, Y), ('hb3', .137, .097, Y), ('hb4', .129, .045, Y)): s.gniazdo(i, x, TYL - y, zl, k)
        hw_plytka(s, TYL - .040); s.uziom(-.090, TYL - .016)
        if not s.lo:
            for x, y in ((-.088, .125), (.088, .125), (-.034, .078), (.034, .078)): s.walec((x, TYL - y, 0), (x, TYL - y, -.0006), .015, .015, 24, 'A_SpodHW', (0, 1), .0003)
            for t, x, y in (('690-960', 0, .100), ('1695-2690', -.098, .072), ('1695-2690', .098, .072), ('LEFT', -.092, .057), ('RIGHT', .092, .057)): s.napis(t, .0052, x, TYL - y, -.0005, 'R_Napis', 'z')
        tylne(s, typ, H, W, .46)
    return f


def dwanascie(s, W, D, zl, kw, yf, yt, dx, x0, lb='srodek'):
    """12 portów (2 × pasmo niskie, 4 × wysokie): osiem z przodu, cztery z tyłu po bokach płytki AISG"""
    X = [x0 + dx * k for k in range(4)]; F = [-x for x in X[::-1]] + X; ids = ['hb1', 'hb2', 'lb1', 'lb2', 'lb3', 'lb4', 'hb3', 'hb4']
    for i, x in zip(ids, F): s.gniazdo(i, x, TYL - yf, zl, R if i[0] == 'l' else Y, kw, '+' if int(i[2:]) % 2 else '-')
    for i, x in zip(('hb5', 'hb6', 'hb7', 'hb8'), (-X[3], -X[2], X[2], X[3])): s.gniazdo(i, x, TYL - yt, zl, Y, kw, '+' if int(i[2:]) % 2 else '-')


def hw_asi(H, W, D, typ, zd, zg):
    def f(s):
        radom(s, W, H, D, .075, 3.4, (.055, .055, 6), 'A_Huawei', 'A_SpodHW', kapa=.020, listwy=False); plyty(s, zd, zg, .075, .055, True); dwanascie(s, W, D, '43', False, .137, .072, .0465, .0245); hw_plytka(s, TYL - .045); s.uziom(0, TYL - .014)
        for t, x in (('2 x 690-960', 0), ('1695-2690', -.142), ('1695-2690', .142)): s.napis(t, .0055, x, TYL - .105, -.0005, 'R_Napis', 'z')
        tylne(s, typ, H, W, .52)
    return f


def hw_adu(s):
    """płaska 1365 × 269 × 86 mm: cztery złącza 7/16 w rzędzie, AISG w środku"""
    W, H, D = .269, 1.365, .086; radom(s, W, H, D, .045, 3.6, (.026, .026, 4), 'A_Huawei', 'A_SpodHW', kapa=.016, listwy=False); plyty(s, .12, H - .14, .050, .040)
    for i, x, k in (('lb1', -.056, R), ('lb2', -.103, R), ('hb1', .056, Y), ('hb2', .103, Y)): s.gniazdo(i, x, TYL - .040, '716', k)
    s.aisg(-.015, TYL - .040); s.aisg(.015, TYL - .040, True); s.uziom(0, TYL - .014)
    for t, x in (('790-960', -.080), ('1710-2690', .080), ('AISG', 0)): s.napis(t, .0052, x, TYL - .069, -.0005, 'R_Napis', 'z')
    tylne(s, 'ADU4518R6', H, W, .40)


# ---------------------------------------------------------------- CommScope / Andrew
def cs_szeroka(H, typ, porty=8):
    """498 × 197 mm: spód ze zdjęcia karty NNHH-65C-R4 – 4.3-10 w kolorowych ramkach połączonych linią, dwa gniazda AISG; płyty co 1500 mm"""
    def f(s):
        W, D = .498, .197; radom(s, W, H, D, .022, 5.0, (.048, .048, 6), 'A_7035', 'A_Spod', kapa=.024); plyty(s, .1255, H - .2025, .094, .050)
        P = [('lb1', -.120, .121), ('lb2', -.033, .121), ('lb3', .028, .121), ('lb4', .117, .121), ('hb1', -.208, .131), ('hb2', -.170, .083), ('hb4', .206, .131), ('hb3', .169, .083)]
        if porty == 12: P += [('hb5', -.118, .060), ('hb6', -.066, .060), ('hb7', .066, .060), ('hb8', .118, .060)]
        for i, x, y in P: s.gniazdo(i, x, TYL - y, '43', R if i[0] == 'l' else Y, True, '+45' if int(i[2:]) % 2 else '-45')
        for a, b in ((-.018, .018),) if porty == 12 else ((.035, .071),): s.aisg(a, TYL - (.060 if porty == 12 else .074), True); s.aisg(b, TYL - (.060 if porty == 12 else .074))
        s.uziom(0 if porty == 8 else -.17, TYL - .020)
        if not s.lo:
            for (xa, ya), (xb, yb), m in (((-.101, .121), (-.052, .121), R), ((.047, .121), (.098, .121), R), ((-.200, .112), (-.180, .101), Y), ((.198, .112), (.178, .101), Y)):   # linie łączące porty jednej matrycy
                d = Vector((xb - xa, ya - yb)); q = Vector((-d.y, d.x)).normalized() * .0016; a, b = Vector((xa, TYL - ya)), Vector((xb, TYL - yb)); s.plask([(*(a - q), -.0005), (*(b - q), -.0005), (*(b + q), -.0005), (*(a + q), -.0005)], (0, 0, -1), m)
            for t, x, y in (('698-896 MHz  R1', -.077, .137), ('698-896 MHz  R2', .073, .137), ('Y1', -.150, .112), ('Y2', .150, .112), ('OUT  AISG  IN', 0 if porty == 12 else .053, .092)): s.napis(t, .0052, x, TYL - y, -.0005, 'R_Napis', 'z')
        tylne(s, typ, H, W, .50)
    return f


def cs_waska(W, H, D, typ, uklad, zd=.1255, zg=None):
    """Andrew DBXLH / DBXNH / HBXX: cztery złącza 7/16 w rzędzie; DBXLH z wewnętrznym Teletilt (AISG), pozostałe z pokrętłami tiltu"""
    def f(s):
        radom(s, W, H, D, D * .34, 3.6, (.020, .020, 4), 'A_7035', 'A_Spod', kapa=.022); plyty(s, zd, zg or zd + (1.5 if H > 1.8 else H - .33), .060, .050); y = TYL - .056; X = (.045, .106) if W > .28 else (.040, .097)
        ids = ('lb1', 'lb2', 'hb1', 'hb2') if uklad != 'h' else ('hb1', 'hb2', 'hb3', 'hb4')
        for i, x in zip(ids, (-X[1], -X[0], X[0], X[1])): s.gniazdo(i, x, y, '716', R if i[0] == 'l' else Y, True, '+45' if int(i[2:]) % 2 else '-45')
        if uklad == 'r': s.aisg(-.018, TYL - .098, True); s.aisg(.018, TYL - .098)
        else:
            for x in (-.045, .045): s.kapturek(x, TYL - .118, .064, .012)
        s.uziom(0, TYL - .012); tylne(s, typ, H, W, .46); s.napis('ANDREW', .007, 0, TYL - .034 if uklad == 'r' else TYL - D + .020, -.0005, 'R_Napis', 'z')
    return f


# ---------------------------------------------------------------- RFS
def rfs(W, H, D, typ, porty, zd, zg):
    """przekrój ze zdjęcia: szeroki łuk frontu i ścięte tylne narożniki; 4.3-10 w kolorowych kwadratach, sześciokątna płytka AISG"""
    def f(s):
        radom(s, W, H, D, .062, 3.2, (.027, .041, 1), 'A_7035', 'A_Spod', kapa=.026); plyty(s, zd, zg, .070, .050)
        if porty == 4: P = [('lb1', -.146, .085), ('lb2', -.089, .085), ('hb1', .089, .085), ('hb2', .146, .085)]
        else: P = [('lb1', -.215, .085), ('lb2', -.160, .085), ('hb1', -.100, .085), ('hb2', -.045, .085), ('hb3', .045, .085), ('hb4', .100, .085), ('lb3', .160, .085), ('lb4', .215, .085)]
        if porty == 12: dwanascie(s, W, D, '43', True, .130, .072, .052 if W < .55 else .066, .028 if W < .55 else .036)
        else:
            for i, x, y in P: s.gniazdo(i, x, TYL - y, '43', R if i[0] == 'l' else Y, True, '+' if int(i[2:]) % 2 else '-')
        y = TYL - .040; H6 = [(-.051, y), (-.041, y - .015), (.041, y - .015), (.051, y), (.041, y + .015), (-.041, y + .015)]; s.pryzmat(H6, -.004, 0, 'R_Srebrny'); s.aisg(-.018, y, False, -.004); s.aisg(.018, y, True, -.004)
        for sx in (-1, 1): s.leb((sx * .040, y, -.004), (0, 0, -1), .0030)
        s.napis('AISG IN      AISG OUT', .0042, 0, y - .021, -.0005, 'R_Napis', 'z'); s.uziom(W * .33, TYL - .022); tylne(s, typ, H, W, .60)
        if porty == 4: s.napis('698-960 MHz  R1', .0055, -.118, TYL - .115, -.0005, 'R_Napis', 'z'); s.napis('1710-2690 MHz  Y1', .0055, .118, TYL - .115, -.0005, 'R_Napis', 'z')
    return f


def ericsson4002(s):
    """Antenna 4002 2L 2M 2.4m: 2437 × 488 × 164 mm, 8 × 4.3-10, zintegrowany RET"""
    W, H, D = .488, 2.437, .164; radom(s, W, H, D, .055, 3.6, (.034, .030, 5), 'A_Ericsson', 'A_Spod', kapa=.022); ucho(s, H, .035, .082, .047, .021)
    for i, x, k in (('lb1', -.150, R), ('lb2', -.204, R), ('hb1', -.040, Y), ('hb2', -.094, Y), ('hb3', .094, Y), ('hb4', .040, Y), ('lb3', .204, R), ('lb4', .150, R)): s.gniazdo(i, x, TYL - .052, '43', k, False, '+' if int(i[2:]) % 2 else '-')
    s.box(-.060, TYL - .122, -.004, .060, TYL - .088, 0, 'R_Srebrny', .002, 1, ('z1',)); s.aisg(-.025, TYL - .105, False, -.004); s.aisg(.025, TYL - .105, True, -.004); s.uziom(0, TYL - .018); tylne(s, 'Antenna 4002', H, W, .50)
    for t, x in (('R1', -.177), ('Y1', -.067), ('Y2', .067), ('R2', .177)): s.napis(t, .0065, x, TYL - .028, -.0005, 'R_Napis', 'z')


# ---------------------------------------------------------------- anteny aktywne
def paski_e(s, x, z, h, y, m='R_Napis'):
    if not s.lo:
        for k in range(3): q = z + (k - 1) * h * .36; s.plask([(x - h * .42, y, q - h * .16), (x + h * .42, y, q + h * .06), (x + h * .42, y, q + h * .24), (x - h * .42, y, q + h * .02)], (0, -1, 0), m)


def aau(W, H, D, marka, typ, dr, styl, n, mb, Wb=None, mr='A_Biel'):
    """antena aktywna: gładki radom, odlew radia, radiator z tyłu; na dole panel gniazd (światłowody, zasilanie, uziemienie), uchwyt, obejmy z ramieniem tiltu"""
    def f(s):
        y0 = TYL - D; yr = y0 + dr; Wb = f.Wb or W - .012; gz = min(.075, (D - dr) * .52); yf = TYL - gz
        if s.lo: slup(s, obrys(W, y0, yr, .014, 1), 0, H, mr)
        else:   # radom: łagodny łuk krawędzi i ramka
            slup(s, obrys(W, y0 + .010, yr, .012, 4), 0, H, mr, .004); K = obrys(W - .010, y0, y0 + .016, .0075, 4); slup(s, K, .005, H - .005, mr, .007)
        slup(s, obrys(Wb, yr - .001, yf, .006, 1 if s.lo else 2), .010, H - .010, mb, .003)
        # radiator
        if styl == 'hw':   # krótkie płytki w szachownicę
            kol, rz = (12, 5) if s.lo else (n, max(8, int(H / .048))); dx = (Wb - .030) / (kol - 1); dz = (H - .060) / rz
            for i in range(kol):
                for j in range(rz): z = .030 + j * dz + (dz * .32 if i % 2 else 0); s.box(-Wb / 2 + .015 + i * dx - .0013, yf - .001, z, -Wb / 2 + .015 + i * dx + .0013, TYL, min(z + dz * .62, H - .024), mb, 0, 1, ('y0',))
        else:   # długie pionowe żebra w dwóch blokach, skrajne niższe
            kol = 9 if s.lo else n; dx = (Wb - .020) / (kol - 1); prz = H * .60
            for i in range(kol):
                x = -Wb / 2 + .010 + i * dx; b = max(0, abs(x) / (Wb / 2) - .72) / .28; yk = TYL - gz * .55 * b
                for z0, z1 in ((.075, prz - .008), (prz + .008, H - .020)):
                    c = min(.022, gz * .5); P = [(yf - .001, z0), (yf - .001, z1), (yk, z1 - c), (yk, z0 + c)]; t = .0012; a = [s.bm.verts.new((x - t, y, z)) for y, z in P]; d = [s.bm.verts.new((x + t, y, z)) for y, z in P]; s.f(a, mb); s.f(d[::-1], mb)
                    for k in (1, 2, 3): s.f((a[(k + 1) % 4], a[k], d[k], d[(k + 1) % 4]), mb)
        # boczne użebrowanie i śruby radomu
        if not s.lo:
            for sx in (-1, 1):
                for z in np.linspace(.05, H - .05, max(4, int(H / .13))): s.leb((sx * W / 2, (y0 + .010 + yr) / 2, float(z)), (sx, 0, 0), .0034)
        # uchwyty mocujące i obejmy na rurze
        for zc, g in ((.17, False), (H - .13, True)):
            s.box(-.070, TYL - .006, zc - .030, .070, TYL + .006, zc + .030, 'R_Ocynk', .003, 2); s.ramie(zc, TYL + .006, g); s.obejma(zc)
            for sx in (-1, 1): s.sruba((sx * .056, TYL + .006, zc), (0, 1, 0), .0075)
        # panel gniazd od spodu
        yc = (yr + yf) / 2 if yf - yr > .045 else yr + .020; s.box(-Wb / 2 + .014, yc - .021, -.004, Wb / 2 - .014, yc + .021, .012, 'R_Srebrny', .002, 1, ('z1',)); nz = {'cpri': ('AAU – eCPRI (światłowód)', 'sfp'), 'dc': ('AAU – zasilanie −48 V', 'dc')}
        for i, x in (('cpri', -.06), ('dc', .06)): s.ports.append(dict(id=i, name=nz[i][0], type=nz[i][1], local=[x, -.032, round(-yc, 4)], dir=[0, -1, 0]))
        s.walec((-.06, yc, -.004), (-.06, yc, -.018), .0125, .0125, 20, 'R_Guma', (0, 1), .001); s.walec((-.06, yc, -.018), (-.06, yc, -.03), .0105, .0085, 18, 'R_Guma', (0, 1)); s.dc(.06, yc); s.uziom(Wb / 2 - .024, yc)
        if not s.lo:
            s.walec((-.06, yc, -.0060), (-.06, yc, -.0078), .0132, .0132, 20, 'R_Niebieski', (1, 1))
            for x in (-.095,) + ((-.130,) if W > .36 else ()): s.walec((x, yc, -.004), (x, yc, -.019), .0125, .0120, 20, 'R_Guma', (0, 1), .002); s.walec((x, yc, -.019), (x, yc, -.0196), .006, .006, 12, 'R_Srebrny', (0, 1))   # wolne gniazda optyczne z zaślepkami
            s.aisg(.110 if W > .30 else .095, yc, True, -.004)
            for t, x in (('1', -.06), ('2', -.095), ('-48V', .06)): s.napis(t, .0055, x, yc - .0165, -.0043, 'R_Naklejka', 'z')

        if marka == 'hw':
            s.huawei(0, H - .075, .030, y0 - .0004)
            if not s.lo:
                for sx in (-1, 1): s.uchwyt(sx * (W / 2 - .055), (yr + yf) / 2, H - .012, .070, .030, .005, 'R_Srebrny'); s.uchwyt(sx * (W / 2 - .040), yc + .010, .002, .050, .024, .004, 'R_Srebrny', True)
        elif marka == 'eri':
            paski_e(s, -W * .32, .085, .026, y0 - .0004, 'A_Cien'); s.rura([(-.115, yf + .010, .045), (-.115, TYL - .004, .035), (-.100, TYL + .006, .030), (.100, TYL + .006, .030), (.115, TYL - .004, .035), (.115, yf + .010, .045)], .0065, 10, 'A_Biel')   # biały uchwyt pod radiatorem
        else:
            s.napis('NOKIA', W * .072, 0, H - .13, y0 - .0004, 'R_Nokia')
            if not s.lo:
                for sx in (-1, 1): s.uchwyt(sx * W * .28, (yr + yf) / 2, H - .012, .085, .032, .0055, 'R_Srebrny')
        if not s.lo: s.tabliczka(typ, Wb * .30, H * .60 if styl != 'hw' else H * .5, .060, TYL + .0004); s.kody(-W * .10, .020, .040, y0 - .0004) if marka == 'hw' else None
    f.Wb = Wb; return f


def air21(s):
    """panel antenowy 1420 × 307 mm z radiem wbudowanym w plecy: dwa bloki radiatora, na dole tylko światłowód i zasilanie"""
    W, H, D = .307, 1.42, .200; y0 = TYL - D; dr = .085; yr = y0 + dr; slup(s, obrys(W, y0, yr, .026, 2 if s.lo else 7), 0, H, 'A_Ericsson', .005); slup(s, obrys(W - .03, yr - .001, TYL - .055, .006, 2), .012, H - .10, 'A_Zebra', .003)
    for i in range(7 if s.lo else 19):
        x = -W / 2 + .026 + i * (W - .052) / (6 if s.lo else 18)
        for z0, z1 in ((.05, .62), (.66, 1.28)): s.box(x - .0014, TYL - .056, z0, x + .0014, TYL - (.004 if abs(x) < .11 else .018), z1, 'A_Zebra', 0, 1, ('y0',))
    for zc, g in ((.20, False), (1.22, True)):
        s.box(-.070, TYL - .008, zc - .030, .070, TYL + .006, zc + .030, 'R_Ocynk', .003, 2); s.ramie(zc, TYL + .006, g); s.obejma(zc)
    yc = (yr + TYL - .055) / 2; s.box(-.13, yc - .021, -.004, .13, yc + .021, .014, 'R_Srebrny', .002, 1, ('z1',)); s.sfp(-.06, yc); s.dc(.06, yc); s.uziom(.115, yc); s.ports += [dict(id='cpri', name='AAU – eCPRI (światłowód)', type='sfp', local=[-.06, -.032, round(-yc, 4)], dir=[0, -1, 0]), dict(id='dc', name='AAU – zasilanie −48 V', type='dc', local=[.06, -.032, round(-yc, 4)], dir=[0, -1, 0])]
    if not s.lo: s.sfp(-.09, yc); s.aisg(0, yc, True, -.004)
    paski_e(s, -W * .30, .080, .024, y0 - .0004, 'A_Cien')


MODELE = {
    'ant_k739630': kat_a(1.936, .116, '739 623', 2), 'ant_k739624': kat_a(2.580, .116, '739 624', 2), 'ant_k742215': kat_a(1.296, .135, '742 264', 4), 'ant_k742265': kat_a(1.916, .139, '742 265', 5), 'ant_k742266': kat_a(2.516, .139, '742 266', 5),
    'ant_k741989': kat_f('741 794', False), 'ant_k742212': kat_f('742 212', True), 'ant_k736347': k736347, 'ant_k80010302': k80010302, 'ant_k80010665': kat_800(1.997, '800 10665', 4), 'ant_k80010692': kat_800(2.622, '800 10692', 6),
    'ant_hw_adu4518': hw_adu, 'ant_hw_atr4517': hw_atr(1.499, 'ATR4517R1', '716'), 'ant_hw_atr4518': hw_atr(2.020, 'ATR4518R6', '716'), 'ant_hw_asi4518': hw_atr(2.528, 'ATR4518R11', '43'), 'ant_hw_asi37': hw_asi(1.509, .469, .206, 'ASI4518R37', .16, 1.34), 'ant_hw_aqu4518': hw_asi(2.695, .429, .196, 'ASI4518R10', .20, 2.20),
    'ant_commscope': cs_waska(.269, 1.937, .132, 'DBXLH-6565B', 'r'), 'ant_dbxnh': cs_waska(.301, 1.847, .181, 'DBXNH-6565B', 't'), 'ant_hbxx': cs_waska(.305, 1.297, .166, 'HBXX-6516DS', 'h'),
    'ant_nnhh': cs_szeroka(1.828, 'NNHH-65B-R4'), 'ant_nnhh65c': cs_szeroka(2.438, 'NNHH-65C-R4'), 'ant_nnvv': cs_szeroka(1.828, 'NNVV-65B-R4'), 'ant_rrv4': cs_szeroka(1.848, 'RRV4-65B-R6H4', 12),
    'ant_rfs': rfs(.350, 2.690, .200, 'APXVBL26B2', 4, .33, 2.125), 'ant_rfs_26b': rfs(.499, 2.690, .199, 'APXVBBLL26B', 8, .33, 2.125), 'ant_rfs8': rfs(.469, 2.000, .205, 'APXVBB4L20B', 12, .25, 1.70), 'ant_rfs_26h2': rfs(.469, 2.600, .205, 'APXVBB4L26B2', 12, .33, 2.10), 'ant_rfs_4l24': rfs(.609, 2.436, .215, 'APXVAA4L24', 12, .30, 2.05), 'ant_ericsson8': ericsson4002,
    'aau_huawei': aau(.395, .795, .220, 'hw', 'AAU5613', .062, 'hw', 27, 'A_ZebraJ'), 'aau_hw5636': aau(.385, .730, .160, 'hw', 'AAU5636w', .050, 'hw', 29, 'A_ZebraJ'), 'aau_hw5639': aau(.395, .730, .160, 'hw', 'AAU5639w', .050, 'hw', 25, 'A_ZebraJ'), 'aau_metaaau': aau(.395, .795, .220, 'hw', 'MetaAAU', .070, 'hw', 33, 'A_ZebraJ'),
    'aau_ericsson': aau(.403, .778, .206, 'eri', 'AIR 6449', .060, 'e', 29, 'A_ZebraJ', .330), 'aau_air6419': aau(.408, .717, .184, 'eri', 'AIR 6419', .055, 'e', 31, 'A_ZebraJ', .350), 'aau_air3268': aau(.400, .640, .115, 'eri', 'AIR 3268', .045, 'e', 23, 'A_ZebraJ', .300), 'aau_air6488': aau(.400, .800, .150, 'eri', 'AIR 6488', .050, 'e', 25, 'A_Zebra', .360),
    'aau_nokia': aau(.387, .697, .185, 'nok', 'Habrok 32', .055, 'e', 27, 'A_ZebraJ', .340), 'aau_aeqe': aau(.450, .750, .240, 'nok', 'AEQE', .080, 'e', 29, 'A_ZebraJ', .420), 'aau_air21': air21}


sc, porty = buduj(A, 13, .78)
if 'eksport' in sys.argv:
    ret = {}
    for nz, fn in MODELE.items(): s = A(True); fn(s); s.bm.free(); ret.update({nz: s.ret} if s.ret else {})
    eksport(sc, porty, 'anteny', ret=ret)
    for q in list(bpy.data.scenes):
        if q is not sc: bpy.data.scenes.remove(q)
    bpy.ops.wm.save_as_mainfile(filepath=PROJECT + '/blender/anteny.blend', compress=True)
