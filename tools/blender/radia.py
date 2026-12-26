"""Dokładne modele radii 900 MHz (wymiary z dokumentacji, wygląd ze zdjęć): Huawei RRU3936 i RRU5905, Ericsson RRUS 12, Nokia Flexi FXDB (3TX).
W otwartym Blenderze: exec(open('/home/jurek/Desktop/gra/tools/blender/radia.py').read(), {'__name__': 'radia'}) – osobna scena „Operator – radia”.
Bez okna (zapis do assets/radia i blender/radia.blend):
flatpak run org.blender.Blender -b --factory-startup --python /home/jurek/Desktop/gra/tools/blender/radia.py -- eksport
Układ: rura Ø 76 mm w osi z, radio od strony −y, spód w z = 0. Każdy model ma drugą, uproszczoną wersję „_l” rysowaną z daleka."""
import bpy, bmesh, json, math, os, sys
import numpy as np
from mathutils import Vector, Matrix
PROJECT = '/home/jurek/Desktop/gra'; SCN = 'Operator – radia'; RURA = 0.038; Y1 = -0.075
# nazwa: kolor (liniowy), szorstkość, metaliczność
MATS = {'R_Szary': ((.50, .52, .53), .52, 0), 'R_SzaryHW': ((.40, .44, .47), .5, .1), 'R_Jasny': ((.66, .67, .66), .45, 0), 'R_Wneka': ((.018, .019, .021), .85, 0),
        'R_Alu': ((.60, .61, .62), .36, .75), 'R_Zeliwo': ((.33, .35, .36), .55, .35), 'R_Ocynk': ((.52, .54, .55), .42, .8), 'R_Nikiel': ((.62, .60, .55), .26, .95), 'R_Mosiadz': ((.55, .42, .20), .3, .95),
        'R_Guma': ((.022, .022, .024), .75, 0), 'R_Naklejka': ((.80, .80, .78), .5, 0), 'R_Zolty': ((.85, .52, .02), .5, 0), 'R_Napis': ((.12, .13, .14), .6, 0), 'R_Srebrny': ((.36, .37, .38), .45, .2),
        'R_Zielony': ((.05, .75, .12), .3, 0), 'R_Czerwony': ((.55, .03, .02), .4, 0), 'R_Niebieski': ((.03, .22, .55), .4, 0), 'R_PanelE': ((.52, .56, .53), .5, 0), 'R_HW': ((.62, .02, .03), .4, 0), 'R_Nokia': ((.02, .10, .42), .4, 0)}


