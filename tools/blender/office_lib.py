"""Siedziba operatora: materiały, narzędzia do modelowania i meble. Układ: środek dawnego garażu, przód = -Y, Z od gruntu, metry.
Używane przez office.py (w żywym Blenderze przez MCP albo bez okna)."""
import bpy, bmesh, math, json, os, random
from mathutils import Vector, Matrix
PROJECT = '/home/jurek/Desktop/gra'
F0 = 0.12          # poziom podłogi
GRAF = json.load(open(PROJECT + '/assets/office/grafiki.json'))
SCN = 'Operator – siedziba'

# ------------------------------------------------------------------ materiały
# kind: 0 tekstura (triplanarnie), 4 kolor, 6 świecący, 8 szkło, 9 atlas grafik (emis 0 = zwykły druk)
MATS = {}


def mat(name, color=(.8, .8, .8), rough=.5, metal=0., tex=None, tile=1., emis=0., kind=None, bake=1):
    k = kind if kind is not None else 0 if tex else 6 if emis else 4
    MATS[name] = dict(kind=k, tex=tex or '', color=list(color), rough=rough, metal=metal, tile=tile, emis=emis, bake=bake if k in (0, 4) else 0)


mat('B_Grafit', (.050, .055, .062), .42, .35)                 # blacha RAL 7016
mat('B_GrafitPanel', (.075, .082, .092), .48, .2)
mat('B_Bialy', (.80, .80, .79), .45)
mat('B_Kompozyt', (.78, .79, .80), .28, .1)
mat('B_Alu', (.56, .57, .58), .32, .85)
mat('B_Chrom', (.75, .75, .76), .14, 1.)
mat('B_Mosiadz', (.72, .52, .26), .28, .9)
mat('B_Czarny', (.018, .018, .02), .5)
mat('B_CzarnyMat', (.03, .031, .034), .78)
mat('B_Szary', (.30, .31, .32), .55)
mat('B_SzaryCiemny', (.12, .125, .13), .6)
mat('B_Beton', (.95, .95, .95), .8, tex='concrete', tile=2.6)
mat('B_Kostka', (1.5, 1.45, 1.4), .85, tex='pavement', tile=1.6)
mat('B_Dab', (1., 1., 1.), .42, tex='dab', tile=1.2)
mat('B_Fornir', (1., .98, .95), .45, tex='fornir', tile=.9)
mat('B_Orzech', (.42, .30, .23), .42, tex='fornir', tile=.8)
mat('B_Lamela', (.80, .62, .48), .6, tex='fornir', tile=1.1)
mat('B_Gres', (1.05, 1.05, 1.05), .2, tex='gres', tile=1.2)
mat('B_GresCiemny', (.36, .37, .39), .25, tex='gres', tile=1.2)
mat('B_Wykladzina', (.52, .56, .64), .95, tex='wykladzina', tile=1.0)
mat('B_Epoksyd', (.42, .45, .47), .22)
mat('B_Sciana', (.84, .83, .80), .85)
mat('B_ScianaZiel', (.105, .175, .155), .8)
mat('B_ScianaGranat', (.055, .095, .16), .8)
mat('B_Sufit', (.86, .86, .85), .9)
mat('B_Tynk', (1.62, 1.82, 2.14), .85, tex='plaster', tile=2.0)
mat('B_Cegla', (1.05, .80, .70), .85, tex='brick', tile=1.7)
mat('B_Dachowka', (.085, .088, .095), .55)
mat('B_DachowkaB', (.105, .108, .114), .5)
mat('B_Membrana', (.26, .265, .27), .85)
mat('B_TkaninaSzara', (.23, .24, .26), .95)
mat('B_TkaninaGranat', (.045, .075, .14), .95)
mat('B_TkaninaMusz', (.62, .36, .07), .95)
mat('B_TkaninaJasna', (.56, .53, .47), .95)
mat('B_Skora', (.030, .024, .021), .38)
mat('B_SkoraBraz', (.20, .095, .045), .45)
mat('B_Lisc', (.045, .135, .035), .5)
mat('B_LiscJasny', (.10, .22, .05), .5)
mat('B_Ziemia', (.045, .03, .02), .95)
mat('B_Doniczka', (.62, .60, .56), .6)
mat('B_Karton', (.40, .26, .13), .9)
mat('B_Czerwony', (.55, .025, .02), .35)
mat('B_Pomarancz', (.80, .24, .03), .45)
mat('B_Zolty', (.80, .52, .04), .5)
mat('B_Niebieski', (.03, .13, .42), .4)
mat('B_Zielony', (.04, .26, .11), .45)
mat('B_Papier', (.85, .84, .80), .8)
mat('B_Drewno', (.95, .82, .66), .7, tex='planks', tile=1.4)
mat('B_Stal', (.42, .43, .44), .4, .7)
mat('B_Rusztowanie', (.62, .63, .64), .35, .8)
mat('B_StalRdza', (.20, .095, .05), .8, .3)
mat('B_Pustak', (.50, .49, .47), .95)
mat('B_CeglaPal', (.42, .14, .08), .85)
mat('B_Piasek', (.55, .42, .25), .95)
mat('B_Szklo', (.6, .7, .75), .04, kind=8)
mat('B_LED', (1., .97, .92), 1., emis=5.5)
mat('B_LEDcieply', (1., .78, .50), 1., emis=5.)
mat('B_LEDziel', (.2, 1., .4), 1., emis=2.5)
mat('B_LEDnieb', (.2, .5, 1.), 1., emis=2.5)
mat('B_Ekran', (1., 1., 1.), 1., emis=1.25, kind=9)
mat('B_Grafika', (1., 1., 1.), .55, emis=0., kind=9)


def material(name):
    m = bpy.data.materials.get(name)
    if m and m.get('op'):
        return m
    m = m or bpy.data.materials.new(name)
    d = MATS[name]
    m['op'] = json.dumps(d)
    m.use_nodes = True
    nt = m.node_tree
    b = next(n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED')
    b.inputs['Base Color'].default_value = (*[min(c, 1) for c in d['color']], 1)
    b.inputs['Roughness'].default_value = d['rough']
    b.inputs['Metallic'].default_value = d['metal']
    m.diffuse_color = (*[min(c, 1) for c in d['color']], 1)
    if d['kind'] == 0:
        co = nt.nodes.new('ShaderNodeTexCoord'); mp = nt.nodes.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1 / d['tile'],) * 3
        nt.links.new(co.outputs['Object'], mp.inputs['Vector'])
        out = {}
        for k in ('albedo', 'arm'):
            t = nt.nodes.new('ShaderNodeTexImage'); t.projection = 'BOX'; t.projection_blend = .1
            t.image = bpy.data.images.load('%s/assets/textures/%s/%s.jpg' % (PROJECT, d['tex'], k), check_existing=True)
            if k == 'arm': t.image.colorspace_settings.name = 'Non-Color'
            nt.links.new(mp.outputs['Vector'], t.inputs['Vector']); out[k] = t
        mul = nt.nodes.new('ShaderNodeVectorMath'); mul.operation = 'MULTIPLY'; mul.inputs[1].default_value = d['color']
        nt.links.new(out['albedo'].outputs['Color'], mul.inputs[0]); nt.links.new(mul.outputs[0], b.inputs['Base Color'])
        sep = nt.nodes.new('ShaderNodeSeparateColor'); nt.links.new(out['arm'].outputs['Color'], sep.inputs[0]); nt.links.new(sep.outputs[1], b.inputs['Roughness'])
    if d['kind'] == 6:
        b.inputs['Emission Color'].default_value = (*d['color'], 1); b.inputs['Emission Strength'].default_value = d['emis']
    if d['kind'] == 9:
        t = nt.nodes.new('ShaderNodeTexImage'); t.image = bpy.data.images.load(PROJECT + '/assets/office/grafiki.png', check_existing=True)
        nt.links.new(t.outputs['Color'], b.inputs['Base Color'])
        if d['emis']:
            nt.links.new(t.outputs['Color'], b.inputs['Emission Color']); b.inputs['Emission Strength'].default_value = d['emis']
    if d['kind'] == 8:
        b.inputs['Transmission Weight'].default_value = 1.; b.inputs['IOR'].default_value = 1.1
        b.inputs['Alpha'].default_value = .25; m.diffuse_color = (.6, .75, .85, .25)
    return m


