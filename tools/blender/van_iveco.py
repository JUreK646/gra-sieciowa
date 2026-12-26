# Iveco Daily III (2000–2006), furgon 35S12, rozstaw osi 3300 mm, średni dach.
# Wykonywany przez generate_map01.py (exec) albo przez podgląd w Blenderze (tools/blender/van_preview.py).
# Wymaga w przestrzeni nazw: B, M, PROTOS, DL, C_PROTO, bpy, bmesh, np, math.
#
# Układ: początek na ziemi w połowie rozstawu osi, przód = -Y, lewa burta (kierowca) = +X, góra = +Z.
# Części do animacji: drzwi kierowcy/pasażera (zawias z przodu), drzwi przesuwne (prawa burta), tylne
# drzwi dwuskrzydłowe, koła, kierownica. Karoseria: siatka kontrolna z przekrojów + Catmull-Clark.

VW, VL = 1.0, 2.75
V_ROOF = 2.54
AXLE_F, AXLE_R, WHEEL_R = -1.65, 1.65, 0.345
DOOR_Y0, DOOR_Y1 = -1.95, -1.05
SLIDE_Y0, SLIDE_Y1 = -0.95, 0.40

M('Lakier_Bialy', (0.94, 0.94, 0.93), rough=0.16)
M('Lakier_Niebieski', (0.07, 0.22, 0.56), rough=0.15)
M('Szyba_Auto', (0.12, 0.15, 0.17), rough=0.05)
M('Plastik_Czarny', (0.055, 0.055, 0.06), rough=0.62)
M('Plastik_Szary', (0.16, 0.165, 0.17), rough=0.7)
M('Guma', (0.03, 0.03, 0.032), rough=0.85)
M('Listwa', (0.30, 0.31, 0.32), rough=0.55)
M('Reflektor', (0.82, 0.85, 0.88), rough=0.04)
M('Chrom', (0.86, 0.87, 0.88), rough=0.08)
M('Kierunkowskaz', (0.95, 0.52, 0.08), rough=0.15)
M('Lampa_Tyl', (0.62, 0.04, 0.03), rough=0.15)
M('Opona', (0.045, 0.045, 0.047), rough=0.88)
M('Felga', (0.32, 0.33, 0.34), rough=0.45)
M('Tapicerka', (0.2, 0.21, 0.23), rough=0.92)
M('Deska', (0.11, 0.11, 0.12), rough=0.72)
M('Sklejka', (0.6, 0.48, 0.32), rough=0.82)
VAN_MATS = ['Lakier_Bialy', 'Lakier_Niebieski', 'Szyba_Auto', 'Plastik_Czarny', 'Plastik_Szary', 'Guma', 'Listwa', 'Reflektor', 'Chrom',
            'Kierunkowskaz', 'Lampa_Tyl', 'Opona', 'Felga', 'Tapicerka', 'Deska', 'Sklejka', 'Metal_Pipe', 'Faceplate', 'Karton',
            'Fence_Wood', 'Bialy_Plastik']


def poly(b, pts, m):
    f = b.bm.faces.new([b.bm.verts.new(tuple(p)) for p in pts])
    f.material_index = b.mi[m]
    return f


def label(b, name, pts):
    """naklejka z atlasu: pts = 4 rogi (lewy-dół, prawy-dół, prawy-góra, lewy-góra) patrząc na nią"""
    u0, v0, u1, v1 = DL['label_uv'](name)
    b.quad_uv(pts, [(u0, 1 - v1), (u1, 1 - v1), (u1, 1 - v0), (u0, 1 - v0)], 'Faceplate')


def prism(b, outline, y0, y1, m, cap_m=None):
    """graniastosłup: wielokąt (x, z) wyciągnięty wzdłuż Y od y0 do y1 (przód = y0)"""
    n = len(outline)
    front = [b.bm.verts.new((x, y0, z)) for x, z in outline]
    back = [b.bm.verts.new((x, y1, z)) for x, z in outline]
    f = b.bm.faces.new(front)
    f.material_index = b.mi[cap_m or m]
    f = b.bm.faces.new(list(reversed(back)))
    f.material_index = b.mi[m]
    for i in range(n):
        j = (i + 1) % n
        f = b.bm.faces.new([front[i], front[j], back[j], back[i]])
        f.material_index = b.mi[m]


# ------------------------------------------------------------------ siatka kontrolna karoserii
VAN_Z = [0.42, 0.75, 1.27, 2.06, 2.29]
# (y, wysokość dachu/maski T, pół-szerokość)
VAN_ST = [(-2.56, 1.02, 0.86), (-2.54, 1.07, 0.93), (-2.49, 1.11, 0.975), (-2.33, 1.16, 0.997), (-2.15, 1.20, 1.0),
          (-2.06, 1.23, 1.0), (DOOR_Y0, 1.34, 1.0), (-1.66, 1.77, 1.0), (-1.40, 2.15, 1.0), (-1.26, 2.40, 1.0),
          (-1.16, 2.50, 1.0), (DOOR_Y1, 2.535, 1.0), (SLIDE_Y0, 2.54, 1.0), (SLIDE_Y1, 2.54, 1.0), (1.20, 2.54, 1.0),
          (2.10, 2.54, 1.0), (2.62, 2.535, 1.0), (2.72, 2.52, 0.995), (2.765, 2.50, 0.985)]