class M:
    def __init__(s, lo): s.bm = bmesh.new(); s.lo = lo; s.mats = []; s.ports = []

    def mi(s, m):
        if m not in s.mats: s.mats.append(m)
        return s.mats.index(m)

    def f(s, vs, m):
        try: q = s.bm.faces.new(vs)
        except ValueError: return None
        q.material_index = s.mi(m); return q

    def box(s, x0, y0, z0, x1, y1, z1, m, bev=0.0, seg=2, omin=()):
        """prostopadłościan ze sfazowanymi krawędziami; omin – ścianki pominięte (bo schowane): 'x0 x1 y0 y1 z0 z1'"""
        v = [s.bm.verts.new((x, y, z)) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
        S = dict(x0=(0, 1, 3, 2), x1=(4, 6, 7, 5), y0=(0, 4, 5, 1), y1=(2, 3, 7, 6), z0=(0, 2, 6, 4), z1=(1, 5, 7, 3))
        F = [s.f([v[i] for i in q], m) for k, q in S.items() if k not in omin]
        if bev and not s.lo: bmesh.ops.bevel(s.bm, geom=list({e for q in F for e in q.edges if len(e.link_faces) == 2}), offset=bev, segments=seg, profile=.5, affect='EDGES', clamp_overlap=True, material=-1)

    def quad(s, p, m): s.f([s.bm.verts.new(q) for q in p], m)

    def walec(s, a, b, r0, r1, n, m, dno=(1, 1), faza=0.0, obrot=0.0):
        a, b = Vector(a), Vector(b); d = (b - a).normalized(); n = max(5, n // 2) if s.lo else n; u = d.orthogonal().normalized(); w = d.cross(u); P = [(a, r0), (b, r1)]
        if faza and not s.lo: P = [(a, r0), (b - d * faza, r1), (b, r1 - faza)]
        R = [[s.bm.verts.new(c + (u * math.cos(t) + w * math.sin(t)) * r) for t in (obrot + 2 * math.pi * k / n for k in range(n))] for c, r in P]
        for A, B in zip(R, R[1:]):
            for k in range(n): s.f((A[k], A[(k + 1) % n], B[(k + 1) % n], B[k]), m)
        if dno[0]: s.f(R[0][::-1], m)
        if dno[1]: s.f(R[-1], m)

    def rura(s, pts, r, n, m):
        """gięta rurka (uchwyt): łamana z ciągłymi pierścieniami"""
        pts = [Vector(p) for p in pts]; n = 6 if s.lo else n; R = []; u = None
        for i, p in enumerate(pts):
            d = ((pts[i + 1] - p).normalized() if i + 1 < len(pts) else Vector()) + ((p - pts[i - 1]).normalized() if i else Vector()); d.normalize()
            u = (u - d * u.dot(d)).normalized() if u else d.orthogonal().normalized(); w = d.cross(u); R.append([s.bm.verts.new(p + (u * math.cos(2 * math.pi * k / n) + w * math.sin(2 * math.pi * k / n)) * r) for k in range(n)])
        for A, B in zip(R, R[1:]):
            for k in range(n): s.f((A[k], A[(k + 1) % n], B[(k + 1) % n], B[k]), m)
        s.f(R[0][::-1], m); s.f(R[-1], m)

    def uchwyt(s, x, y, z, w, h, r, m, dol=False):
        k = -1 if dol else 1; c = min(.018, h * .6); g = [(-w / 2, 0), (-w / 2, h - c)] + [(-w / 2 + c * (1 - math.cos(t)), h - c + c * math.sin(t)) for t in (.5, 1.05)] + [(-w / 2 + c, h), (w / 2 - c, h)] + [(w / 2 - c * (1 - math.cos(t)), h - c + c * math.sin(t)) for t in (1.05, .5)] + [(w / 2, h - c), (w / 2, 0)]
        s.rura([(x + a, y, z + k * b) for a, b in g], r, 10, m)

    def sruba(s, p, d, r, m='R_Ocynk', podk=True):
        if s.lo: return
        p, d = Vector(p), Vector(d)
        if podk: s.walec(p, p + d * .0012, r * 1.55, r * 1.55, 12, m, (0, 1))
        s.walec(p, p + d * (r * .9 + .001), r, r, 6, m, (0, 1))

    def leb(s, p, d, r, m='R_Nikiel'):
        """łeb śruby torx: płaski walec z ciemnym gniazdem"""
        if s.lo: return
        p, d = Vector(p), Vector(d); s.walec(p, p + d * r * .55, r, r * .92, 10, m, (0, 1)); s.walec(p + d * r * .56, p + d * r * .58, r * .45, r * .45, 6, 'R_Wneka', (0, 1))

    def napis(s, t, h, x, z, y, m, kier='y', srodek=True):
        """tekst wycięty z blachy na ściance przedniej (kier 'y') albo spodniej (kier 'z')"""
        if s.lo: return
        c = bpy.data.curves.new('t', 'FONT'); c.body = t; c.size = h * 1.38; c.resolution_u = 2; c.align_x = 'CENTER' if srodek else 'LEFT'; c.align_y = 'CENTER'; o = bpy.data.objects.new('t', c); bpy.context.scene.collection.objects.link(o); bpy.context.view_layer.update()
        me = o.to_mesh(); T = (lambda p: (x + p.x, y, z + p.y)) if kier == 'y' else (lambda p: (x + p.x, z - p.y, y)); V = [s.bm.verts.new(T(v.co)) for v in me.vertices]; N = Vector((0, -1, 0)) if kier == 'y' else Vector((0, 0, -1))
        for p in me.polygons:
            q = s.f([V[i] for i in p.vertices], m)
            if q:
                q.normal_update()
                if q.normal.dot(N) < 0: q.normal_flip()
        o.to_mesh_clear(); bpy.data.objects.remove(o); bpy.data.curves.remove(c)

    def ramka(s, x0, x1, z0, z1, y, m): s.quad([(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)], m)

    def kody(s, x, z, w, y):   # naklejka z kodem kreskowym
        h = w * .5; s.ramka(x, x + w, z, z + h, y, 'R_Naklejka')
        if s.lo: return
        xx = x + w * .06; k = 0
        while xx < x + w * .9: g = w * (.012, .026, .012, .04, .02)[k % 5]; s.ramka(xx, xx + g, z + h * .12, z + h * .5, y - .0003, 'R_Napis'); xx += g + w * (.02, .014, .03)[k % 3]; k += 1
        for i in range(3): s.ramka(x + w * .06, x + w * (.8 - .13 * i), z + h * (.62 + .11 * i), z + h * (.67 + .11 * i), y - .0003, 'R_Napis')

    def ostrzezenie(s, x, z, a, y):
        if s.lo: return
        for k, m, d in ((1, 'R_Napis', 0), (.8, 'R_Zolty', .0002)): s.f([s.bm.verts.new((x + a * k * u, y - d, z + a * k * v)) for u, v in ((-.5, -.29), (.5, -.29), (0, .577))], m)
        s.ramka(x - a * .035, x + a * .035, z - .02 * a, z + .26 * a, y - .0004, 'R_Napis'); s.ramka(x - a * .035, x + a * .035, z - .13 * a, z - .06 * a, y - .0004, 'R_Napis')

    # --- złącza (spód, w dół); czubek zawsze na z = −0,030, tam siada nakrętka kabla
    def rf(s, x, y, z=0.0, zas=False):
        """7/16 DIN: kołnierz z czterema śrubami, sześciokątna nakrętka, gwint, tuleja i trzpień"""
        k = .0165; s.box(x - k, y - k, z - .004, x + k, y + k, z, 'R_Nikiel', .002, 1, ('z1',))
        for a in (-1, 1):
            for b in (-1, 1): s.leb((x + a * .0125, y + b * .0125, z - .004), (0, 0, -1), .0024)
        s.walec((x, y, z - .004), (x, y, z - .009), .0145, .0145, 6, 'R_Nikiel', (0, 1))
        if s.lo: s.walec((x, y, z - .009), (x, y, -.03), .0115, .0115, 12, 'R_Nikiel', (0, 1)); return
        zz = z - .009; n = max(3, int((zz + .028) / .0032)); g = (zz + .028) / n
        for i in range(n): s.walec((x, y, zz - i * g), (x, y, zz - i * g - g / 2), .0112, .0124, 16, 'R_Nikiel', (0, 0)); s.walec((x, y, zz - i * g - g / 2), (x, y, zz - (i + 1) * g), .0124, .0112, 16, 'R_Nikiel', (0, 0))
        if zas: s.walec((x, y, -.022), (x, y, -.036), .0155, .0155, 18, 'R_Guma', (1, 1), .002); return
        s.walec((x, y, -.028), (x, y, -.03), .0112, .0105, 16, 'R_Nikiel', (0, 0)); s.walec((x, y, -.03), (x, y, -.0299), .0105, .0082, 16, 'R_Nikiel', (0, 0)); s.walec((x, y, -.0299), (x, y, -.022), .0082, .0082, 16, 'R_Wneka', (0, 1)); s.walec((x, y, -.022), (x, y, -.029), .0032, .0032, 8, 'R_Mosiadz', (0, 1))

    def sfp(s, x, y, m='R_Alu'):
        s.box(x - .0085, y - .0075, -.017, x + .0085, y + .0075, 0, m, .001, 1, ('z1',)); s.walec((x, y, -.017), (x, y, -.022), .0095, .0095, 14, 'R_Guma', (1, 1)); s.walec((x, y, -.022), (x, y, -.03), .0088, .0075, 14, 'R_Guma', (0, 1))
        if not s.lo: s.walec((x, y, -.0185), (x, y, -.0202), .0101, .0101, 14, 'R_Niebieski', (1, 1))

    def dc(s, x, y):
        s.box(x - .017, y - .013, -.010, x + .017, y + .013, 0, 'R_Guma', .002, 1, ('z1',)); s.walec((x, y, -.010), (x, y, -.020), .0125, .0125, 6, 'R_Guma', (0, 1)); s.walec((x, y, -.020), (x, y, -.03), .0112, .0095, 16, 'R_Guma', (0, 1))
        if not s.lo: s.walec((x, y, -.0115), (x, y, -.0135), .0148, .0148, 16, 'R_Czerwony', (1, 1))

    def uziom(s, x, y):
        s.walec((x, y, 0), (x, y, -.012), .003, .003, 8, 'R_Mosiadz', (0, 1)); s.sruba((x, y, -.003), (0, 0, -1), .0052, 'R_Mosiadz')

    def port(s, i, x, y):
        N = dict(ant1=('RRU – ANT A (TX/RX)', 'rf'), ant2=('RRU – ANT B (TX/RX)', 'rf'), cpri=('RRU – CPRI (światłowód)', 'sfp'), dc=('RRU – zasilanie −48 V', 'dc'))[i]; s.ports.append(dict(id=i, name=N[0], type=N[1], local=[round(x, 4), -.032, round(-y, 4)], dir=[0, -1, 0]))

    def mocowanie(s, H, w=.16):
        """płyta z przetłoczeniem i dwie obejmy na rurę: szczęki w V, pręty gwintowane, nakrętki z podkładkami"""
        s.box(-w / 2, Y1, .045, w / 2, Y1 + .004, H - .045, 'R_Ocynk', .0012, 1)
        for sx in (-1, 1): s.box(sx * w / 2 - (.004 if sx > 0 else 0), Y1 + .004, .045, sx * w / 2 + (0 if sx > 0 else .004), Y1 + .016, H - .045, 'R_Ocynk')
        for zc in (.095, H - .095):
            s.box(-.066, Y1 + .004, zc - .021, .066, Y1 + .014, zc + .021, 'R_Ocynk', .0015, 1)
            for k in (-1, 1):   # szczęki obejmujące rurę z obu stron
                for sx in (-1, 1): s.f([s.bm.verts.new(p) for p in ((sx * .062, k * (RURA + .004), zc - .02), (sx * .024, k * (RURA + .004), zc - .02), (sx * .024, k * (RURA + .004), zc + .02), (sx * .062, k * (RURA + .004), zc + .02))][::(1 if sx * k > 0 else -1)], 'R_Ocynk'); s.box(min(sx * .022, sx * .066), min(k * .022, k * (RURA + .004)), zc - .02, max(sx * .022, sx * .066), max(k * .022, k * (RURA + .004)), zc + .02, 'R_Ocynk', .001, 1)
                s.box(-.066, min(k * (RURA + .003), k * (RURA + .011)), zc - .02, .066, max(k * (RURA + .003), k * (RURA + .011)), zc + .02, 'R_Ocynk', .0015, 1)
            for sx in (-1, 1): s.walec((sx * .054, Y1 + .006, zc), (sx * .054, RURA + .032, zc), .0052, .0052, 8, 'R_Alu', (0, 1)); s.sruba((sx * .054, RURA + .011, zc), (0, 1, 0), .0088); s.sruba((sx * .054, RURA + .019, zc), (0, 1, 0), .0088, podk=False)

    def huawei(s, x, z, h, y):
        """znak z ośmiu płatków i napis"""
        if s.lo: return
        for i in range(8):
            t = math.radians(-6 + 27.4 * i); c, q = math.cos(t), math.sin(t); s.f([s.bm.verts.new((x + (c * a - q * b) * h, y, z + (q * a + c * b) * h)) for a, b in ((.1, 0), (.45, -.13), (.8, -.12), (.95, 0), (.8, .12), (.45, .13))], 'R_HW')
        s.napis('HUAWEI', h * .55, x, z - h * .62, y, 'R_Napis')

    def dioda(s, x, z, y, m='R_Zielony'):
        if not s.lo: s.walec((x, y, z), (x, y - .0012, z), .0022, .0018, 8, m, (0, 1))


def obrys(W, y0, y1, r, n):
    P = []
    for cx, cy, a in ((-W / 2 + r, y0 + r, 180), (W / 2 - r, y0 + r, 270), (W / 2 - r, y1 - r, 0), (-W / 2 + r, y1 - r, 90)):
        for k in range(n + 1): t = math.radians(a + 90 * k / n); P.append((cx + r * math.cos(t), cy + r * math.sin(t)))
    return P


def slup(s, P, z0, z1, m, faza=0.0):
    c = (sum(p[0] for p in P) / len(P), sum(p[1] for p in P) / len(P)); sk = lambda f: [(c[0] + (x - c[0]) * (1 - f / max(abs(x - c[0]), 1e-6) if abs(x - c[0]) > f else 1), c[1] + (y - c[1]) * (1 - f / max(abs(y - c[1]), 1e-6) if abs(y - c[1]) > f else 1)) for x, y in P]
    W = [(P, z0), (P, z1)] if not faza or s.lo else [(sk(faza), z0), (P, z0 + faza), (P, z1 - faza), (sk(faza), z1)]; R = [[s.bm.verts.new((x, y, z)) for x, y in Q] for Q, z in W]; n = len(P)
    for A, B in zip(R, R[1:]):
        for k in range(n): s.f((A[k], A[(k + 1) % n], B[(k + 1) % n], B[k]), m)
    s.f(R[0][::-1], m); s.f(R[-1], m)


def hw_spod(s, W, y0, xs):
    """spód radia Huawei: wnęka z gniazdami, opisy, RET, uziemienie, diody na dolnej krawędzi"""
    yc = (y0 + Y1) / 2; s.box(-W / 2 + .012, y0 + .012, -.003, W / 2 - .012, Y1 - .008, .001, 'R_Zeliwo', .001, 1, ('z1',))
    for i, x in zip(('ant1', 'ant2'), xs[:2]): s.rf(x, yc, -.003); s.port(i, x, yc)
    s.sfp(xs[2], yc); s.port('cpri', xs[2], yc); s.dc(xs[3], yc); s.port('dc', xs[3], yc); s.uziom(W / 2 - .016, yc + .022); s.uziom(W / 2 - .016, yc - .022)
    if s.lo: return
    x = (xs[0] + xs[1]) / 2; s.walec((x, yc, -.003), (x, yc, -.012), .0085, .0085, 14, 'R_Nikiel', (0, 1)); s.walec((x, yc, -.012), (x, yc, -.02), .0095, .009, 14, 'R_Guma', (1, 1))   # RET (AISG) z zaślepką
    for t, x in (('ANT_A', xs[0]), ('RET', x), ('ANT_B', xs[1]), ('CPRI', xs[2]), ('PWR', xs[3])): s.napis(t, .0048, x, y0 + .021, -.0033, 'R_Naklejka', 'z')


def hw_uchwyty(s, W, H, y0):
    """dwa skośne łapy-uchwyty u góry, charakterystyczne dla obudów „blade”"""
    for sx in (-1, 1):
        x0, x1 = sorted((sx * (W / 2 - .030), sx * (W / 2 - .012))); P = [(y0 + .030, H - .004), (y0 + .070, H - .004), (y0 + .060, H + .030), (y0 + .036, H + .030)]
        A = [s.bm.verts.new((x0, y, z)) for y, z in P]; B = [s.bm.verts.new((x1, y, z)) for y, z in P]; s.f(A[::-1], 'R_Srebrny'); s.f(B, 'R_Srebrny')
        for k in range(4): s.f((A[k], A[(k + 1) % 4], B[(k + 1) % 4], B[k]), 'R_Srebrny')
    s.walec((-W / 2 + .012, y0 + .048, H + .024), (W / 2 - .012, y0 + .048, H + .024), .0075, .0075, 12, 'R_Srebrny')


def rru5905(s):
    """400 × 300 × 100 mm: front z drobną kratą szczelin między pionowymi żebrami, gładszy pas u góry, cztery śruby, trójkąt ostrzegawczy"""
    W, H, D = .30, .40, .10; y0 = Y1 - D; yf = y0 + .006; slup(s, obrys(W, yf, Y1, .008, 1 if s.lo else 3), 0, H, 'R_SzaryHW', .003); zk = H * .735
    n = 9 if s.lo else 19; g = (W - .024) / n
    for i in range(n + 1): x = -W / 2 + .012 + i * g; s.box(x - .0026, y0, .014, x + .0026, yf, H - .014, 'R_SzaryHW', 0, 1, ('y1',))
    if s.lo: s.ramka(-W / 2 + .014, W / 2 - .014, .02, zk, y0 + .0045, 'R_Srebrny')
    else:
        r = 34; dz = (zk - .022) / r
        for i in range(n):
            x0 = -W / 2 + .012 + i * g + .0026; x1 = x0 + g - .0052
            for k in range(r): z = .02 + k * dz; s.ramka(x0, x1, z, z + dz * .52, yf - .0004, 'R_Wneka')
        for k in range(3):   # poziome przetłoczenia w górnym pasie
            z = zk + .02 + k * .03; s.box(-W / 2 + .013, yf - .003, z, W / 2 - .013, yf, z + .003, 'R_SzaryHW', 0, 1, ('y1',))
    for x in (-.048, .048):
        for z in (H * .60, H * .82): s.walec((x, yf, z), (x, y0 - .0025, z), .0105, .0095, 18, 'R_SzaryHW', (0, 1)); s.walec((x, y0 - .0025, z), (x, y0 - .0028, z), .0068, .0068, 14, 'R_Wneka', (0, 1)); s.leb((x, y0 - .0026, z), (0, -1, 0), .0048)
    s.box(-.030, y0 - .0016, H - .052, .030, yf, H - .018, 'R_Naklejka', .001, 1, ('y1',)); s.huawei(0, H - .030, .013, y0 - .0021); s.box(.096, y0 - .001, H * .86, .128, yf, H * .94, 'R_SzaryHW', 0, 1, ('y1',)); s.ostrzezenie(.112, H * .90, .021, y0 - .0014)
    for sx in (-1, 1):   # boczne żebra
        for k in range(2 if s.lo else 5): y = yf + .014 + k * (.066 if s.lo else .0165); s.box(min(sx * W / 2, sx * (W / 2 + .004)), y - .0014, .03, max(sx * W / 2, sx * (W / 2 + .004)), y + .0014, H - .03, 'R_SzaryHW')
    for i, m in enumerate(('R_Zielony', 'R_Czerwony', 'R_Zielony', 'R_Zielony', 'R_Zielony', 'R_Zielony')): s.dioda(.052 + i * .012, .008, yf, m)
    s.kody(-.128, .0025, .02, yf - .0006); hw_uchwyty(s, W, H, y0); hw_spod(s, W, y0, (-.105, -.035, .040, .092)); s.mocowanie(H)


def rru3936(s):
    """400 × 300 × 100 mm, 13,5 kg: starsza obudowa „blade” – pionowe żebra przez całą wysokość, tabliczka, klapka wnęki kablowej z boku"""
    W, H, D = .30, .40, .10; y0 = Y1 - D; yf = y0 + .022; slup(s, obrys(W, yf, Y1, .010, 1 if s.lo else 4), 0, H, 'R_Szary', .003)
    n = 11 if s.lo else 25; T = (H - .118, H - .042)
    for i in range(n):   # żebra zwężane ku krawędzi; pod tabliczką przerwane
        x = -W / 2 + .013 + i * (W - .026) / (n - 1)
        for z0, z1 in (((.022, T[0]), (T[1], H - .016)) if abs(x) < .062 else ((.022, H - .016),)):
            c = min(.012, (z1 - z0) / 3); P = [(yf, z0), (yf, z1), (y0, z1 - c), (y0, z0 + c)]; A = [s.bm.verts.new((x - (.0022 if j < 2 else .0014), y, z)) for j, (y, z) in enumerate(P)]; B = [s.bm.verts.new((x + (.0022 if j < 2 else .0014), y, z)) for j, (y, z) in enumerate(P)]
            s.f(A, 'R_Szary'); s.f(B[::-1], 'R_Szary')
            for j in (1, 2, 3): k = (j + 1) % 4; s.f((A[k], A[j], B[j], B[k]), 'R_Szary')
    s.box(-.060, y0 + .002, T[0] + .003, .060, yf, T[1] - .003, 'R_Jasny', .002, 2, ('y1',)); s.huawei(0, H - .070, .026, y0 + .0014)
    s.box(-W / 2 + .004, yf - .005, .002, W / 2 - .004, yf, .019, 'R_Szary', .0015, 1, ('y1',))   # dolna listwa z diodami
    for i, (m, t) in enumerate((('R_Zielony', 'RUN'), ('R_Czerwony', 'ALM'), ('R_Zielony', 'ACT'), ('R_Zielony', 'VSWR'), ('R_Zielony', 'CPRI0'), ('R_Zielony', 'CPRI1'))): x = .030 + i * .018; s.dioda(x, .013, yf - .005, m); s.napis(t, .0032, x, .0062, yf - .0053, 'R_Napis')
    s.kody(-.135, .0045, .024, yf - .0056); s.ostrzezenie(-.095, .0095, .013, yf - .0056)
    s.box(W / 2 - .001, yf + .012, .015, W / 2 + .004, Y1 - .012, .135, 'R_Szary', .0015, 2)   # klapka wnęki kablowej
    for z in (.026, .124): s.leb((W / 2 + .004, (yf + Y1) / 2, z), (1, 0, 0), .0045)
    for k in range(2 if s.lo else 4): y = yf + .014 + k * (.045 if s.lo else .015); s.box(-W / 2 - .004, y - .0014, .03, -W / 2, y + .0014, H - .03, 'R_Szary'); s.box(W / 2, y - .0014, .155, W / 2 + .004, y + .0014, H - .03, 'R_Szary')
    hw_uchwyty(s, W, H, y0); hw_spod(s, W, y0, (-.105, -.035, .040, .092)); s.mocowanie(H)


def rrus12(s):
    """z osłoną przeciwsłoneczną 500 × 431 × 182 mm: gładka jasna osłona z dwoma pasami sześciokątnych otworów, pod nią odlew z żebrami, u dołu panel opisowy"""
    W, D = .431, .182; y0 = Y1 - D; zb, zt = .072, .468; Wk = .395; yk = y0 + .026
    slup(s, obrys(Wk, yk, Y1, .012, 1 if s.lo else 3), .004, zt - .012, 'R_Zeliwo', .003)
    for i in range(7 if s.lo else 21):   # żebra odlewu – widać je pod osłoną i przez otwory
        x = -Wk / 2 + .012 + i * (Wk - .024) / (6 if s.lo else 20)
        s.box(x - .002, y0 + .010, .070 if abs(x) < .134 else .010, x + .002, yk, zt - .02, 'R_Zeliwo', 0, 1, ('y1',)) if abs(x) > .088 else None
    # osłona: front z otworami, boki i dach
    t = .0016; hx = .0062; kol = 6; px = hx * 2 * math.cos(math.pi / 6) + .0024; pz = px * math.sqrt(3) / 2; rz = int((zt - .035 - (zb + .055)) / pz); pas = []
    for sx in (-1, 1): x0 = sx * .150 - (kol + .5) * px / 2; pas.append((x0, x0 + (kol + .5) * px))
    gz = zb + .055, zb + .055 + rz * pz
    if s.lo:
        s.ramka(-W / 2 + .004, W / 2 - .004, zb, zt, y0, 'R_Jasny')
        for a, b in pas: s.ramka(a, b, gz[0], gz[1], y0 - .0006, 'R_Srebrny')
    else:
        xs = [-W / 2 + .004, pas[0][0], pas[0][1], pas[1][0], pas[1][1], W / 2 - .004]
        for i, (a, b) in enumerate(zip(xs, xs[1:])):
            if i in (1, 3): s.ramka(a, b, zb, gz[0], y0, 'R_Jasny'); s.ramka(a, b, gz[1], zt, y0, 'R_Jasny')
            else: s.ramka(a, b, zb, zt, y0, 'R_Jasny')
        for a, b in pas:   # prawdziwe otwory: pierścień wokół każdego sześciokąta i krótka ścianka w głąb blachy
            for r in range(rz):
                zc = gz[0] + (r + .5) * pz; of = (r % 2) * px / 2
                for k in range(kol):
                    xc = a + px / 2 + k * px + of; h = [(xc + hx * math.sin(q), zc + hx * math.cos(q)) for q in (math.pi / 3 * j for j in range(6))]; xa = a if k == 0 else xc - px / 2; xb = b if k == kol - 1 else xc + px / 2
                    o = [(xc, zc + pz / 2), (xb, zc + pz / 2), (xb, zc - pz / 2), (xc, zc - pz / 2), (xa, zc - pz / 2), (xa, zc + pz / 2)]; O = [s.bm.verts.new((x, y0, z)) for x, z in o]; A = [s.bm.verts.new((x, y0, z)) for x, z in h]; B = [s.bm.verts.new((x, y0 + t, z)) for x, z in h]
                    for j in range(6): i2 = (j + 1) % 6; s.f((A[j], A[i2], O[i2], O[j]), 'R_Jasny'); s.f((A[i2], A[j], B[j], B[i2]), 'R_Srebrny')
    for sx in (-1, 1):   # zagięcie i bok osłony
        x = sx * W / 2; a = sx * (W / 2 - .004); P = [(a, y0), (sx * (W / 2 - .0012), y0 + .0012), (x, y0 + .004), (x, Y1 - .035)]
        for (xa, ya), (xb, yb) in zip(P, P[1:]): q = [(xa, ya, zb), (xb, yb, zb), (xb, yb, zt), (xa, ya, zt)]; s.quad(q if sx > 0 else q[::-1], 'R_Jasny')
        q = [(x - sx * t, y0 + .004, zb), (x - sx * t, Y1 - .035, zb), (x - sx * t, Y1 - .035, zt), (x - sx * t, y0 + .004, zt)]; s.quad(q if sx < 0 else q[::-1], 'R_Srebrny')
        for z in (.13, .29, .43): s.leb((x, Y1 - .055, z), (sx, 0, 0), .005)
        s.box(min(sx * .186, sx * .207), y0 + .006, -.040, max(sx * .186, sx * .207), y0 + .036, .070, 'R_Guma', .003, 2)   # czarne nogi osłaniające złącza
        s.box(min(sx * .180, sx * .210), y0 + .004, .046, max(sx * .180, sx * .210), y0 + .040, .078, 'R_Srebrny', .002, 1); s.leb((sx * .195, y0 + .004, .062), (0, -1, 0), .005)
        s.box(min(sx * .196, sx * .213), Y1 - .046, .10, max(sx * .196, sx * .213), Y1 - .004, .42, 'R_Srebrny', .002, 1)
    s.box(-W / 2 + .002, y0 + .001, zt - .0016, W / 2 - .002, Y1 - .035, zt, 'R_Jasny'); s.box(-.024, y0 - .002, zb - .006, .024, y0 + .012, zb + .004, 'R_Jasny', .002, 1)   # dach osłony i zatrzask
    # znak: trzy ukośne paski i napis (wytłoczone, szare)
    if not s.lo:
        for k in range(3): z = zb + .052 + k * .011; s.f([s.bm.verts.new((x, y0 - .0006, z + dz)) for x, dz in ((-.012, 0), (.012, .0085), (.012, .0135), (-.012, .005))], 'R_Srebrny')
        s.napis('ERICSSON', .0085, 0, zb + .034, y0 - .0006, 'R_Srebrny')
    # panel opisowy pod osłoną
    s.box(-.130, y0 + .012, .012, .130, yk, .066, 'R_PanelE', .002, 1, ('y1',)); yp = y0 + .0115
    if not s.lo:
        s.napis('RRUS', .0065, -.124, .059, yp, 'R_Napis', srodek=False); s.kody(-.124, .034, .040, yp); s.ostrzezenie(-.066, .044, .017, yp); s.ostrzezenie(-.044, .044, .017, yp); s.napis('CE', .010, -.104, .023, yp, 'R_Napis'); s.napis('-48 V', .005, .006, .058, yp, 'R_Napis')
        for i, (x, z, m) in enumerate(((.058, .056, 'R_Czerwony'), (.058, .043, 'R_Zielony'), (.058, .030, 'R_Zolty'), (.098, .056, 'R_Zielony'), (.098, .043, 'R_Zielony'))): s.dioda(x, z, yp, m); s.ramka(x + .006, x + .013, z - .0006, z + .0006, yp, 'R_Napis')
        s.walec((.080, yp, .030), (.080, yp - .003, .030), .0055, .005, 14, 'R_Srebrny', (0, 1)); s.napis('1', .005, .117, .056, yp, 'R_Napis'); s.napis('2', .005, .117, .043, yp, 'R_Napis')
    yc = -.150; s.box(-.182, y0 + .040, -.004, .182, Y1 - .012, .005, 'R_Zeliwo', .001, 1, ('z1',))
    for i, x in (('ant1', -.052), ('ant2', .055)): s.rf(x, yc, -.004); s.port(i, x, yc)
    s.sfp(.120, yc); s.port('cpri', .120, yc); s.sfp(.146, yc) if not s.lo else 0; s.dc(-.140, yc); s.port('dc', -.140, yc); s.uziom(-.100, yc)
    if not s.lo:
        for x in (-.018, .001, .020): s.walec((x, yc, -.004), (x, yc, -.012), .0042, .0042, 6, 'R_Mosiadz', (0, 1)); s.walec((x, yc, -.012), (x, yc, -.026), .0036, .0044, 10, 'R_Guma', (1, 1))   # RXA I/O, RXA Out, RXB I/O z zaślepkami
        for t_, x in (('Power', -.140), ('ALD', -.100), ('A', -.052), ('RX I/O', .001), ('B', .055), ('1', .120), ('2', .146)): s.napis(t_, .0055, x, y0 + .049, -.0043, 'R_Naklejka', 'z')
    s.uchwyt(0, (y0 + Y1) / 2 + .01, zt - .004, .17, .036, .0085, 'R_Jasny'); s.mocowanie(zt, .19)


def fxdb(s):
    """moduł Flexi RF 3TX: frezowana skrzynia 447 × 422 × 133 mm, pokrywa na 34 śrubach, kanał chłodzenia z boku, od spodu sześć złączy RF, uchwyt i kostka zasilania"""
    W, H, D = .447, .422, .133; y0 = Y1 - D; slup(s, obrys(W - .016, y0 + .014, Y1, .004, 1), 0, H, 'R_Alu', .002)
    s.box(-W / 2, y0, .006, W / 2, y0 + .015, H - .004, 'R_Alu', .0025, 2); s.box(-W / 2 + .018, y0 - .0012, .024, W / 2 - .018, y0, H - .022, 'R_Alu', .0008, 1, ('y1',))   # pokrywa z polem frezowanym
    if not s.lo:
        P = [(-W / 2 + .009 + i * (W - .018) / 9, z) for i in range(10) for z in (.015, H - .013)] + [(x, .015 + k * (H - .028) / 8) for k in range(1, 8) for x in (-W / 2 + .009, W / 2 - .009)]
        for x, z in P: s.leb((x, y0, z), (0, -1, 0), .0042)
    for sx in (-1, 1):   # boki: wzdłużne żebra i uszy montażowe
        for k in range(2 if s.lo else 6): y = y0 + .026 + k * (.07 if s.lo else .0165); s.box(min(sx * (W / 2 - .008), sx * W / 2), y - .0022, .012, max(sx * (W / 2 - .008), sx * W / 2), y + .0022, H - .008, 'R_Alu', .0006, 1)
        for z in (.05, .22, .372): s.box(min(sx * (W / 2 - .010), sx * (W / 2 + .003)), Y1 - .030, z, max(sx * (W / 2 - .010), sx * (W / 2 + .003)), Y1 - .004, z + .022, 'R_Alu', .002, 1); s.leb((sx * (W / 2 + .003), Y1 - .017, z + .011), (sx, 0, 0), .0048)
    s.box(-.070, y0 - .0024, H - .098, .070, y0, H - .058, 'R_Naklejka', .001, 1, ('y1',)); s.napis('NOKIA', .021, 0, H - .078, y0 - .0028, 'R_Nokia'); s.kody(-.19, .034, .055, y0 - .0018); s.ostrzezenie(-.110, .045, .024, y0 - .0018); s.napis('Flexi RF Module 3TX', .0085, .085, .046, y0 - .0018, 'R_Napis')
    # czoło ze złączami skierowane w dół
    s.box(-W / 2 + .010, y0 + .016, -.005, W / 2 - .010, Y1 - .004, .001, 'R_Alu', .0015, 1, ('z1',)); ya, yb = y0 + .036, Y1 - .034; X = [-.185, -.115, -.045, .035, .105, .175]
    for i, x in enumerate(X):
        if i < 2 or not s.lo: s.rf(x, ya, -.005, i > 1)
        if i < 2: s.port('ant%d' % (i + 1), x, ya)
        s.napis('ANT%d' % (i + 1), .006, x, ya + .024, -.0054, 'R_Napis', 'z')
    s.sfp(.055, yb); s.port('cpri', .055, yb); s.dc(.150, yb); s.port('dc', .150, yb)
    if not s.lo:
        for x in (.080, .105): s.sfp(x, yb)
        for t_, x in (('OPT1', .055), ('OPT2', .080), ('OPT3', .105), ('PWR', .150)): s.napis(t_, .005, x, yb + .019, -.0054, 'R_Napis', 'z')
        s.box(-.195, yb - .010, -.013, -.155, yb + .010, -.005, 'R_Guma', .002, 1, ('z1',)); s.napis('EAC', .005, -.175, yb + .016, -.0054, 'R_Napis', 'z')
    s.uchwyt(-.055, yb, -.004, .13, .032, .006, 'R_Zeliwo', True); s.uziom(.195, yb); s.mocowanie(H, .19)


MODELE = {'rru_hw_3936': rru3936, 'rru_hw_5905': rru5905, 'rru_ericsson_rrus12': rrus12, 'rru_nokia_fxdb': fxdb}


def material(n):
    m = bpy.data.materials.get(n) or bpy.data.materials.new(n); m.use_nodes = True; b = next(x for x in m.node_tree.nodes if x.type == 'BSDF_PRINCIPLED'); c, r, k = MATS[n]
    b.inputs['Base Color'].default_value = (*c, 1); b.inputs['Roughness'].default_value = r; b.inputs['Metallic'].default_value = k; m.diffuse_color = (*c, 1); return m


def buduj(klasa=M, w_rzedzie=99, odstep=.62):
    sc = bpy.data.scenes.get(SCN) or bpy.data.scenes.new(SCN)
    if bpy.context.window: bpy.context.window.scene = sc
    for o in list(sc.objects):   # tylko modele z tego skryptu; światła i kamery zostają
        if o.type == 'MESH' and o.name.split('.')[0].removesuffix('_l') in MODELE: bpy.data.objects.remove(o)
    for me in list(bpy.data.meshes):
        if not me.users and me.name.split('.')[0].removesuffix('_l') in MODELE: bpy.data.meshes.remove(me)
    porty = {}
    for i, (nz, fn) in enumerate(MODELE.items()):
        for lo in (False, True):
            s = klasa(lo); fn(s); bmesh.ops.remove_doubles(s.bm, verts=s.bm.verts, dist=.00002) if lo else None; me = bpy.data.meshes.new(nz + ('_l' if lo else '')); s.bm.to_mesh(me); s.bm.free()
            for m in s.mats: me.materials.append(material(m))
            me.polygons.foreach_set('use_smooth', [True] * len(me.polygons)); me.set_sharp_from_angle(angle=math.radians(32)); o = bpy.data.objects.new(me.name, me); sc.collection.objects.link(o); o.location = ((i % w_rzedzie) * odstep - .93, (i // w_rzedzie) * 3.0 + (1.2 if lo else 0), 0)
            if not lo: porty[nz] = s.ports
            me.calc_loop_triangles(); print('%s: %d trójkątów, %d materiałów' % (me.name, len(me.loop_triangles), len(s.mats)))
    return sc, porty


def eksport(sc, porty, nazwa='radia', **dod):
    out = PROJECT + '/assets/' + nazwa; os.makedirs(out, exist_ok=True); meshes = {}; blob = bytearray()
    for o in sc.objects:
        if o.type != 'MESH' or o.name.removesuffix('_l') not in MODELE: continue
        me = o.data; me.calc_loop_triangles(); nt = len(me.loop_triangles); nl = len(me.loops); g = lambda c, a, n, t: (lambda x: (c.foreach_get(a, x), x)[1])(np.empty(n, t))
        tl = g(me.loop_triangles, 'loops', nt * 3, np.int64); tm = np.repeat(g(me.loop_triangles, 'material_index', nt, np.int64), 3); lv = g(me.loops, 'vertex_index', nl, np.int64); co = g(me.vertices, 'co', len(me.vertices) * 3, np.float32).reshape(-1, 3); cn = g(me.corner_normals, 'vector', nl * 3, np.float32).reshape(-1, 3)
        P = co[lv][:, [0, 2, 1]] * (1, 1, -1); N = cn[:, [0, 2, 1]] * (1, 1, -1); e = dict(submeshes=[], bounds=[P.min(0).tolist(), P.max(0).tolist()], proto=1)
        for i, m in enumerate(me.materials):
            l = tl[tm == i]
            if not len(l): continue
            v = np.concatenate([P[l], N[l]], 1).astype('<f4'); _, a, inv = np.unique(np.round(v * (20000, 20000, 20000, 60, 60, 60)).astype(np.int64), axis=0, return_index=True, return_inverse=True); k = np.argsort(a); nr = np.empty_like(k); nr[k] = np.arange(len(k)); v = v[a[k]]; ix = nr[inv.ravel()].astype('<u4')
            p = len(blob); blob += np.ascontiguousarray(v[:, :3]).tobytes(); n = len(blob); blob += np.ascontiguousarray(v[:, 3:]).tobytes(); q = len(blob); blob += ix.tobytes(); c, r, mt = MATS[m.name]
            e['submeshes'].append(dict(material=dict(name=m.name, color=list(c), rough=r, kind=4, metal=mt), count=len(ix), index=q, position=p, normal=n))
        meshes[o.name] = e
    open(out + '/%s.bin' % nazwa, 'wb').write(blob); json.dump(dict(meshes=meshes, models=porty, **dod), open(out + '/%s.json' % nazwa, 'w'), ensure_ascii=False); print('[%s] zapisano' % nazwa, len(meshes), 'modeli, %.2f MB' % (len(blob) / 1e6))


sc, porty = buduj()
if 'eksport' in sys.argv:
    eksport(sc, porty)
    for q in list(bpy.data.scenes):
        if q is not sc: bpy.data.scenes.remove(q)
    bpy.ops.wm.save_as_mainfile(filepath=PROJECT + '/blender/radia.blend', compress=True)