T = lambda x=0, y=0, z=0: Matrix.Translation((x, y, z))
RZ = lambda a: Matrix.Rotation(math.radians(a), 4, 'Z')
RX = lambda a: Matrix.Rotation(math.radians(a), 4, 'X')
RY = lambda a: Matrix.Rotation(math.radians(a), 4, 'Y')


class G:
    """jedna bryła zbierana z prymitywów (każdy z własnym materiałem)"""

    def __init__(s, name):
        s.name, s.v, s.f, s.fm, s.fuv, s.mats, s.M = name, [], [], [], [], [], Matrix()

    def mi(s, m):
        if m not in s.mats: s.mats.append(m)
        return s.mats.index(m)

    def add(s, vs, fs, m, uvs=None, M=None):
        M = s.M @ M if M is not None else s.M
        o = len(s.v); flip = M.determinant() < 0
        s.v += [tuple(M @ Vector(p)) for p in vs]
        for i, f in enumerate(fs):
            s.f.append([o + k for k in (reversed(f) if flip else f)]); s.fm.append(s.mi(m[i] if isinstance(m, (list, tuple)) else m))
            u = uvs[i] if uvs else None
            s.fuv.append(list(reversed(u)) if u and flip else u)

    def box(s, x0, y0, z0, x1, y1, z1, m, bev=.004, M=None):
        x0, x1 = sorted((x0, x1)); y0, y1 = sorted((y0, y1)); z0, z1 = sorted((z0, z1))
        b = min(bev, .45 * min(x1 - x0, y1 - y0, z1 - z0))
        if b < 3e-4:
            v = [(x, y, z) for z in (z0, z1) for y in (y0, y1) for x in (x0, x1)]
            return s.add(v, [(0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)], m, M=M)
        c, h = ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), ((x1 - x0) / 2, (y1 - y0) / 2, (z1 - z0) / 2)
        v, ix = [], {}
        for sx in (-1, 1):
            for sy in (-1, 1):
                for sz in (-1, 1):
                    for a in range(3):
                        p = [c[0] + sx * (h[0] - b), c[1] + sy * (h[1] - b), c[2] + sz * (h[2] - b)]
                        p[a] = c[a] + (sx, sy, sz)[a] * h[a]
                        ix[(sx, sy, sz, a)] = len(v); v.append(tuple(p))
        f = []

        def face(ids):
            p = [Vector(v[i]) for i in ids]; n = (p[1] - p[0]).cross(p[2] - p[0]); q = sum(p, Vector()) / len(p) - Vector(c)
            f.append(ids if n.dot(q) > 0 else ids[::-1])
        for a in range(3):
            o = [k for k in range(3) if k != a]
            for t in (-1, 1):
                q = []
                for (p1, p2) in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    k = [0, 0, 0]; k[a], k[o[0]], k[o[1]] = t, p1, p2; q.append(ix[(*k, a)])
                face(q)
            for p1 in (-1, 1):
                for p2 in (-1, 1):
                    k = [0, 0, 0]; k[o[0]], k[o[1]] = p1, p2; q = []
                    for t, w in ((-1, 0), (1, 0), (1, 1), (-1, 1)): k[a] = t; q.append(ix[(*k, o[w])])
                    face(q)
        for sx in (-1, 1):
            for sy in (-1, 1):
                for sz in (-1, 1): face([ix[(sx, sy, sz, a)] for a in range(3)])
        s.add(v, f, m, M=M)

    def miekki(s, x0, y0, z0, x1, y1, z1, b, m, seg=4, M=None, brzuch=0.):
        """miękka bryła (tapicerka): prostopadłościan z pełnym zaokrągleniem promieniem b; brzuch = wybrzuszenie góry"""
        c = Vector(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)); h = Vector((abs(x1 - x0) / 2, abs(y1 - y0) / 2, abs(z1 - z0) / 2)); b = min(b, h.x, h.y, h.z) * .999
        lat = [-90 + 90 * k / seg for k in range(seg + 1)] + [90 * k / seg for k in range(seg + 1)]; lon = [q * 90 + 90 * k / seg for q in range(4) for k in range(seg + 1)]
        v = []; n = len(lon)
        for i, la in enumerate(lat):
            for j, lo in enumerate(lon):
                a, o = math.radians(la), math.radians(lo); d = Vector((math.cos(a) * math.cos(o), math.cos(a) * math.sin(o), math.sin(a))); q = (j // (seg + 1)); sg = ((1, 1), (-1, 1), (-1, -1), (1, -1))[q]
                v.append((c.x + sg[0] * (h.x - b) + b * d.x, c.y + sg[1] * (h.y - b) + b * d.y, c.z + (1 if i > seg else -1) * (h.z - b) + b * d.z))
        f = [(i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j) for i in range(len(lat) - 1) for j in range(n)]
        t = (len(lat) - 1) * n; w = [t + k * (seg + 1) for k in range(4)]; o = len(v); v.append((c.x, c.y, c.z + h.z + brzuch)); f += [(w[k], w[(k + 1) % 4], o) for k in range(4)]; f.append((3 * (seg + 1), 2 * (seg + 1), seg + 1, 0))
        s.add(v, f, m, M=M)

    def poduszka(s, w, h, g, m, M=None, n=9):
        """poduszka ozdobna w płaszczyźnie XZ, środek w (0, 0, 0)"""
        v = []; f = []
        for sg in (-1, 1):
            for j in range(n + 1):
                for i in range(n + 1): u, q = 2 * i / n - 1, 2 * j / n - 1; e = ((1 - u ** 4) * (1 - q ** 4)) ** .5; k = 1 - .10 * (1 - abs(u)) * abs(q) ** 3; k2 = 1 - .10 * (1 - abs(q)) * abs(u) ** 3; v.append((u * w / 2 * k2, sg * g / 2 * e, q * h / 2 * k))
        A = (n + 1) ** 2
        for j in range(n):
            for i in range(n): a = j * (n + 1) + i; f += [(a, a + 1, a + n + 2, a + n + 1), (A + a + n + 1, A + a + n + 2, A + a + 1, A + a)]
        s.add(v, f, m, M=M)

    def cbox(s, x, y, z, w, d, h, m, bev=.004, M=None):
        """skrzynka: środek w poziomie, dół w pionie"""
        s.box(x - w / 2, y - d / 2, z, x + w / 2, y + d / 2, z + h, m, bev, M)

    def lathe(s, prof, m, n=24, M=None, caps=True):
        """bryła obrotowa wokół Z; prof = [(r, z), …] od dołu"""
        v = [(r * math.cos(a), r * math.sin(a), z) for (r, z) in prof for a in [2 * math.pi * k / n for k in range(n)]]
        f = [(i * n + k, i * n + (k + 1) % n, (i + 1) * n + (k + 1) % n, (i + 1) * n + k) for i in range(len(prof) - 1) for k in range(n)]
        if caps:
            if prof[0][0] > 1e-4: f.append(tuple(range(n))[::-1])
            if prof[-1][0] > 1e-4: f.append(tuple((len(prof) - 1) * n + k for k in range(n)))
        s.add(v, f, m, M=M)

    def cyl(s, x, y, z, r, h, m, n=20, bev=.003, M=None):
        b = min(bev, r * .4, h * .4)
        s.lathe([(r - b, 0), (r, b), (r, h - b), (r - b, h)] if b > 1e-4 else [(r, 0), (r, h)], m, n, (M or Matrix()) @ T(x, y, z))

    def tube(s, pts, r, m, n=8, caps=True):
        P = [Vector(p) for p in pts]; R = r if isinstance(r, (list, tuple)) else [r] * len(P)
        v, f, up = [], [], None
        for i, p in enumerate(P):
            d = ((P[i] - P[i - 1]).normalized() if i else Vector()) + ((P[i + 1] - P[i]).normalized() if i + 1 < len(P) else Vector())
            d.normalize()
            if up is None: up = d.orthogonal().normalized()
            up = (up - d * up.dot(d)).normalized(); w = d.cross(up)
            v += [tuple(p + (up * math.cos(a) + w * math.sin(a)) * R[i]) for a in [2 * math.pi * k / n for k in range(n)]]
        for i in range(len(P) - 1): f += [(i * n + k, i * n + (k + 1) % n, (i + 1) * n + (k + 1) % n, (i + 1) * n + k) for k in range(n)]
        if caps: f += [tuple(range(n))[::-1], tuple((len(P) - 1) * n + k for k in range(n))]
        s.add(v, f, m)

    def prism(s, poly, h, m, M=None):
        """wielokąt (x, y) przeciwnie do zegara, wyciągnięty w górę o h"""
        n = len(poly)
        s.add([(x, y, 0) for x, y in poly] + [(x, y, h) for x, y in poly], [tuple(range(n))[::-1], tuple(range(n, 2 * n))] + [(k, (k + 1) % n, n + (k + 1) % n, n + k) for k in range(n)], m, M=M)

    def img(s, reg, w, h, M=None, m='B_Grafika', crop=(0, 0, 1, 1)):
        """grafika z atlasu na prostokącie w płaszczyźnie XZ, przód = -Y, środek w (0, 0, 0)"""
        x, y, a, b = GRAF[reg]; x, y, a, b = x + a * crop[0], y + b * crop[1], a * (crop[2] - crop[0]), b * (crop[3] - crop[1])
        s.add([(-w / 2, 0, -h / 2), (w / 2, 0, -h / 2), (w / 2, 0, h / 2), (-w / 2, 0, h / 2)], [(0, 1, 2, 3)], m,
              [[(x, 1 - y - b), (x + a, 1 - y - b), (x + a, 1 - y), (x, 1 - y)]], M)

    def plate(s, rects, holes, th, m_top, m_bot=None, m_side=None, M=None):
        """płyta z otworami: suma prostokątów (u0, v0, u1, v1) minus otwory, gruba na th wzdłuż +Z; wierzch = m_top"""
        m_bot = m_bot or m_top; m_side = m_side or m_top
        U = sorted({round(q, 4) for r in rects + holes for q in (r[0], r[2])}); V = sorted({round(q, 4) for r in rects + holes for q in (r[1], r[3])})
        ins = lambda R, u, v: any(a < u < c and b < v < d for a, b, c, d in R)
        S = {(i, j): ins(rects, (U[i] + U[i + 1]) / 2, (V[j] + V[j + 1]) / 2) and not ins(holes, (U[i] + U[i + 1]) / 2, (V[j] + V[j + 1]) / 2)
             for i in range(len(U) - 1) for j in range(len(V) - 1)}
        # łączenie komórek w większe prostokąty (mniej trójkątów i szwów mapy światła)
        todo = {k for k, q in S.items() if q}; vs, fs, ms = [], [], []

        def quad(p, mm): o = len(vs); vs.extend(p); fs.append((o, o + 1, o + 2, o + 3)); ms.append(mm)
        while todo:
            i, j = min(todo); i1 = i
            while (i1 + 1, j) in todo: i1 += 1
            j1 = j
            while all((k, j1 + 1) in todo for k in range(i, i1 + 1)): j1 += 1
            for a in range(i, i1 + 1):
                for b in range(j, j1 + 1): todo.discard((a, b))
            a, b, c, d = U[i], V[j], U[i1 + 1], V[j1 + 1]
            quad([(a, b, th), (c, b, th), (c, d, th), (a, d, th)], m_top); quad([(a, d, 0), (c, d, 0), (c, b, 0), (a, b, 0)], m_bot)
        for (i, j), q in S.items():
            if not q: continue
            a, b, c, d = U[i], V[j], U[i + 1], V[j + 1]
            if not S.get((i - 1, j)): quad([(a, d, 0), (a, b, 0), (a, b, th), (a, d, th)], m_side)
            if not S.get((i + 1, j)): quad([(c, b, 0), (c, d, 0), (c, d, th), (c, b, th)], m_side)
            if not S.get((i, j - 1)): quad([(a, b, 0), (c, b, 0), (c, b, th), (a, b, th)], m_side)
            if not S.get((i, j + 1)): quad([(c, d, 0), (a, d, 0), (a, d, th), (c, d, th)], m_side)
        s.add(vs, fs, ms, M=M)

    def wall(s, p, q, z0, z1, th, holes, m_out, m_in, m_side=None):
        """ściana: lico zewnętrzne od p do q (zewnętrze po prawej stronie kierunku p→q), otwory (odległość od p, z0, odległość, z1)"""
        d = Vector((q[0] - p[0], q[1] - p[1], 0)); L = d.length; d.normalize(); n = Vector((d.y, -d.x, 0))
        # końce cofnięte o 4 mm: czoło ściany nie leży w jednej płaszczyźnie z licem ściany prostopadłej (inaczej w grze migoczą na rogu)
        e = .004; p = (p[0] + d.x * e, p[1] + d.y * e); L -= 2 * e; holes = [(h[0] - e, h[1], h[2] - e, h[3]) for h in holes]
        M = Matrix(((d.x, 0, n.x, p[0] - n.x * th), (d.y, 0, n.y, p[1] - n.y * th), (0, 1, 0, 0), (0, 0, 0, 1)))
        s.plate([(0, z0, L, z1)], [tuple(h) for h in holes], th, m_out, m_in, m_side or m_out, M)

    def finish(s, cz='meble', coll=None, smooth=38):
        me = bpy.data.meshes.new(s.name)
        me.from_pydata(s.v, [], s.f)
        for m in s.mats: me.materials.append(material(m))
        me.polygons.foreach_set('material_index', s.fm)
        if any(s.fuv):
            uv = me.uv_layers.new(name='Grafika')
            for p, u in zip(me.polygons, s.fuv):
                if u:
                    for l, q in zip(p.loop_indices, u): uv.data[l].uv = q
        me.polygons.foreach_set('use_smooth', [True] * len(me.polygons))
        me.set_sharp_from_angle(angle=math.radians(smooth)); me.update()
        ob = bpy.data.objects.new(s.name, me); ob['cz'] = cz
        w = ob.modifiers.new('Gładkie krawędzie', 'WEIGHTED_NORMAL'); w.keep_sharp = True; w.weight = 100
        (coll or bpy.context.scene.collection).objects.link(ob)
        return ob


# ------------------------------------------------------------------ meble (początek układu na podłodze, przód = -Y)
def krzeslo(g, M, tk='B_TkaninaSzara', wys=True, ramy='B_Czarny'):
    """fotel biurowy z siatkowym oparciem na pięcioramiennej podstawie; siada się przodem do -Y"""
    o = g.M; g.M = o @ M
    for k in range(5):
        a = math.radians(90 + 72 * k); c, s = math.cos(a), math.sin(a)
        g.tube([(c * .03, s * .03, .115), (c * .16, s * .16, .10), (c * .29, s * .29, .075)], [.022, .018, .013], 'B_Alu' if wys else ramy, 7)
        for q in (-1, 1): g.lathe([(.026, -.009), (.028, 0), (.026, .009)], 'B_CzarnyMat', 12, T(c * .29 - s * .014 * q, s * .29 + c * .014 * q, .028) @ RZ(math.degrees(a)) @ RX(90))
    g.lathe([(.035, .08), (.035, .16), (.026, .165), (.026, .30), (.019, .305), (.019, .42)], ramy, 14)
    g.box(-.12, -.10, .40, .12, .12, .445, ramy, .012)
    # siedzisko – poduszka z zaokrągloną krawędzią
    pr = [(.90, 0), (.985, .018), (1., .040), (.96, .062), (.80, .074), (0.001, .078)]
    n = 28; v = []; f = []
    for (k, z) in pr:
        for i in range(n):
            a = 2 * math.pi * i / n; c, s = math.cos(a), math.sin(a); e = .42
            x, y = .25 * k * math.copysign(abs(c) ** e, c), .245 * k * math.copysign(abs(s) ** e, s)
            v.append((x, y, .445 + z + (-.018 if y < -.17 * k else 0) + .012 * (abs(x) / .25) ** 2))
    for r in range(len(pr) - 1): f += [(r * n + i, r * n + (i + 1) % n, (r + 1) * n + (i + 1) % n, (r + 1) * n + i) for i in range(n)]
    f.append(tuple(range(n))[::-1]); g.add(v, f, tk)
    # oparcie: rama i wypukła siatka
    H = .60 if wys else .46; nx, nz = 8, 9; v = []
    dep = lambda t, u: .245 + .035 * math.sin(t * math.pi * .9 + .25) * -1 + .085 * t - .055 * (1 - u * u)
    for lay in (0, .022):
        for j in range(nz + 1):
            t = j / nz; w = (.205 + .03 * math.sin(math.pi * min(t * 1.15, 1))) * (1 - .16 * max(0, t - .75) / .25)
            for i in range(nx + 1): u = 2 * i / nx - 1; v.append((u * w, dep(t, u) + lay, .56 + t * H))
    A = (nx + 1) * (nz + 1); f = []
    for j in range(nz):
        for i in range(nx):
            a = j * (nx + 1) + i; f += [(a, a + 1, a + nx + 2, a + nx + 1), (A + a + nx + 1, A + a + nx + 2, A + a + 1, A + a)]
    ring = [i for i in range(nx + 1)] + [j * (nx + 1) + nx for j in range(1, nz + 1)] + [nz * (nx + 1) + i for i in range(nx - 1, -1, -1)] + [j * (nx + 1) for j in range(nz - 1, 0, -1)]
    f += [(ring[k], A + ring[k], A + ring[(k + 1) % len(ring)], ring[(k + 1) % len(ring)]) for k in range(len(ring))]
    g.add(v, f, tk)
    rim = [Vector(v[k]) + Vector((0, .011, 0)) for k in ring]; g.tube([tuple(p) for p in rim + [rim[0]]], .012, ramy, 6, False)
    g.tube([(0, .08, .42), (0, .22, .43), (0, .285, .50), (0, .27, .70)], [.026, .026, .022, .016], ramy, 8)
    for q in (-1, 1):
        g.tube([(q * .12, .02, .425), (q * .27, .02, .43), (q * .285, .02, .47), (q * .285, .02, .64)], .013, ramy, 7); g.box(q * .285 - .035, -.13, .64, q * .285 + .035, .12, .668, 'B_CzarnyMat', .011)
    g.M = o


def krzeslo_gosc(g, M, tk='B_TkaninaMusz', nogi='B_Czarny'):
    """krzesło kubełkowe na czterech nogach"""
    o = g.M; g.M = o @ M; n = 12
    v = []; rows = 11
    for lay in (0, 1):
        for j in range(rows + 1):
            t = j / rows
            if t < .5: y, z = -.21 + t * 2 * .36, .455 - .03 * math.sin(t * 2 * math.pi * .5); w = .21 + .02 * t
            else: k = (t - .5) * 2; y, z = .15 + .10 * math.sin(k * math.pi / 2) + .05 * k * k, .425 + .02 * k + .40 * k ** 1.25; w = (.225 - .02 * k * k) * (1 - .55 * max(0, (k - .62) / .38) ** 2.4)
            for i in range(n + 1): u = 2 * i / n - 1; v.append((u * w, y - (.05 * abs(u) ** 3 if t > .5 else 0) + lay * (.0 if t < .5 else .014), z + .055 * abs(u) ** 3 * (1 - max(0, t - .5)) - lay * (.016 if t < .6 else 0)))
    A = (n + 1) * (rows + 1); f = []
    for j in range(rows):
        for i in range(n): a = j * (n + 1) + i; f += [(a, a + 1, a + n + 2, a + n + 1), (A + a + n + 1, A + a + n + 2, A + a + 1, A + a)]
    ring = list(range(n + 1)) + [j * (n + 1) + n for j in range(1, rows + 1)] + [rows * (n + 1) + i for i in range(n - 1, -1, -1)] + [j * (n + 1) for j in range(rows - 1, 0, -1)]
    f += [(ring[k], A + ring[k], A + ring[(k + 1) % len(ring)], ring[(k + 1) % len(ring)]) for k in range(len(ring))]; g.add(v, f, tk)
    for a, b in ((-1, -1), (1, -1), (-1, 1), (1, 1)): g.tube([(a * .10, b * .09, .41), (a * .165, b * .15, .39), (a * .225, b * .225, .005)], [.012, .012, .009], nogi, 8)
    g.tube([(-.165, -.15, .39), (.165, -.15, .39), (.165, .15, .39), (-.165, .15, .39), (-.165, -.15, .39)], .009, nogi, 6)
    g.M = o


def monitor(g, M, reg='poczta', w=.54, h=.315, ramie=False, m='B_Ekran'):
    """monitor na nóżce; ekran w stronę -Y, dół układu = blat"""
    o = g.M; g.M = o @ M; z = .115
    if not ramie:
        g.box(-.12, -.05, 0, .12, .11, .010, 'B_Alu', .004); g.box(-.022, .045, .008, .022, .063, .30, 'B_Alu', .004)
    g.box(-w / 2, -.010, z, w / 2, .012, z + h, 'B_Czarny', .005); g.box(-w / 2 + .08, .012, z + .05, w / 2 - .08, .035, z + h - .06, 'B_CzarnyMat', .012)
    g.img(reg, w - .014, h - .016, T(0, -.0106, z + h / 2), m); g.M = o


def stanowisko(g, M, reg='poczta', reg2=None, w=1.6, d=.8, blat='B_Fornir', nogi='B_Grafit', kontener=True, laptop=False):
    """biurko: siedzi się po stronie -Y, monitor świeci w stronę -Y"""
    o = g.M; g.M = o @ M; h = .735
    g.box(-w / 2, -d / 2, h - .026, w / 2, d / 2, h, blat, .004)
    for q in (-1, 1):
        x = q * (w / 2 - .09)
        g.box(x - .025, -d / 2 + .06, 0, x + .025, d / 2 - .06, .03, nogi, .006); g.box(x - .025, -d / 2 + .06, h - .055, x + .025, d / 2 - .06, h - .027, nogi, .004)
        for y in (-d / 2 + .085, d / 2 - .085): g.box(x - .025, y - .025, .02, x + .025, y + .025, h - .03, nogi, .005)
    g.box(-w / 2 + .1, d / 2 - .10, h - .07, w / 2 - .1, d / 2 - .06, h - .03, nogi, .003)
    g.box(-w / 2 + .14, d / 2 - .075, .30, w / 2 - .14, d / 2 - .058, h - .06, blat, .002)                       # osłona nóg
    g.box(-.45, d / 2 - .20, h - .13, .45, d / 2 - .11, h - .115, 'B_CzarnyMat', .002)                          # korytko na kable
    if reg2:
        monitor(g, T(-.285, d / 2 - .20, h) @ RZ(9), reg); monitor(g, T(.285, d / 2 - .20, h) @ RZ(-9), reg2)
    else: monitor(g, T(0, d / 2 - .22, h), reg, .60, .345)
    g.box(-.225, -.12, h, .225, .035, h + .012, 'B_Czarny', .004); g.img('klawiatura', .436, .143, T(0, -.0425, h + .0126) @ RX(-90))
    g.lathe([(.028, 0), (.031, .010), (.026, .026), (.012, .033), (.001, .034)], 'B_Czarny', 14, T(.33, -.05, h) @ Matrix.Scale(1.45, 4, (0, 1, 0))); g.box(.26, -.16, h, .46, .06, h + .003, 'B_CzarnyMat', .001)
    # telefon, kubek, papiery, lampka
    x = -w / 2 + .20
    g.box(x - .09, -.02, h, x + .09, .18, h + .03, 'B_SzaryCiemny', .010, RX(0)); g.box(x - .083, -.005, h + .03, x - .033, .17, h + .062, 'B_Czarny', .014); g.box(x - .005, .10, h + .03, x + .075, .155, h + .034, 'B_LEDnieb', 0)
    for r in range(4):
        for c in range(3): g.box(x + .002 + c * .024, .005 + r * .02, h + .03, x + .020 + c * .024, .019 + r * .02, h + .034, 'B_Szary', .001)
    kubek(g, T(w / 2 - .30, .10, h)); g.box(w / 2 - .32, -.32, h, w / 2 - .11, -.03, h + .012, 'B_Papier', .001, T(0, 0, 0)); g.box(w / 2 - .30, -.29, h + .012, w / 2 - .10, -.0, h + .018, 'B_Niebieski', .002)
    if kontener:
        x0 = w / 2 - .56; g.box(x0, -.28, .05, x0 + .40, .26, .60, blat, .004)
        for k in range(3): g.box(x0 + .006, -.298, .06 + k * .18, x0 + .394, -.28, .235 + k * .18, 'B_Bialy' if blat != 'B_Orzech' else blat, .003); g.box(x0 + .13, -.312, .165 + k * .18, x0 + .27, -.298, .177 + k * .18, 'B_Alu', .003)
        for a in (.05, .35):
            for b in (-.22, .20): g.cyl(x0 + a, b, 0, .022, .05, 'B_CzarnyMat', 12)
    x0 = -w / 2 + .16; g.box(x0, -.06, .02, x0 + .175, .30, .42, 'B_Czarny', .008); g.box(x0 + .05, -.063, .37, x0 + .12, -.06, .376, 'B_LEDnieb', 0)
    g.M = o


def kubek(g, M, m='B_Bialy'):
    o = g.M; g.M = o @ M; g.lathe([(.032, 0), (.038, .006), (.040, .09), (.036, .09), (.033, .015), (.001, .012)], m, 18, caps=False); g.lathe([(.035, .074), (.001, .074)], 'B_Ziemia', 18, caps=False)
    g.tube([(.038, 0, .075), (.062, 0, .068), (.064, 0, .040), (.038, 0, .024)], .005, m, 7); g.M = o


def regal(g, M, w=.9, h=1.9, d=.36, pol=5, m='B_Fornir', tyl='B_Bialy', zawartosc='segregatory', drzwi=0, seed=1):
    """regał: przód -Y; drzwi = ile dolnych półek zamkniętych"""
    o = g.M; g.M = o @ M; R = random.Random(seed); t = .02
    g.box(-w / 2, -d / 2, 0, -w / 2 + t, d / 2, h, m, .002); g.box(w / 2 - t, -d / 2, 0, w / 2, d / 2, h, m, .002); g.box(-w / 2 + t, d / 2 - .012, .05, w / 2 - t, d / 2, h, tyl, 0)
    g.box(-w / 2 + t, -d / 2 + .02, 0, w / 2 - t, -d / 2 + .04, .06, m, .001); s = (h - .06 - t) / pol
    for k in range(pol + 1): g.box(-w / 2 + t, -d / 2 + .003, .06 + k * s, w / 2 - t, d / 2 - .012, .06 + k * s + t, m, .0015)
    if drzwi:
        for q in (-1, 1): g.box(min(0, q * w / 2) + .002, -d / 2 - .018, .07, max(0, q * w / 2) - .002, -d / 2, .06 + drzwi * s + t - .004, 'B_Bialy', .003); g.box(q * .03 - .006, -d / 2 - .036, .06 + drzwi * s - .22, q * .03 + .006, -d / 2 - .018, .06 + drzwi * s - .08, 'B_Alu', .003)
    for k in range(drzwi, pol):
        z = .06 + k * s + t; x = -w / 2 + t + .02; hh = s - t
        typ = zawartosc if zawartosc != 'mix' else ('segregatory', 'ksiazki', 'dekor')[(k + seed) % 3]
        if typ == 'segregatory' and hh > .31:
            col = R.choice(('B_Czarny', 'B_Niebieski', 'B_Zielony', 'B_Czerwony', 'B_Szary'))
            while x < w / 2 - .10:
                if R.random() < .13: x += .075; col = R.choice(('B_Czarny', 'B_Niebieski', 'B_Zielony', 'B_Szary')); continue
                g.box(x, -d / 2 + .03, z, x + .072, -d / 2 + .315, z + .31, col, .003); g.box(x + .014, -d / 2 + .0285, z + .13, x + .058, -d / 2 + .03, z + .27, 'B_Papier', 0); g.lathe([(.012, 0), (.012, .002)], 'B_Chrom', 10, T(x + .036, -d / 2 + .03, z + .055) @ RX(90)); x += .075
        elif typ == 'ksiazki' or (typ == 'segregatory'):
            q = R.uniform(.45, .8) * (w - .08); hb = min(hh - .05, .26); g.box(x, -d / 2 + .06, z, x + q, d / 2 - .05, z + hb * .9, 'B_Papier', 0); g.img('ksiazki', q, hb, T(x + q / 2, -d / 2 + .055, z + hb / 2), crop=(0, .18, min(1, q / .8), 1))
            if q < w - .30: roslina_mala(g, T(x + q + .13, 0, z), R.random())
        else:
            g.box(-w / 4 - .10, -.05, z, -w / 4 + .10, .02, z + .15, 'B_Czarny', .003); g.img('dyplom', .18, .13, T(-w / 4, -.0515, z + .075))
            g.lathe([(.045, 0), (.045, .015), (.012, .03), (.012, .09), (.05, .13), (.058, .19), (.05, .20)], 'B_Mosiadz', 18, T(w / 5, 0, z))
    g.M = o


def roslina_mala(g, M, s=.5):
    o = g.M; g.M = o @ M; R = random.Random(int(s * 1e6)); g.lathe([(.045, 0), (.058, .085), (.052, .085), (.05, .07), (.001, .07)], 'B_Doniczka', 16, caps=False)
    for k in range(16): a = R.uniform(0, 6.28); lisc(g, (0, 0, .07), a, R.uniform(.09, .16), R.uniform(.018, .026), R.uniform(.5, 1.2), R.choice(('B_Lisc', 'B_LiscJasny')), 4)
    g.M = o


def lisc(g, p, az, dl, sz, wyg, m, n=6, start=1.25):
    """liść: wygięta, złamana wzdłuż nerwu wstęga od punktu p w kierunku az"""
    v, f = [], []; q = Vector(p); el = start; c, s = math.cos(az), math.sin(az)
    for i in range(n + 1):
        t = i / n; w = sz * math.sin(math.pi * min(1, .10 + t * .90)) ** .8 if i < n else 0.0008
        for k, u in ((-1, .22), (0, 0), (1, .22)): v.append((q.x - s * w * k, q.y + c * w * k, q.z + w * u))
        q = q + Vector((c * math.cos(el), s * math.cos(el), math.sin(el))) * (dl / n); el -= wyg / n * 1.6
    for i in range(n):
        for k in (0, 1): a = i * 3 + k; f.append((a, a + 1, a + 4, a + 3))
    g.add(v, f, m)


def roslina(g, M, typ='palma', h=1.5, seed=1, don='B_Doniczka'):
    o = g.M; g.M = o @ M; R = random.Random(seed)
    g.lathe([(.13, 0), (.17, .02), (.20, .33), (.205, .36), (.19, .36), (.185, .31), (.001, .31)], don, 28, caps=False); g.lathe([(.186, .315), (.001, .325)], 'B_Ziemia', 20, caps=False)
    if typ == 'palma':
        for t in range(3):
            x, y = R.uniform(-.05, .05), R.uniform(-.05, .05); hh = h * R.uniform(.55, .75); g.tube([(x, y, .3), (x * 2, y * 2, .3 + (hh - .3) * .5), (x * 3.2, y * 3.2, hh)], [.017, .014, .010], 'B_Orzech', 7)
            for k in range(13): lisc(g, (x * 3.2, y * 3.2, hh - .02 + R.uniform(-.05, .05)), k * 2.4 + t, R.uniform(.40, .62), R.uniform(.020, .030), R.uniform(.7, 1.25), R.choice(('B_Lisc', 'B_Lisc', 'B_LiscJasny')), 6)
    elif typ == 'sansewieria':
        for k in range(26): a = R.uniform(0, 6.28); r = R.uniform(0, .12); lisc(g, (math.cos(a) * r, math.sin(a) * r, .30), a, h * R.uniform(.45, .8), R.uniform(.022, .032), R.uniform(.02, .16), R.choice(('B_Lisc', 'B_LiscJasny')), 5, 1.45)
    else:   # monstera / fikus: szerokie liście na łodygach
        for k in range(24):
            a = k * 2.399; hh = .45 + (h - .55) * (k / 24) ** .8; r = .10 + .24 * (1 - k / 30) * R.uniform(.7, 1.1); p = (math.cos(a) * r, math.sin(a) * r, hh)
            g.tube([(math.cos(a) * .03, math.sin(a) * .03, .31), (p[0] * .45, p[1] * .45, .31 + (hh - .31) * .7), p], [.006, .005, .004], 'B_LiscJasny', 5, False); lisc(g, p, a, R.uniform(.20, .30), R.uniform(.075, .105), R.uniform(.9, 1.5), 'B_Lisc' if k % 3 else 'B_LiscJasny', 6, .55)
    g.M = o


def sofa(g, M, w=1.9, tk='B_TkaninaSzara', poduszki='B_TkaninaMusz', miejsca=None):
    o = g.M; g.M = o @ M; n = miejsca or max(1, round((w - .3) / .7)); d = .84
    g.miekki(-w / 2 + .03, -d / 2 + .05, .12, w / 2 - .03, d / 2 - .02, .29, .03, tk, 2); g.miekki(-w / 2 + .02, d / 2 - .17, .13, w / 2 - .02, d / 2, .74, .06, tk, 3)
    for q in (-1, 1):
        g.miekki(q * (w / 2 - .075) - .075, -d / 2 + .02, .13, q * (w / 2 - .075) + .075, d / 2 - .02, .58, .055, tk, 3)
        for y in (-d / 2 + .12, d / 2 - .10): g.lathe([(.011, 0), (.018, .13)], 'B_Orzech', 12, T(q * (w / 2 - .12), y, 0))
    s = (w - .30) / n
    for k in range(n):
        x = -w / 2 + .15 + k * s; g.miekki(x + .003, -d / 2, .27, x + s - .003, d / 2 - .15, .43, .05, tk, 3, brzuch=.012); g.miekki(-s / 2 + .008, -.075, 0, s / 2 - .008, .075, .40, .07, tk, 3, T(x + s / 2, d / 2 - .235, .42) @ RX(-9))
    if poduszki:
        for q in ((-1, 1) if w > 1.3 else (1,)): g.poduszka(.42, .40, .15, poduszki, T(q * (w / 2 - .37), .00, .615) @ RZ(q * -14) @ RX(-24) @ RY(q * 6))
    g.M = o


def stolik(g, M, r=.40, h=.42, blat='B_Fornir', nogi='B_Czarny', dodatki=True):
    o = g.M; g.M = o @ M; g.lathe([(r - .012, h - .026), (r, h - .014), (r, h - .006), (r - .006, h), (.001, h)], blat, 40)
    for k in range(3): a = 2.094 * k + .4; g.tube([(math.cos(a) * r * .45, math.sin(a) * r * .45, h - .025), (math.cos(a) * r * .82, math.sin(a) * r * .82, .004)], [.014, .009], nogi, 10)
    if dodatki: kubek(g, T(.14, -.08, h)); g.box(-.22, -.05, h, .0, .24, h + .008, 'B_Papier', .001, RZ(14)); g.img('plakat_swiatlowod', .21, .28, RZ(14) @ T(-.11, .095, h + .0085) @ RX(-90)); roslina_mala(g, T(.02, .20, h), .37)
    g.M = o


def obraz(g, M, reg, w, h, rama='B_Czarny', gr=.022):
    """obraz na ścianie: tył w y = 0, przód w -Y, środek w (0, 0, 0)"""
    o = g.M; g.M = o @ M; t = .018
    for a in ((-w / 2, -h / 2, w / 2, -h / 2 + t), (-w / 2, h / 2 - t, w / 2, h / 2), (-w / 2, -h / 2 + t, -w / 2 + t, h / 2 - t), (w / 2 - t, -h / 2 + t, w / 2, h / 2 - t)): g.box(a[0], -gr, a[1], a[2], 0, a[3], rama, .002)
    g.img(reg, w - 2 * t, h - 2 * t, T(0, -gr + .010, 0)); g.M = o


def zegar(g, M, r=.15):
    """zegar ścienny: tył w y = 0, przód -Y"""
    o = g.M; g.M = o @ M; g.lathe([(r, 0), (r + .012, .006), (r + .012, .030), (r, .034), (r - .004, .024)], 'B_Czarny', 36, RX(90), False); x, y, a, b = GRAF['zegar']; n = 36; k = r * .985; C = [(math.cos(6.28319 * i / n), math.sin(6.28319 * i / n)) for i in range(n)]
    g.add([(c * k, -.0245, s * k) for c, s in C], [tuple(range(n))], 'B_Grafika', [[(x + a * (.5 + .485 * c), 1 - y - b * (.5 - .485 * s)) for c, s in C]]); g.M = o


def tv(g, M, reg='tv', w=1.23, h=.70):
    o = g.M; g.M = o @ M; g.box(-w / 2, -.050, -h / 2, w / 2, -.022, h / 2, 'B_Czarny', .006); g.box(-.3, -.022, -.2, .3, 0, .2, 'B_CzarnyMat', .004); g.img(reg, w - .016, h - .018, T(0, -.0506, 0), 'B_Ekran'); g.M = o


def panel_led(g, x, y, z, w=.595, d=.595, ramka='B_Bialy'):
    g.box(x - w / 2, y - d / 2, z - .012, x + w / 2, y + d / 2, z + .002, ramka, .002); g.add([(x - w / 2 + .012, y - d / 2 + .012, z - .0125), (x - w / 2 + .012, y + d / 2 - .012, z - .0125), (x + w / 2 - .012, y + d / 2 - .012, z - .0125), (x + w / 2 - .012, y - d / 2 + .012, z - .0125)], [(0, 1, 2, 3)], 'B_LED')


def oczko(g, x, y, z, r=.045, m='B_LEDcieply', ob='B_Bialy'):
    g.lathe([(r + .012, 0), (r + .012, -.004), (r, -.008), (r - .008, -.002)], ob, 20, T(x, y, z), False); g.lathe([(.001, -.003), (r - .006, -.003)], m, 20, T(x, y, z), False)


def lampa_wisz(g, x, y, z_suf, z, r=.19, m='B_Czarny', wn='B_LEDcieply'):
    g.cyl(x, y, z_suf - .025, .05, .025, m, 18); g.tube([(x, y, z_suf - .02), (x, y, z + r * .85)], .003, 'B_Czarny', 6)
    g.lathe([(r, 0), (r * .985, .03), (r * .80, r * .5), (r * .35, r * .78), (.022, r * .82), (.022, r * .95), (.001, r * .97)], m, 32, T(x, y, z), False); g.lathe([(r * .97, .004), (r * .78, r * .47), (.02, r * .76)], 'B_Bialy', 32, T(x, y, z), False); g.lathe([(.001, r * .16), (.042, r * .22), (.05, r * .40), (.02, r * .62)], wn, 16, T(x, y, z), False)


def klima_wew(g, M):
    o = g.M; g.M = o @ M; g.box(-.42, -.20, 0, .42, 0, .285, 'B_Bialy', .035); g.box(-.38, -.207, .025, .38, -.10, .038, 'B_Szary', .002); g.box(.24, -.2015, .17, .32, -.2, .195, 'B_LEDziel', 0); g.M = o


def klima_zew(g, M):
    """jednostka zewnętrzna: przód -Y"""
    o = g.M; g.M = o @ M; g.box(-.40, -.30, .06, .40, 0, .62, 'B_Bialy', .015)
    for q in (-.3, .3): g.box(q - .025, -.30, 0, q + .025, .02, .06, 'B_Stal', .004)
    g.lathe([(.235, 0), (.245, .012), (.23, .02), (.22, .006)], 'B_SzaryCiemny', 36, T(-.10, -.30, .34) @ RX(90), False); g.lathe([(.001, .001), (.226, .001)], 'B_Czarny', 36, T(-.10, -.30, .34) @ RX(90), False)
    for k in range(1, 7): g.lathe([(k * .033, .010), (k * .033 + .003, .013), (k * .033 + .006, .010)], 'B_Szary', 32, T(-.10, -.30, .34) @ RX(90), False)
    for k in range(6): a = k * math.pi / 6; g.box(-.225, -.003, -.002, .225, .003, .002, 'B_Szary', 0, T(-.10, -.315, .34) @ RY(k * 30))
    for k in range(9): g.box(.20, -.303, .12 + k * .05, .37, -.299, .145 + k * .05, 'B_Szary', 0)
    g.M = o


def ekspres(g, M):
    o = g.M; g.M = o @ M; g.box(-.14, -.20, 0, .14, .20, .36, 'B_Czarny', .014); g.box(-.11, -.215, .03, .11, -.12, .045, 'B_Chrom', .003); g.box(-.115, -.21, .06, .115, -.199, .22, 'B_CzarnyMat', .004); g.box(-.035, -.235, .20, .035, -.19, .25, 'B_Chrom', .006); g.box(-.07, -.2025, .27, .07, -.20, .325, 'B_LEDnieb', 0); kubek(g, T(0, -.165, .045)); g.M = o


def drukarka(g, M):
    o = g.M; g.M = o @ M; g.box(-.24, -.22, 0, .24, .22, .30, 'B_Bialy', .018); g.box(-.24, -.22, .30, .24, .22, .37, 'B_SzaryCiemny', .015); g.box(-.18, -.26, .15, .18, -.2, .165, 'B_Papier', .001); g.box(-.20, -.2215, .05, .20, -.22, .10, 'B_SzaryCiemny', 0); g.box(.08, -.2225, .32, .20, -.2205, .355, 'B_LEDnieb', 0); g.M = o


def dystrybutor(g, M):
    o = g.M; g.M = o @ M; g.box(-.15, -.16, 0, .15, .16, .98, 'B_Bialy', .02); g.box(-.10, -.162, .62, .10, -.12, .80, 'B_CzarnyMat', .006); g.box(-.11, -.20, .60, .11, -.15, .62, 'B_Szary', .004)
    for q, m in ((-.04, 'B_Niebieski'), (.04, 'B_Czerwony')): g.box(q - .012, -.185, .74, q + .012, -.15, .78, m, .004)
    g.lathe([(.05, 0), (.06, .02), (.135, .07), (.135, .16), (.128, .17), (.135, .18), (.135, .36), (.12, .385), (.001, .388)], 'B_Szklo', 26, T(0, 0, .97), False); g.lathe([(.045, .01), (.128, .075), (.128, .27), (.001, .27)], 'B_Niebieski', 22, T(0, 0, .97), False); g.M = o


def kosz(g, x, y, z=F0): g.lathe([(.095, 0), (.125, .27), (.128, .28), (.12, .275), (.09, .01), (.001, .008)], 'B_SzaryCiemny', 22, T(x, y, z), False)


def wieszak(g, M):
    o = g.M; g.M = o @ M; g.lathe([(.17, 0), (.17, .015), (.03, .03), (.018, .05), (.016, 1.72), (.02, 1.74), (.001, 1.75)], 'B_Czarny', 18)
    for k in range(6): a = k * 1.047; c, s = math.cos(a), math.sin(a); z = 1.62 if k % 2 else 1.70; g.tube([(0, 0, z - .05), (c * .10, s * .10, z - .03), (c * .15, s * .15, z + .05)], .008, 'B_Czarny', 7)
    v = []; f = []; n = 14; pr = [(.05, 1.60), (.13, 1.52), (.16, 1.30), (.17, 1.0), (.18, .86)]   # kurtka
    for r, z in pr: v += [(.09 + r * .55 * math.cos(6.283 * i / n), r * 1.15 * math.sin(6.283 * i / n) * (1 + .06 * math.sin(i * 2.1 + z * 6)), z) for i in range(n)]
    for j in range(len(pr) - 1): f += [(j * n + (i + 1) % n, j * n + i, (j + 1) * n + i, (j + 1) * n + (i + 1) % n) for i in range(n)]
    g.add(v, f, 'B_TkaninaGranat'); g.M = o


def gasnica(g, M):
    o = g.M; g.M = o @ M; g.lathe([(.06, 0), (.07, .012), (.07, .40), (.05, .46), (.022, .48), (.022, .52)], 'B_Czerwony', 20); g.box(-.02, -.05, .51, .02, .04, .55, 'B_Czarny', .006); g.tube([(0, .03, .53), (.08, .03, .50), (.085, .0, .30), (.08, -.02, .14)], .009, 'B_Czarny', 7); g.box(-.05, -.0705, .16, .05, -.069, .30, 'B_Papier', 0); g.M = o


def donica_zew(g, x0, y0, x1, y1, h, seed=1, m='B_GrafitPanel', trawa=True):
    g.plate([(x0, y0, x1, y1)], [(x0 + .035, y0 + .035, x1 - .035, y1 - .035)], h, m, m, m); g.box(x0 + .03, y0 + .03, .02, x1 - .03, y1 - .03, h - .05, 'B_Ziemia', 0); R = random.Random(seed)
    n = int((x1 - x0) * (y1 - y0) * 260)
    for k in range(n):
        x, y = R.uniform(x0 + .06, x1 - .06), R.uniform(y0 + .06, y1 - .06); lisc(g, (x, y, h - .06), R.uniform(0, 6.28), R.uniform(.28, .62) if trawa else R.uniform(.12, .2), R.uniform(.006, .010) if trawa else .03, R.uniform(.5, 1.5), R.choice(('B_LiscJasny', 'B_Lisc')), 4, 1.4)


def okno(g, M, w, h, kol=1, m='B_Grafit', par=True, klamka=True, gl=.07, rzad=()):
    """okno w otworze: lewy dolny róg w (0, 0, 0), szerokość wzdłuż +X, na zewnątrz -Y; środek grubości w y = 0"""
    o = g.M; g.M = o @ M; r = .055
    g.box(0, -gl / 2, 0, w, gl / 2, r, m, .004); g.box(0, -gl / 2, h - r, w, gl / 2, h, m, .004); s = w / kol
    for k in range(kol + 1): x = min(max(k * s, r / 2), w - r / 2); g.box(x - r / 2, -gl / 2, r, x + r / 2, gl / 2, h - r, m, .004)
    for z in rzad: g.box(r / 2, -gl / 2 + .004, z - r / 2, w - r / 2, gl / 2 - .004, z + r / 2, m, .004)
    g.add([(0.02, 0, 0.02), (w - .02, 0, .02), (w - .02, 0, h - .02), (.02, 0, h - .02)], [(0, 1, 2, 3)], 'B_Szklo')
    if klamka: x = w - r * .5; g.box(x - .012, gl / 2, h * .45, x + .012, gl / 2 + .035, h * .45 + .03, 'B_Alu', .004); g.box(x - .012, gl / 2 + .025, h * .45 - .10, x + .012, gl / 2 + .037, h * .45 + .02, 'B_Alu', .004)
    if par: g.box(-.03, gl / 2, -.03, w + .03, gl / 2 + .17, 0.0, 'B_Bialy', .006); g.box(-.03, -gl / 2 - .20, -.025, w + .03, -gl / 2 + .01, 0.0, m, .003)
    g.M = o


def zaluzja(g, M, w, h, n=None, m='B_Alu'):
    o = g.M; g.M = o @ M; n = n or int(h / .045); g.box(0, -.02, h - .03, w, .02, h, m, .003)
    for k in range(n): g.box(.01, -.020, -.0006, w - .01, .020, .0006, m, 0, T(0, 0, h - .05 - k * .045) @ RX(38))
    g.M = o


def listwa(g, pts, z=F0, h=.07, m='B_Bialy'):
    """listwa przypodłogowa wzdłuż łamanej (wnętrze po lewej)"""
    for p, q in zip(pts, pts[1:]):
        d = Vector((q[0] - p[0], q[1] - p[1], 0)); L = d.length; a = math.degrees(math.atan2(d.y, d.x)); g.box(0, 0, 0, L, .014, h, m, .003, T(p[0], p[1], z) @ RZ(a))


def gniazdko(g, M, n=2):
    o = g.M; g.M = o @ M
    for k in range(n): g.box(k * .072 - .04, -.010, -.04, k * .072 + .04, 0, .04, 'B_Bialy', .004); g.lathe([(.021, 0), (.021, -.006), (.001, -.006)], 'B_Papier', 18, T(k * .072, -.0102, 0) @ RX(90), False)
    g.M = o


def lamele(g, x0, x1, z0, z1, y, krok=.055, sz=.032, gl=.035, m='B_Lamela', tlo='B_Czarny'):
    """okładzina z pionowych lameli na ścianie, przód -Y (tył w y)"""
    g.box(x0, y - .006, z0, x1, y, z1, tlo, 0); n = int((x1 - x0) / krok); s = (x1 - x0) / n
    for k in range(n): g.box(x0 + (k + .5) * s - sz / 2, y - .006 - gl, z0, x0 + (k + .5) * s + sz / 2, y - .006, z1, m, .002)


def scena():
    """osobna scena – cudza zawartość pliku zostaje nietknięta"""
    s = bpy.data.scenes.get(SCN) or bpy.data.scenes.new(SCN)
    if bpy.context.window: bpy.context.window.scene = s
    return s


def kolekcja(name, rodzic=None, czysc=True):
    c = bpy.data.collections.get(name)
    if c and czysc:
        for o in list(c.objects):
            me = o.data; bpy.data.objects.remove(o)
            if me and hasattr(me, 'users') and me.users == 0 and isinstance(me, bpy.types.Mesh): bpy.data.meshes.remove(me)
    if not c: c = bpy.data.collections.new(name)
    p = rodzic or scena().collection
    if c.name not in p.children: p.children.link(c)
    return c