def van_loop(y, T, hw):
    if T >= 1.30:
        # linia pasa (próg 0.75, okna 1.27) pozioma; skośny tylko przedni brzeg szyby (słupek A)
        k2 = max(0.0, min(1.0, (T - 0.06 - VAN_Z[2]) / (VAN_Z[-1] - VAN_Z[2])))
        zs = VAN_Z[:3] + [VAN_Z[2] + (z - VAN_Z[2]) * k2 for z in VAN_Z[3:]]
    else:
        k = min(1.0, (T - 0.47) / (VAN_Z[-1] - 0.42))
        zs = [0.42 + (z - 0.42) * k for z in VAN_Z]
    # lekkie „zawinięcie” burt ku górze (tumblehome)
    xs = [hw - 0.03 * max(0.0, (z - 1.27) / 1.2) for z in zs]
    sh1 = (hw - 0.045, min(T - 0.05, max(zs[-1] + 0.015, T - 0.05)))
    sh2 = (hw - 0.17, T - 0.006)
    right = [(-x, y, z) for x, z in zip(xs, zs)] + [(-sh1[0], y, sh1[1]), (-sh2[0], y, sh2[1])]
    left = [(sh2[0], y, sh2[1]), (sh1[0], y, sh1[1])] + [(x, y, z) for x, z in reversed(list(zip(xs, zs)))]
    return right + [(0.0, y, T + 0.012)] + left   # 15 punktów, 14 segmentów


def band(sgm):
    """indeks pasa wysokości 0..3 dla segmentów burty (prawa 0..3, lewa 10..13)"""
    if sgm <= 3:
        return sgm, 'r'
    if sgm >= 10:
        return 13 - sgm, 'l'
    return -1, ''


def van_piece(kind):
    loops = [van_loop(*s) for s in VAN_ST]
    out = []
    for i in range(len(VAN_ST) - 1):
        y0, y1 = VAN_ST[i][0], VAN_ST[i + 1][0]
        ym = (y0 + y1) / 2
        for sgm in range(14):
            q = [loops[i][sgm], loops[i + 1][sgm], loops[i + 1][sgm + 1], loops[i][sgm + 1]]
            zi, side = band(sgm)
            in_door = DOOR_Y0 - 1e-3 < ym < DOOR_Y1 + 1e-3 and zi in (1, 2)
            in_slide = SLIDE_Y0 - 1e-3 < ym < SLIDE_Y1 + 1e-3 and side == 'r' and zi in (1, 2)
            in_arch = zi == 0 and ((-2.06 < ym < -1.25) or (1.20 < ym < 2.10))
            glass = sgm in (5, 6, 7, 8) and -2.07 < ym < -1.39
            if kind == 'all':   # cała karoseria z drzwiami (drzwi wycinane po wygładzeniu – idealnie równo)
                if in_arch:
                    continue
                door_glass = (in_door and side) and zi == 2
                out.append((q, 'glass' if (glass or door_glass) else 'paint'))
            elif kind == 'body':
                if in_arch or (in_door and side) or in_slide:
                    continue
                out.append((q, 'glass' if glass else 'paint'))
            elif kind == 'door_l' and in_door and side == 'l':
                out.append((q, 'glass' if zi == 2 else 'paint'))
            elif kind == 'door_r' and in_door and side == 'r':
                out.append((q, 'glass' if zi == 2 else 'paint'))
            elif kind == 'slide' and in_slide:
                out.append((q, 'paint'))
    if kind in ('body', 'all'):
        out.append((list(reversed(loops[0])), 'paint'))
    return out


SHELLS = {}


def full_shell(paint):
    """wygładzona karoseria razem z drzwiami (jedna powierzchnia)"""
    if paint not in SHELLS:
        b = B('van_shell_' + paint, VAN_MATS)
        for q, m in van_piece('all'):
            poly(b, q, 'Szyba_Auto' if m == 'glass' else paint)
        subsurf_bm(b, 2, np.array((0.0, -0.3, 1.3)))
        b.bm.verts.index_update()
        SHELLS[paint] = b
    return SHELLS[paint]


def in_door_l(c):
    return c.x > 0.8 and DOOR_Y0 < c.y < DOOR_Y1 and 0.75 < c.z < 2.06


def in_door_r(c):
    return c.x < -0.8 and DOOR_Y0 < c.y < DOOR_Y1 and 0.75 < c.z < 2.06


def in_slide(c):
    return c.x < -0.8 and SLIDE_Y0 < c.y < SLIDE_Y1 and 0.75 < c.z < 2.06


def extract(src, name, pred, origin=(0.0, 0.0, 0.0)):
    """kopia ścian spełniających warunek (wspólne wierzchołki – gładkie cieniowanie), przesunięta do zawiasu"""
    b = B(name, VAN_MATS)
    o = np.array(origin)
    vmap = {}
    for f in src.bm.faces:
        if not pred(f.calc_center_median()):
            continue
        vs = []
        for v in f.verts:
            if v.index not in vmap:
                vmap[v.index] = b.bm.verts.new(tuple(np.array(v.co) - o))
            vs.append(vmap[v.index])
        nf = b.bm.faces.new(vs)
        nf.material_index = f.material_index
        nf.smooth = True
    return b


def band0_top(y):
    """górna krawędź pasa progowego (z) – liniowo między przekrojami, jak krawędź siatki kontrolnej"""
    def top(T):
        if T >= 1.30:
            return VAN_Z[1]
        k = min(1.0, (T - 0.47) / (VAN_Z[-1] - 0.42))
        return 0.42 + (VAN_Z[1] - 0.42) * k
    for (y0, t0, _), (y1, t1, _) in zip(VAN_ST[:-1], VAN_ST[1:]):
        if y0 <= y <= y1:
            f = (y - y0) / max(y1 - y0, 1e-6)
            return top(t0) + (top(t1) - top(t0)) * f
    return VAN_Z[1]


def subsurf_bm(b, levels=2, ref=None):
    bmesh.ops.remove_doubles(b.bm, verts=b.bm.verts, dist=1e-4)
    if ref is not None:   # normalne na zewnątrz auta (względem jego środka)
        b.bm.normal_update()
        s = sum(float(np.dot(np.array(f.normal), np.array(f.calc_center_median()) - ref)) * f.calc_area() for f in b.bm.faces)
        if s < 0:
            bmesh.ops.reverse_faces(b.bm, faces=list(b.bm.faces))
    # ostre krawędzie brzegowe: otwory zachowują obrys (bez „soczewek”)
    cl = b.bm.edges.layers.float.get('crease_edge') or b.bm.edges.layers.float.new('crease_edge')
    for e in b.bm.edges:
        if e.is_boundary:
            e[cl] = 1.0
    me_ = bpy.data.meshes.new(b.name + '_cage')
    b.bm.to_mesh(me_)
    b.bm.free()
    ob_ = bpy.data.objects.new(b.name + '_cage', me_)
    C_PROTO.objects.link(ob_)
    md = ob_.modifiers.new('ss', 'SUBSURF')
    md.levels = levels
    md.render_levels = levels
    md.boundary_smooth = 'PRESERVE_CORNERS'
    md.use_creases = True
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    me2 = bpy.data.meshes.new_from_object(ob_.evaluated_get(dg))
    bm2 = bmesh.new()
    bm2.from_mesh(me2)
    bpy.data.objects.remove(ob_)
    bpy.data.meshes.remove(me_)
    bpy.data.meshes.remove(me2)
    for f in bm2.faces:
        f.smooth = True
    b.bm = bm2
    b.uv = bm2.loops.layers.uv.verify()


def prism_z(b, outline, z0, z1, m):
    """bryła z wielokąta w rzucie z góry (x, y) wyciągniętego w pionie"""
    n = len(outline)
    bot = [b.bm.verts.new((x, y, z0)) for x, y in outline]
    top = [b.bm.verts.new((x, y, z1)) for x, y in outline]
    f = b.bm.faces.new(top)
    f.material_index = b.mi[m]
    f = b.bm.faces.new(list(reversed(bot)))
    f.material_index = b.mi[m]
    for i in range(n):
        j = (i + 1) % n
        f = b.bm.faces.new([bot[i], bot[j], top[j], top[i]])
        f.material_index = b.mi[m]


def side_strip(b, x, y0, y1, z0, z1, m, out=0.012):
    """listwa / przetłoczenie na burcie: x = płaszczyzna burty (znak = strona)"""
    s = 1 if x > 0 else -1
    b.box(min(x, x + s * out), y0, z0, max(x, x + s * out), y1, z1, m)


def build_van_body(paint, suffix, sticker, plate):
    src = full_shell(paint)
    b = extract(src, 'van_body_' + suffix, lambda c: not (in_door_l(c) or in_door_r(c) or in_slide(c)))
    # burty wokół łuków kół: panel od progu do linii pasa, z wyciętym półkolem nad oponą
    r_arch = WHEEL_R + 0.065
    for yc, y0, y1 in ((AXLE_F, -2.06, -1.26), (AXLE_R, 1.20, 2.10)):
        for sx in (-1, 1):
            n = 40
            for k in range(n):
                ya, yb = y0 + (y1 - y0) * k / n, y0 + (y1 - y0) * (k + 1) / n
                def circ(y):
                    d = abs(y - yc)
                    return 0.40 + math.sqrt(r_arch * r_arch - d * d) if d < r_arch else 0.42
                za, zb = max(0.42, circ(ya)), max(0.42, circ(yb))
                ta, tb = band0_top(ya), band0_top(yb)
                if ta - za < 0.004 and tb - zb < 0.004:
                    continue
                za, zb = min(za, ta), min(zb, tb)
                x = sx * 1.0
                q = [(x, ya, za), (x, yb, zb), (x, yb, tb), (x, ya, ta)]
                poly(b, q if sx > 0 else list(reversed(q)), paint)
    # tył: rama otworu drzwi (od obrysu karoserii do prostokąta drzwi) i próg
    outer = van_loop(*VAN_ST[-1])
    yb_ = VAN_ST[-1][0]
    def to_rect(p):
        cx, cz = 0.0, 1.5
        dx, dz = p[0] - cx, p[2] - cz
        t = min(0.97 / abs(dx) if abs(dx) > 1e-6 else 1e9, ((2.40 - cz) / dz if dz > 0 else (0.60 - cz) / dz) if abs(dz) > 1e-6 else 1e9)
        return (cx + dx * t, yb_, cz + dz * t)
    inner = [to_rect(p) for p in outer]
    for i in range(len(outer) - 1):
        poly(b, [outer[i], outer[i + 1], inner[i + 1], inner[i]], paint)
    poly(b, [outer[-1], outer[0], inner[0], inner[-1]], paint)
    # podłoga pod całym autem (z wnękami kół)
    for y0, y1, hw in ((-2.50, -2.06, 0.95), (-2.06, -1.26, 0.74), (-1.26, 1.20, 0.985), (1.20, 2.10, 0.74), (2.10, 2.765, 0.985)):
        b.box(-hw, y0, 0.412, hw, y1, 0.42, 'Guma', skip_bottom=False)
    # ---- przód
    # atrapa (wnęka + tekstura z żebrami i napisem IVECO)
    b.box(-0.47, -2.585, 0.80, 0.47, -2.545, 1.0, 'Plastik_Czarny')
    label(b, 'iveco', [(-0.45, -2.587, 0.82), (0.45, -2.587, 0.82), (0.45, -2.587, 0.98), (-0.45, -2.587, 0.98)])
    for sx in (-1, 1):
        # reflektor: trapez zwężający się ku środkowi, klosz + chromowane odbłyśniki
        o = [(sx * 0.49, 0.80), (sx * 0.90, 0.83), (sx * 0.955, 0.99), (sx * 0.50, 1.02)]
        if sx < 0:
            o = list(reversed(o))
        prism(b, o, -2.585, -2.510, 'Plastik_Czarny', 'Reflektor')
        b.limb((sx * 0.62, -2.584, 0.915), (sx * 0.62, -2.590, 0.915), 0.07, 0.065, 18, 'Chrom', 1.0, caps=True)
        b.limb((sx * 0.62, -2.591, 0.915), (sx * 0.62, -2.594, 0.915), 0.035, 0.03, 14, 'Reflektor', 1.0, caps=True)
        b.limb((sx * 0.78, -2.584, 0.91), (sx * 0.78, -2.590, 0.91), 0.055, 0.05, 18, 'Chrom', 1.0, caps=True)
        b.box(sx * 0.875 - 0.04, -2.590, 0.84, sx * 0.875 + 0.04, -2.584, 0.98, 'Kierunkowskaz')
        # migacz boczny na błotniku
        b.box(min(sx * 1.0, sx * 1.008), -2.060, 0.95, max(sx * 1.0, sx * 1.008), -2.27, 0.99, 'Kierunkowskaz')
    # zderzak: duży, czarny, z wlotem, halogenami i tablicą
    # zderzak w rzucie z góry: zawinięty na narożnikach aż do nadkoli
    outer = [(-1.025, -2.110), (-1.03, -2.410), (-0.98, -2.590), (-0.85, -2.675), (0.85, -2.675), (0.98, -2.590), (1.03, -2.410), (1.025, -2.110)]
    inner = [(0.97, -2.110), (0.97, -2.390), (0.92, -2.510), (0.80, -2.560), (-0.80, -2.560), (-0.92, -2.510), (-0.97, -2.390), (-0.97, -2.110)]
    prism_z(b, outer + inner, 0.30, 0.68, 'Plastik_Czarny')
    b.box(-0.95, -2.680, 0.62, 0.95, -2.570, 0.70, 'Plastik_Czarny')
    b.box(-0.55, -2.700, 0.34, 0.55, -2.685, 0.46, 'Guma')                                                # wlot powietrza
    for i in range(3):
        b.box(-0.53, -2.705, 0.36 + i * 0.035, 0.53, -2.700, 0.37 + i * 0.035, 'Plastik_Szary')
    for sx in (-1, 1):
        b.limb((sx * 0.78, -2.695, 0.42), (sx * 0.78, -2.705, 0.42), 0.05, 0.045, 14, 'Reflektor', 1.0, caps=True)
    b.box(-0.26, -2.710, 0.52, 0.26, -2.695, 0.64, 'Plastik_Czarny')
    label(b, plate, [(-0.25, -2.712, 0.53), (0.25, -2.712, 0.53), (0.25, -2.712, 0.63), (-0.25, -2.712, 0.63)])
    # wycieraczki i dysze
    def on_glass(x, y):   # punkt na szybie czołowej (+2 cm nad nią)
        t = (y + 2.06) / 0.66
        return (x, y - 0.015, 1.24 + t * 0.91 + 0.012)
    # wycieraczki w pozycji spoczynkowej: leżą wzdłuż dolnej krawędzi szyby, nie zasłaniają widoku
    for sx in (-0.78, -0.08):
        b.limb(on_glass(sx, -2.035), on_glass(sx + 0.62, -2.0), 0.008, 0.008, 4, 'Plastik_Czarny', 1.0)
        b.limb(on_glass(sx + 0.04, -2.02), on_glass(sx + 0.60, -1.99), 0.005, 0.005, 4, 'Guma', 1.0)
        b.limb((sx, -2.06, 1.24), (sx, -2.03, 1.27), 0.022, 0.016, 8, 'Plastik_Czarny', 1.0, caps=True)
    # kratka podszybia
    b.box(-0.92, -2.08, 1.235, 0.92, -1.98, 1.265, 'Plastik_Czarny')
    # uszczelki szyby czołowej (czarne obramowanie)
    for sx in (-1, 1):
        b.limb((sx * 0.93, -2.06, 1.255), (sx * 0.93, -1.41, 2.13), 0.016, 0.016, 5, 'Guma', 1.0)
    b.limb((-0.93, -1.41, 2.135), (0.93, -1.41, 2.135), 0.016, 0.016, 5, 'Guma', 1.0)
    # lusterka „ciężarowe” na dwóch ramionach
    for sx in (-1, 1):
        b.box(min(sx * 0.99, sx * 1.04), -1.97, 1.30, max(sx * 0.99, sx * 1.04), -1.88, 1.42, 'Plastik_Czarny')   # stopka
        for zz in (1.36, 1.86):
            b.limb((sx * 1.02, -1.93, zz), (sx * 1.17, -1.95, zz), 0.016, 0.016, 8, 'Plastik_Czarny', 1.0)
        b.box(min(sx * 1.13, sx * 1.25), -1.99, 1.32, max(sx * 1.13, sx * 1.25), -1.92, 1.90, 'Plastik_Czarny')
        b.box(min(sx * 1.14, sx * 1.24), -1.995, 1.36, max(sx * 1.14, sx * 1.24), -1.99, 1.70, 'Chrom')
        b.box(min(sx * 1.14, sx * 1.24), -1.995, 1.72, max(sx * 1.14, sx * 1.24), -1.99, 1.86, 'Chrom')
    # ---- burty: przetłoczenie linii okien, listwy ochronne, szczeliny drzwi, naklejki
    for x in (VW, -VW):
        side_strip(b, x, -2.06, VL - 0.02, 1.255, 1.285, 'Listwa' if False else ('Lakier_Bialy' if 'Bialy' in paint else paint), 0.006)
    for x in (VW + 0.004, -VW - 0.004):
        for y0, y1 in ((-2.51, -2.08), (-1.22, -1.08), (2.12, 2.74)):
            side_strip(b, x, y0, y1, 0.50, 0.63, 'Plastik_Szary', 0.010)
    side_strip(b, VW + 0.004, -1.05, 1.18, 0.50, 0.63, 'Plastik_Szary', 0.010)
    side_strip(b, -VW - 0.004, SLIDE_Y1 + 0.02, 1.18, 0.50, 0.63, 'Plastik_Szary', 0.010)
    side_strip(b, -VW - 0.004, -1.05, SLIDE_Y0 - 0.02, 0.50, 0.63, 'Plastik_Szary', 0.010)
    # szczeliny wokół otworów drzwi (ciemne linie)
    for x in (VW + 0.001, -VW - 0.001):
        for yy in (DOOR_Y0, DOOR_Y1):
            side_strip(b, x, yy - 0.006, yy + 0.006, 0.74, 2.07, 'Guma', 0.002)
        side_strip(b, x, DOOR_Y0, DOOR_Y1, 2.065, 2.075, 'Guma', 0.002)
    for yy in (SLIDE_Y0, SLIDE_Y1):
        side_strip(b, -VW - 0.001, yy - 0.006, yy + 0.006, 0.74, 2.1, 'Guma', 0.002)
    b.box(-VW - 0.014, SLIDE_Y0 - 0.03, 2.10, -VW, SLIDE_Y1 + 1.15, 2.13, 'Plastik_Czarny')         # szyna drzwi przesuwnych
    b.box(VW - 0.01, 1.62, 1.08, VW + 0.006, 1.80, 1.20, 'Plastik_Czarny')                           # wlew paliwa
    for x, s_ in ((VW + 0.006, 1), (-VW - 0.006, -1)):                                                # naklejki firmowe
        y0, y1 = 0.62, 2.22
        if s_ > 0:
            label(b, sticker, [(x, y0, 1.45), (x, y1, 1.45), (x, y1, 1.9), (x, y0, 1.9)])
        else:
            label(b, sticker, [(x, y1, 1.45), (x, y0, 1.45), (x, y0, 1.9), (x, y1, 1.9)])
    # nadkola: czarne plastikowe poszerzenia + wewnętrzne osłony
    for yc in (AXLE_F, AXLE_R):
        for x in (VW + 0.012, -VW - 0.012):
            # poszerzenie nadkola: płaski łuk z grubością (nie „rurka”)
            s_ = 1 if x > 0 else -1
            r0, r1 = WHEEL_R + 0.065, WHEEL_R + 0.125
            for i in range(24):
                a0, a1 = math.pi * i / 24, math.pi * (i + 1) / 24
                q = [(x, yc - math.cos(a0) * r0, 0.40 + math.sin(a0) * r0), (x, yc - math.cos(a1) * r0, 0.40 + math.sin(a1) * r0),
                     (x, yc - math.cos(a1) * r1, 0.40 + math.sin(a1) * r1), (x, yc - math.cos(a0) * r1, 0.40 + math.sin(a0) * r1)]
                qo = [(p[0] + s_ * 0.025, p[1], p[2]) for p in q]
                poly(b, qo if s_ > 0 else list(reversed(qo)), 'Plastik_Czarny')
                poly(b, [qo[0], qo[1], q[1], q[0]], 'Plastik_Czarny')
                poly(b, [q[3], q[2], qo[2], qo[3]], 'Plastik_Czarny')
            # nadkole wewnętrzne: łuk nad oponą (nie dotyka koła)
            r_in = WHEEL_R + 0.07
            for i in range(12):
                a0, a1 = math.pi * i / 12, math.pi * (i + 1) / 12
                p0y, p0z = yc - math.cos(a0) * r_in, 0.40 + math.sin(a0) * r_in
                p1y, p1z = yc - math.cos(a1) * r_in, 0.40 + math.sin(a1) * r_in
                xo, xi = x * 0.985, x * 0.74
                poly(b, [(xo, p0y, p0z), (xo, p1y, p1z), (xi, p1y, p1z), (xi, p0y, p0z)], 'Guma')
    # ---- tył: lampy pionowe w słupkach, trzecie światło stop, zderzak ze stopniem, tablica
    for sx in (-1, 1):
        b.box(min(sx * 0.905, sx * 0.995), 2.73, 0.56, max(sx * 0.905, sx * 0.995), 2.785, 1.16, 'Plastik_Czarny')
        b.box(min(sx * 0.915, sx * 0.985), 2.785, 0.84, max(sx * 0.915, sx * 0.985), 2.79, 1.14, 'Lampa_Tyl')
        b.box(min(sx * 0.915, sx * 0.985), 2.785, 0.72, max(sx * 0.915, sx * 0.985), 2.79, 0.83, 'Kierunkowskaz')
        b.box(min(sx * 0.915, sx * 0.985), 2.785, 0.58, max(sx * 0.915, sx * 0.985), 2.79, 0.71, 'Reflektor')
    b.box(-0.2, 2.74, 2.43, 0.2, 2.79, 2.49, 'Lampa_Tyl')
    b.box(-VW - 0.02, 2.62, 0.30, VW + 0.02, 2.92, 0.56, 'Plastik_Czarny')
    b.box(-0.5, 2.70, 0.48, 0.5, 2.99, 0.53, 'Plastik_Szary')                                            # stopień antypoślizgowy
    b.box(-0.27, 2.925, 0.36, 0.27, 2.93, 0.48, 'Plastik_Czarny')
    label(b, plate, [(0.25, 2.932, 0.37), (-0.25, 2.932, 0.37), (-0.25, 2.932, 0.47), (0.25, 2.932, 0.47)])
    # ---- podwozie: płyta, zbiornik, wał, resory, wydech, hak
    b.box(-0.70, -2.6, 0.30, 0.70, 2.55, 0.42, 'Guma')
    for yc in (AXLE_F, AXLE_R):   # wnęki kół w płycie (nic nie wchodzi w oponę)
        pass
    b.box(0.3, 0.1, 0.26, 0.70, 0.9, 0.42, 'Plastik_Czarny')                                             # zbiornik paliwa
    b.limb((0, AXLE_F + 0.3, 0.33), (0, AXLE_R - 0.1, 0.36), 0.04, 0.04, 8, 'Metal_Pipe', 1.0)
    b.limb((-0.76, AXLE_R, WHEEL_R), (0.76, AXLE_R, WHEEL_R), 0.05, 0.05, 10, 'Metal_Pipe', 1.0)        # most tylny
    b.limb((0, AXLE_R - 0.08, WHEEL_R), (0, AXLE_R + 0.12, WHEEL_R), 0.13, 0.13, 12, 'Metal_Pipe', 1.0, caps=True)
    for sx in (-0.62, 0.62):
        b.limb((sx, AXLE_R - 0.65, 0.45), (sx, AXLE_R + 0.65, 0.45), 0.03, 0.03, 6, 'Metal_Pipe', 1.0)  # resory
    b.limb((0.55, 1.8, 0.29), (0.55, 2.95, 0.29), 0.032, 0.032, 10, 'Metal_Pipe', 1.0, caps=True)
    b.limb((0.55, 2.95, 0.29), (0.55, 2.98, 0.29), 0.036, 0.036, 10, 'Guma', 1.0, caps=True)
    for yc in (AXLE_F + 0.5, AXLE_R + 0.5):   # chlapacze
        for x in (VW - 0.06, -VW + 0.06):
            b.box(x - 0.11, yc, 0.18, x + 0.11, yc + 0.012, 0.44, 'Guma')
    PROTOS['van_body_' + suffix] = b.finish_keep_smooth()


def build_van_doors(paint, suffix):
    src = full_shell(paint)
    for side, x, s_ in (('l', VW, 1), ('r', -VW, -1)):
        b = extract(src, 'van_door_%s_%s' % (side, suffix), in_door_l if side == 'l' else in_door_r, (x, DOOR_Y0, 0.0))
        dl = DOOR_Y1 - DOOR_Y0
        # (bez listwy pod drzwiami: drzwi kończą się na progu 0,75 m, niżej jest nadkole i koło)
        side_strip(b, 0.0, 0.03, dl - 0.02, 1.255, 1.285, paint, 0.006)
        b.box(min(0, s_ * 0.026), 0.6, 1.08, max(0, s_ * 0.026), 0.8, 1.13, 'Plastik_Czarny')               # klamka
        b.box(min(0, s_ * 0.02), 0.63, 1.095, max(0, s_ * 0.02), 0.66, 1.115, 'Chrom')                     # zamek
        # ramka okna (guma) i trójkątna szybka przy słupku
        b.limb((s_ * 0.01, 0.05, 1.27), (s_ * 0.01, dl - 0.03, 1.27), 0.012, 0.012, 4, 'Guma', 1.0)
        b.limb((s_ * 0.01, dl - 0.03, 1.27), (s_ * 0.01, dl - 0.03, 2.05), 0.012, 0.012, 4, 'Guma', 1.0)
        b.limb((s_ * 0.01, 0.27, 1.27), (s_ * 0.01, 0.27, 1.62), 0.012, 0.012, 4, 'Guma', 1.0)
        b.box(min(-s_ * 0.06, -s_ * 0.02), 0.03, 0.78, max(-s_ * 0.06, -s_ * 0.02), dl - 0.03, 1.24, 'Deska')     # boczek
        b.box(min(-s_ * 0.09, -s_ * 0.06), 0.4, 0.95, max(-s_ * 0.09, -s_ * 0.06), dl - 0.1, 1.0, 'Deska')        # podłokietnik
        PROTOS['van_door_%s_%s' % (side, suffix)] = b.finish_keep_smooth()
    b = extract(src, 'van_slide_' + suffix, in_slide, (-VW, SLIDE_Y0, 0.75))
    sl = SLIDE_Y1 - SLIDE_Y0
    side_strip(b, -0.004, 0.0, sl, 0.48 - 0.75, 0.66 - 0.75, 'Plastik_Szary', 0.016)
    side_strip(b, 0.0, 0.02, sl - 0.02, 1.255 - 0.75, 1.285 - 0.75, paint, 0.006)
    b.box(-0.026, 0.18, 0.33, 0.0, 0.36, 0.38, 'Plastik_Czarny')
    b.box(0.004, 0.06, 0.05, 0.016, sl - 0.06, 1.25, 'Deska')   # tapicerka drzwi (nie wystaje po otwarciu)
    b.box(-0.03, 0.0, 1.35, 0.0, 0.06, 1.39, 'Plastik_Czarny')                                            # wózek szyny
    PROTOS['van_slide_' + suffix] = b.finish_keep_smooth()
    for side, sx in (('rl', 1), ('rr', -1)):
        b = B('van_rear_%s_%s' % (side, suffix), VAN_MATS)
        w_ = 0.995   # skrzydła stykają się na środku
        x0, x1 = min(0, -sx * w_), max(0, -sx * w_)
        b.box(x0, -0.035, 0.58, x1, 0.0, 2.42, paint)
        # przetłoczenia, szyba w gumie
        for zz in (0.95, 1.38):
            b.box(min(-sx * 0.08, -sx * 0.83), 0.0, zz, max(-sx * 0.08, -sx * 0.83), 0.012, zz + 0.05, paint)
        b.box(min(-sx * 0.1, -sx * 0.82), 0.0, 1.72, max(-sx * 0.1, -sx * 0.82), 0.008, 2.31, 'Guma')
        b.box(min(-sx * 0.12, -sx * 0.80), 0.008, 1.74, max(-sx * 0.12, -sx * 0.80), 0.012, 2.29, 'Szyba_Auto')
        for zz in (0.75, 1.55, 2.2):   # zawiasy
            b.box(min(0, sx * 0.03), -0.02, zz, max(0, sx * 0.03), 0.035, zz + 0.12, 'Plastik_Czarny')
        b.box(min(-sx * 0.8, -sx * 0.88), 0.0, 1.18, max(-sx * 0.8, -sx * 0.88), 0.035, 1.3, 'Plastik_Czarny')   # klamka
        if sx < 0:   # prawe skrzydło leży na +X od zawiasu
            label(b, 'daily', [(0.62, 0.013, 1.5), (0.27, 0.013, 1.5), (0.27, 0.013, 1.58), (0.62, 0.013, 1.58)])
        b.box(x0, -0.05, 0.6, x1, -0.035, 2.4, 'Sklejka')
        PROTOS['van_rear_%s_%s' % (side, suffix)] = b.finish()


def build_wheel():
    b = B('van_wheel', VAN_MATS)
    # opona z zaokrąglonym barkiem (profil 215/65 R16)
    prof = [(-0.108, 0.205), (-0.112, 0.27), (-0.105, 0.325), (-0.08, 0.343), (0.08, 0.343), (0.105, 0.325), (0.112, 0.27), (0.108, 0.205)]
    for (x0, r0), (x1, r1) in zip(prof[:-1], prof[1:]):
        b.limb((x0, 0, 0), (x1 + 1e-4, 0, 0), r0, r1, 32, 'Opona', 1.0)
    for i in range(56):   # płytkie klocki bieżnika (3 rzędy, przesunięte)
        a = 2 * math.pi * i / 56
        for zz in (-0.055, 0.0, 0.055):
            off = 0.028 if (i + int(round(zz * 100))) % 2 else 0
            c = np.array([zz, math.cos(a + off) * 0.341, math.sin(a + off) * 0.341])
            t_ = np.array([0, -math.sin(a + off), math.cos(a + off)])
            b.limb(c - t_ * 0.012, c + t_ * 0.012, 0.0055, 0.0055, 6, 'Opona', 1.0, caps=True)
    # felga stalowa z otworami i kołpakiem
    for sd in (-1, 1):
        b.limb((sd * 0.09, 0, 0), (sd * 0.098, 0, 0), 0.205, 0.2, 24, 'Felga', 1.0, caps=True)
        b.limb((sd * 0.098, 0, 0), (sd * 0.075, 0, 0), 0.15, 0.12, 20, 'Felga', 1.0, caps=True)
        for k in range(6):
            a = k * math.pi / 3 + 0.5
            b.limb((sd * 0.099, math.cos(a) * 0.165, math.sin(a) * 0.165), (sd * 0.1, math.cos(a) * 0.165, math.sin(a) * 0.165), 0.018, 0.018, 8, 'Guma', 1.0, caps=True)
            b.limb((sd * 0.078, math.cos(a + 0.52) * 0.075, math.sin(a + 0.52) * 0.075), (sd * 0.088, math.cos(a + 0.52) * 0.075, math.sin(a + 0.52) * 0.075), 0.011, 0.009, 6, 'Chrom', 1.0, caps=True)
        b.limb((sd * 0.076, 0, 0), (sd * 0.1, 0, 0), 0.05, 0.035, 14, 'Plastik_Czarny', 1.0, caps=True)
    PROTOS['van_wheel'] = b.finish()


def build_steer():
    b = B('van_steer', VAN_MATS)
    for i in range(36):
        a0, a1 = 2 * math.pi * i / 36, 2 * math.pi * (i + 1) / 36
        b.limb((math.cos(a0) * 0.2, 0, math.sin(a0) * 0.2), (math.cos(a1) * 0.2, 0, math.sin(a1) * 0.2), 0.016, 0.016, 10, 'Deska', 1.0)
    for a in (math.pi * 0.5 + 0.0, math.pi * 1.2, math.pi * 1.8):
        b.limb((0, 0, 0), (math.cos(a) * 0.19, 0.01, math.sin(a) * 0.19), 0.014, 0.022, 6, 'Deska', 1.0)
    b.limb((0, 0.015, 0), (0, -0.07, 0), 0.075, 0.06, 16, 'Deska', 1.0, caps=True)
    b.limb((0, 0.016, 0), (0, 0.02, 0), 0.045, 0.045, 16, 'Chrom', 1.0, caps=True)
    PROTOS['van_steer'] = b.finish()


def build_interior():
    b = B('van_interior', VAN_MATS)
    # podłoga dzielona: przy kołach węższa (nadkola), nic nie przecina opon
    segs = [(-2.05, AXLE_F - 0.47, 0.97), (AXLE_F - 0.47, AXLE_F + 0.47, 0.72), (AXLE_F + 0.47, AXLE_R - 0.47, 0.97),
            (AXLE_R - 0.47, AXLE_R + 0.47, 0.72), (AXLE_R + 0.47, VL - 0.02, 0.97)]
    for y0, y1, hw in segs:
        b.box(-hw, y0, 0.42, hw, y1, 0.48, 'Guma')
        if y1 > -0.9:
            b.box(-hw + 0.02, max(y0, -0.9), 0.48, hw - 0.02, y1, 0.5, 'Sklejka')
    # obudowy kół w pace (łuki nad oponami)
    for sx in (-1, 1):
        r_in = WHEEL_R + 0.07
        for i in range(12):
            a0, a1 = math.pi * i / 12, math.pi * (i + 1) / 12
            p0y, p0z = AXLE_R - math.cos(a0) * r_in, 0.40 + math.sin(a0) * r_in
            p1y, p1z = AXLE_R - math.cos(a1) * r_in, 0.40 + math.sin(a1) * r_in
            poly(b, [(sx * 0.72, p0y, p0z), (sx * 0.72, p1y, p1z), (sx * 0.72, p1y, 0.42), (sx * 0.72, p0y, 0.42)], 'Plastik_Szary')
            poly(b, [(sx * 0.72, p0y, p0z), (sx * 0.72, p1y, p1z), (sx * 0.98, p1y, p1z), (sx * 0.98, p0y, p0z)], 'Plastik_Szary')
    # deska rozdzielcza: górny daszek zegarów, konsola, schowek
    b.box(-0.97, -2.06, 1.02, 0.97, -1.74, 1.30, 'Deska')
    # podłoga kabiny na wysokości progu (0,75 m), nadkola przednich kół wchodzą w nogi – nic nie wisi nad oponą
    b.box(-0.74, -2.06, 0.72, 0.74, -0.90, 0.75, 'Guma')
    for sx in (-1, 1):
        b.box(min(sx * 0.74, sx * 0.97), AXLE_F + WHEEL_R + 0.08, 0.72, max(sx * 0.74, sx * 0.97), -0.90, 0.75, 'Guma')
    b.box(-0.74, -2.06, 0.75, 0.74, -1.86, 1.02, 'Deska')
    b.box(-0.97, -2.06, 0.83, 0.97, -1.86, 1.02, 'Deska')
    b.box(0.28, -1.80, 1.30, 0.76, -1.66, 1.38, 'Deska')                                                   # daszek zegarów
    b.box(0.32, -1.75, 1.16, 0.72, -1.74, 1.29, 'Guma')                                                    # zegary
    for cx in (0.43, 0.61):
        b.limb((cx, -1.739, 1.225), (cx, -1.738, 1.225), 0.05, 0.05, 16, 'Plastik_Szary', 1.0, caps=True)
    b.box(-0.15, -1.86, 0.75, 0.15, -1.62, 1.05, 'Deska')                                                   # konsola
    b.box(-0.12, -1.63, 0.9, 0.12, -1.62, 1.0, 'Plastik_Czarny')                                           # radio
    b.box(-0.85, -1.75, 0.98, -0.3, -1.74, 1.12, 'Plastik_Szary')                                          # schowek
    b.limb((0.5, -1.86, 1.12), (0.5, -1.64, 1.33), 0.03, 0.03, 8, 'Deska', 1.0, caps=True)                 # kolumna
    b.limb((0.06, -1.62, 0.76), (0.09, -1.5, 1.0), 0.012, 0.012, 6, 'Metal_Pipe', 1.0)
    b.limb((0.09, -1.5, 1.0), (0.09, -1.5, 1.04), 0.03, 0.03, 10, 'Plastik_Czarny', 1.0, caps=True)
    for sx in (-1, 1):   # osłony przeciwsłoneczne
        b.box(min(sx * 0.15, sx * 0.85), -1.42, 2.12, max(sx * 0.15, sx * 0.85), -1.20, 2.14, 'Plastik_Szary')
    b.box(-0.08, -1.40, 2.05, 0.08, -1.38, 2.12, 'Chrom')                                                  # lusterko wsteczne
    # osłony słupków A (szare tworzywo zamiast gołej blachy od środka) i podsufitka kabiny
    for sx in (-1, 1):
        b.limb((sx * 0.90, -2.00, 1.30), (sx * 0.90, -1.40, 2.10), 0.045, 0.045, 8, 'Plastik_Szary', 1.0, caps=True)
        b.limb((sx * 0.90, -1.40, 2.10), (sx * 0.90, -0.92, 2.22), 0.04, 0.04, 8, 'Plastik_Szary', 1.0, caps=True)
    b.box(-0.93, -1.24, 2.30, 0.93, -0.92, 2.33, 'Plastik_Szary')
    # fotele z zagłówkami
    for x0, x1 in ((0.25, 0.8), (-0.92, -0.05)):
        b.box(max(x0, -0.70) + 0.05, -1.20, 0.75, min(x1, 0.70) - 0.05, -1.0, 0.84, 'Metal_Pipe')     # podstawa fotela
        b.box(x0, -1.36, 0.84, x1, -0.97, 0.98, 'Tapicerka')
        b.box(x0 + 0.02, -1.36, 0.98, x1 - 0.02, -0.96, 1.04, 'Tapicerka')
        b.box(x0, -1.02, 1.0, x1, -0.92, 1.78, 'Tapicerka')
        b.box(x0 + 0.08, -1.0, 1.82, x1 - 0.08, -0.94, 2.0, 'Tapicerka')
    b.box(-0.97, -0.91, 0.5, 0.97, -0.88, 2.48, 'Plastik_Szary')                                          # przegroda
    b.box(-0.55, -0.915, 1.62, 0.55, -0.905, 2.08, 'Szyba_Auto')
    # pak: regały monterskie, kartony, bęben kabla
    for zz in (0.9, 1.45, 2.0):
        b.box(0.55, -0.6, zz, 0.95, 2.4, zz + 0.03, 'Fence_Wood')
    for yy in (-0.6, 0.4, 1.4, 2.4):
        b.box(0.55, yy, 0.5, 0.58, yy + 0.04, 2.1, 'Metal_Pipe')
    for yy, zz in ((-0.4, 0.93), (0.5, 0.93), (1.2, 1.48), (-0.2, 1.48), (1.8, 2.03)):
        b.box(0.6, yy, zz, 0.92, yy + 0.4, zz + 0.3, 'Karton')
    b.limb((-0.45, 1.6, 0.85), (-0.05, 1.6, 0.85), 0.33, 0.33, 18, 'Fence_Wood', 1.0, caps=True)
    PROTOS['van_interior'] = b.finish()


build_van_body('Lakier_Bialy', 'white', 'kurier', 'plate2')
build_van_doors('Lakier_Bialy', 'white')
build_van_body('Lakier_Bialy', 'pem', 'pem', 'plate3')   # auto ekipy pomiarowej PEM (drzwi jak w białym)
build_van_body('Lakier_Bialy', 'crew', 'crew', 'plate4')  # auto ekipy montażowej (radiolinie)
build_van_body('Lakier_Niebieski', 'blue', 'operator', 'plate')
build_van_doors('Lakier_Niebieski', 'blue')
build_wheel()
build_steer()
build_interior()
for _b in SHELLS.values():
    _b.bm.free()
SHELLS.clear()
