# Wieże do katalogu (budowa na dzierżawionych działkach), radiolinie (modele do katalogu) i wyposażenie ekipy PEM.
# Wykonywany przez generate_map01.py (exec) – wymaga: B, M, PROTOS, MATS, np, math, label_quad, clamp_on_pipe, PIPE_RAD.
#
# Układ prototypów: początek na ziemi w środku podstawy, góra = +Z.

M('Farba_Czerwona', (0.72, 0.10, 0.12), rough=0.5)    # oznakowanie przeszkodowe (RAL 3020)
M('Farba_Biala', (0.90, 0.90, 0.88), rough=0.5)
M('Lampa_Przeszk', (1.0, 0.08, 0.04), rough=0.3)
M('Talerz', (0.86, 0.87, 0.86), rough=0.45)           # osłona (radom) anteny radiolinii
M('ODU_Szary', (0.62, 0.64, 0.65), rough=0.4)
M('Farba_Slup', (0.86, 0.87, 0.87), rough=0.45)        # jasnoszara farba słupa rurowego
M('Beton_Wir', (0.66, 0.65, 0.62), rough=0.85)        # gładki beton wirowany (wieża strunobetonowa)
M('Pomarancz', (1.0, 0.45, 0.05), rough=0.3)
M('Aluminium', (0.70, 0.72, 0.74), rough=0.35)

TOWER_MATS = ['Stal_Ocynk', 'Farba_Czerwona', 'Farba_Biala', 'Krata', 'Beton', 'Kabel', 'Lampa_Przeszk', 'Metal_Pipe', 'Torba', 'Farba_Zolta', 'Farba_Slup', 'Beton_Wir']
TOWER_INFO = {}   # nazwa -> dane do gry (wysokość zawieszenia anten, promień kolizji nóg)


def _lerp(a, b, t):
    return a + (b - a) * t


def ray_poly(poly, ang):
    """punkt na krawędzi wielokąta (XY) w kierunku ang od środka"""
    d = np.array([math.cos(ang), math.sin(ang)])
    best = None
    for i in range(len(poly)):
        a, c = np.array(poly[i][:2]), np.array(poly[(i + 1) % len(poly)][:2])
        e = c - a
        den = d[0] * (-e[1]) - d[1] * (-e[0])
        if abs(den) < 1e-9:
            continue
        t = (a[0] * (-e[1]) - a[1] * (-e[0])) / den
        u = (d[0] * a[1] - d[1] * a[0]) / den
        if t > 0 and -1e-6 <= u <= 1 + 1e-6 and (best is None or t < best):
            best = t
    return d * (best if best else 1.0)


def edge_side_point(poly, e, dist=0.75):
    """punkt na tym samym boku wielokąta co e, przesunięty o dist wzdłuż boku (w stronę dalszego końca),
    oraz zewnętrzna normalna tego boku – miejsce na drugi maszt sektora obok pierwszego"""
    cen = np.mean(np.array([p[:2] for p in poly]), axis=0)
    best, bi = 1e9, 0
    for i in range(len(poly)):
        a, c = np.array(poly[i][:2]), np.array(poly[(i + 1) % len(poly)][:2])
        ed = c - a
        t = np.clip(np.dot(e - a, ed) / max(np.dot(ed, ed), 1e-9), 0, 1)
        dd = np.linalg.norm(a + ed * t - e)
        # w narożniku wybierz bok, na którym zostaje więcej miejsca
        room = max(t, 1 - t) * np.linalg.norm(ed)
        key = dd - room * 1e-3
        if key < best:
            best, bi = key, i
    a, c = np.array(poly[bi][:2]), np.array(poly[(bi + 1) % len(poly)][:2])
    ed = c - a
    L = np.linalg.norm(ed)
    u = ed / L
    t = np.clip(np.dot(e - a, u), 0, L)
    sgn = 1.0 if (L - t) >= t else -1.0
    t2 = np.clip(t + sgn * dist, 0.35, L - 0.35)
    q = a + u * t2
    n = np.array([u[1], -u[0]])
    if np.dot(n, q - cen) < 0:
        n = -n
    return q, n


def tower_top_kit(b, poly, H, ladder_ang, info, tray_fn, nsect=3, pipe_pos=None, arm=None, arm_z=(-0.3, 0.2, 1.0)):
    """szczyt wieży jak w bazie: maszty sektorów nad pomostem, korytka pod pomostem, wysięgnik wciągarki z bloczkiem,
    kołowrót, torba z jumperami; uzupełnia dane stacji (info) w układzie lokalnym (Blender)"""
    pipes, slots, routes = [], [], []
    for k in range(nsect):
        a = 2 * math.pi * k / nsect + math.pi / 2
        e = ray_poly(poly, a)
        out = np.array([math.cos(a), math.sin(a)])
        P = e + out * 0.30
        if pipe_pos:   # kosz / wysięgniki: rura tam, gdzie trzyma ją konstrukcja
            P, out = pipe_pos(k, 0)
        pipes.append(P)
        b.limb((P[0], P[1], H - 0.45), (P[0], P[1], H + 3.75), PIPE_RAD, PIPE_RAD, 12, 'Stal_Ocynk', 1.0, caps=True)
        b.limb((P[0], P[1], H + 3.75), (P[0], P[1], H + 3.78), PIPE_RAD + 0.004, PIPE_RAD + 0.004, 12, 'Kabel', 1.0, caps=True)
        for zz in [H + z_ for z_ in arm_z]:
            q = arm(P, out, zz) if arm else e - out * 0.05
            b.limb((q[0], q[1], zz), (P[0] - out[0] * PIPE_RAD, P[1] - out[1] * PIPE_RAD, zz), 0.022, 0.022, 6, 'Stal_Ocynk', 1.0)
            clamp_on_pipe(b, P, zz, out)
        rot = a + math.pi / 2
        slots.append(dict(id='sec%d_ant' % k, accepts='antenna', sector=k, rot=float(rot), origin=[float(P[0]), float(P[1]), float(H + 1.40)]))
        slots.append(dict(id='sec%d_rru' % k, accepts='rru', sector=k, rot=float(rot), origin=[float(P[0]), float(P[1]), float(H + 0.45)]))
        slots.append(dict(id='sec%d_rru2' % k, accepts='rru', sector=k, rot=float(rot + math.pi), origin=[float(P[0]), float(P[1]), float(H + 0.45)]))
        # drugi maszt sektora obok pierwszego: druga antena i dwa kolejne RRU (rozbudowa o nowe pasma)
        e2, n2 = edge_side_point(poly, e)
        P2 = e2 + n2 * 0.30
        if pipe_pos:
            P2, n2 = pipe_pos(k, 1)
        b.limb((P2[0], P2[1], H - 0.45), (P2[0], P2[1], H + 3.75), PIPE_RAD, PIPE_RAD, 12, 'Stal_Ocynk', 1.0, caps=True)
        b.limb((P2[0], P2[1], H + 3.75), (P2[0], P2[1], H + 3.78), PIPE_RAD + 0.004, PIPE_RAD + 0.004, 12, 'Kabel', 1.0, caps=True)
        for zz in [H + z_ for z_ in arm_z]:
            q = arm(P2, n2, zz) if arm else e2 - n2 * 0.05
            b.limb((q[0], q[1], zz), (P2[0] - n2[0] * PIPE_RAD, P2[1] - n2[1] * PIPE_RAD, zz), 0.022, 0.022, 6, 'Stal_Ocynk', 1.0)
            clamp_on_pipe(b, P2, zz, n2)
        slots.append(dict(id='sec%d_ant2' % k, accepts='antenna', sector=k, rot=float(rot), origin=[float(P2[0]), float(P2[1]), float(H + 1.40)]))
        slots.append(dict(id='sec%d_rru3' % k, accepts='rru', sector=k, rot=float(rot), origin=[float(P2[0]), float(P2[1]), float(H + 0.45)]))
        slots.append(dict(id='sec%d_rru4' % k, accepts='rru', sector=k, rot=float(rot + math.pi), origin=[float(P2[0]), float(P2[1]), float(H + 0.45)]))
        routes.append([[float(P[0]), float(P[1]), float(H - 0.22)], [float(P[0] + out[0] * 0.07), float(P[1] + out[1] * 0.07), float(H - 0.12)]])
    # korytka pod pomostem: od koryta przy drabinie do każdego masztu
    t0 = tray_fn(H - 0.25)
    for P in pipes:
        p0 = np.array([t0[0], t0[1], H - 0.25])
        p1 = np.array([P[0], P[1], H - 0.25])
        d_ = p1 - p0
        L_ = np.linalg.norm(d_)
        tt = np.array([-d_[1], d_[0], 0.0]) / max(L_, 1e-6)
        for s_ in (-0.06, 0.06):
            b.limb(p0 + tt * s_, p1 + tt * s_, 0.01, 0.01, 4, 'Krata', 1.0)
        for f in np.arange(0.1, 1.0, 0.3 / max(L_, 0.3)):
            q = p0 + d_ * f
            b.limb(q - tt * 0.06, q + tt * 0.06, 0.007, 0.007, 4, 'Krata', 1.0)
    # wysięgnik wciągarki: kierunek najdalej od masztów i drabiny
    cand = [math.radians(a_) for a_ in range(0, 360, 15)]
    used = [2 * math.pi * k / nsect + math.pi / 2 for k in range(nsect)] + [ladder_ang]
    def gap(a_):
        return min(abs((a_ - u + math.pi) % (2 * math.pi) - math.pi) for u in used)
    ha = max(cand, key=gap)
    hd = np.array([math.cos(ha), math.sin(ha)])
    edge = ray_poly(poly, ha)
    tip = edge + hd * 1.25
    b.limb((edge[0], edge[1], H), (edge[0], edge[1], H + 2.3), 0.035, 0.035, 8, 'Stal_Ocynk', 1.0)
    b.limb((edge[0], edge[1], H + 2.3), (tip[0], tip[1], H + 2.3), 0.03, 0.03, 8, 'Stal_Ocynk', 1.0)
    b.limb((edge[0], edge[1], H + 1.5), (tip[0] - hd[0] * 0.5, tip[1] - hd[1] * 0.5, H + 2.3), 0.02, 0.02, 6, 'Stal_Ocynk', 1.0)
    tt = np.array([-hd[1], hd[0], 0.0])
    pc = np.array([tip[0], tip[1], H + 2.18])
    b.limb(pc - tt * 0.025, pc + tt * 0.025, 0.09, 0.09, 16, 'Metal_Pipe', 1.0, caps=True)
    b.limb((pc[0], pc[1], H + 2.3), (pc[0], pc[1], pc[2]), 0.012, 0.012, 6, 'Stal_Ocynk', 1.0)
    wc = edge - hd * 0.15 + np.array([-hd[1], hd[0]]) * 0.35
    b.box(wc[0] - 0.09, wc[1] - 0.09, H + 0.75, wc[0] + 0.09, wc[1] + 0.09, H + 0.95, 'Farba_Zolta')
    b.limb((wc[0] - tt[0] * 0.12, wc[1] - tt[1] * 0.12, H + 0.85), (wc[0] + tt[0] * 0.12, wc[1] + tt[1] * 0.12, H + 0.85), 0.05, 0.05, 12, 'Metal_Pipe', 1.0, caps=True)
    # torba z jumperami RF przy wyjściu z drabiny
    lad = np.array([math.cos(ladder_ang), math.sin(ladder_ang)])
    jb = ray_poly(poly, ladder_ang + 0.7) * 0.8
    b.box(jb[0] - 0.18, jb[1] - 0.12, H, jb[0] + 0.18, jb[1] + 0.12, H + 0.3, 'Torba', skip_bottom=False)
    info.update(platform=[[float(v[0]), float(v[1]), float(H)] for v in poly], platform_h=float(H), tower_slots=slots, sector_routes=routes,
                hoist=dict(top=[float(tip[0]), float(tip[1]), float(H + 2.1)], bottom=[float(tip[0]), float(tip[1]), 0.0],
                           winch=[float(wc[0]), float(wc[1]), float(H + 0.85)]),
                jumper_source=[float(jb[0]), float(jb[1]), float(H + 0.2)],
                pipes=[[float(P[0]), float(P[1])] for P in pipes], mount=float(H + 1.05))


def build_lattice(name, legs, H, base_w, top_w, taper_h, top_mast=5.0, painted=True, platforms=(), n_pipes=3, top_extra=1.4):
    """Wieża kratowa: nogi z rur, krzyżulce w każdej ścianie, poziome rozpórki, spoczniki, drabina z korytem
    kablowym, wysięgniki z rurami pod anteny, maszt odgromowy i lampy przeszkodowe. Pasy czerwono-białe."""
    b = B(name, TOWER_MATS)
    # promień „okręgu” nóg (dla 4 nóg: połowa przekątnej)
    def width(z):
        return _lerp(base_w, top_w, min(z / taper_h, 1.0))

    def leg(i, z):
        r = width(z) / (2 * math.sin(math.pi / legs))
        a = 2 * math.pi * i / legs + (math.pi / 4 if legs == 4 else math.pi / 2)
        return np.array([r * math.cos(a), r * math.sin(a), z])

    # przedziały: niżej wysokie panele, wyżej gęstsze
    zs = [0.0]
    while zs[-1] < H - 0.01:
        h = _lerp(5.2, 2.6, zs[-1] / H) if base_w > 3 else _lerp(3.6, 2.2, zs[-1] / H)
        zs.append(min(H, zs[-1] + h))
    nb = 7   # pasy oznakowania (równe, od dołu: czerwony)

    def paint(z):
        if not painted:
            return 'Stal_Ocynk'
        k = int(min(z / H, 0.9999) * nb)
        return 'Farba_Czerwona' if k % 2 == 0 else 'Farba_Biala'

    for i in range(legs):
        c = leg(i, 0.0)
        b.box(c[0] - 0.55, c[1] - 0.55, -0.4, c[0] + 0.55, c[1] + 0.55, 0.25, 'Beton', skip_bottom=False)   # fundament
        b.box(c[0] - 0.25, c[1] - 0.25, 0.25, c[0] + 0.25, c[1] + 0.25, 0.29, 'Stal_Ocynk')              # stopa
    for k in range(len(zs) - 1):
        z0, z1 = zs[k], zs[k + 1]
        zm = (z0 + z1) / 2
        m = paint(zm)
        rl = _lerp(0.085 if base_w > 3 else 0.06, 0.045, zm / H)
        for i in range(legs):
            b.limb(leg(i, z0), leg(i, z1), rl, rl, 8, m, 1.0)
            if k > 0:   # kołnierz łączący odcinki nogi
                c = leg(i, z0)
                b.limb(c - [0, 0, 0.05], c + [0, 0, 0.05], rl + 0.03, rl + 0.03, 8, 'Stal_Ocynk', 1.0)
        for i in range(legs):
            j = (i + 1) % legs
            a0, a1, c0, c1 = leg(i, z0), leg(i, z1), leg(j, z0), leg(j, z1)
            rb = rl * 0.42
            b.limb(a0, c1, rb, rb, 4, m, 1.0)
            b.limb(c0, a1, rb, rb, 4, m, 1.0)
            b.limb(a1, c1, rb * 0.9, rb * 0.9, 4, m, 1.0)
            if k == 0:
                b.limb(a0 + [0, 0, 0.3], c0 + [0, 0, 0.3], rb, rb, 4, m, 1.0)
    # spoczniki i pomosty: krata + barierka
    plat_list = list(platforms) + [H]
    for zp in plat_list:
        w = width(zp) + (top_extra if zp >= H - 0.01 else 0.5)
        r = w / (2 * math.sin(math.pi / legs))
        pts = [np.array([r * math.cos(2 * math.pi * i / legs + (math.pi / 4 if legs == 4 else math.pi / 2)),
                         r * math.sin(2 * math.pi * i / legs + (math.pi / 4 if legs == 4 else math.pi / 2)), zp]) for i in range(legs)]
        if zp >= H - 0.01:
            top_poly = [p.copy() for p in pts]
        vs = [b.bm.verts.new(tuple(p)) for p in pts]
        f = b.bm.faces.new(vs)
        f.material_index = b.mi['Krata']
        vs2 = [b.bm.verts.new(tuple(p - [0, 0, 0.06])) for p in reversed(pts)]
        b.bm.faces.new(vs2).material_index = b.mi['Krata']
        for i in range(legs):
            p, q = pts[i], pts[(i + 1) % legs]
            b.limb(p - [0, 0, 0.06], q - [0, 0, 0.06], 0.03, 0.03, 4, 'Stal_Ocynk', 1.0)
            for hh in (0.55, 1.1):
                b.limb(p + [0, 0, hh], q + [0, 0, hh], 0.022, 0.022, 4, 'Stal_Ocynk', 1.0)
            b.limb(p, p + [0, 0, 1.1], 0.026, 0.026, 4, 'Stal_Ocynk', 1.0)
            b.limb(p - [0, 0, 0.06], leg(i, max(zp - 1.2, 0.1)), 0.03, 0.03, 4, 'Stal_Ocynk', 1.0)   # wspornik
    # drabina wewnątrz (pośrodku jednej ściany) i koryto kablowe obok
    def face_mid(z, inward):
        a, c = leg(0, z), leg(1, z)
        m_ = (a + c) / 2
        n = np.array([-m_[0], -m_[1], 0.0])
        n /= max(np.linalg.norm(n), 1e-6)
        t = (c - a)
        t[2] = 0
        t /= np.linalg.norm(t)
        return m_ + n * inward, t
    for side in (-0.22, 0.22):
        pts = []
        for z in (0.3, H):
            m_, t = face_mid(z, 0.35)
            pts.append(m_ + t * side)
        b.limb(pts[0], pts[1], 0.02, 0.02, 4, 'Stal_Ocynk', 1.0)
    z = 0.6
    while z < H:
        m_, t = face_mid(z, 0.35)
        b.limb(m_ - t * 0.22, m_ + t * 0.22, 0.012, 0.012, 4, 'Stal_Ocynk', 1.0)
        z += 0.33
    for z in np.arange(2.5, H, 0.9):   # kosz ochronny drabiny (pierścienie)
        m_, t = face_mid(z, 0.35)
        n = np.cross(t, [0, 0, 1.0])
        if np.dot(n, m_[:2].tolist() + [0]) > 0:
            n = -n
        ring = [m_ + t * 0.36 * math.cos(a) + n * (0.36 + 0.36 * math.sin(a)) for a in np.linspace(0, math.pi, 7)]
        for p, q in zip(ring[:-1], ring[1:]):
            b.limb(p, q, 0.01, 0.01, 4, 'Stal_Ocynk', 1.0)
    for z0_, z1_ in ((0.3, H),):   # koryto kablowe z kablami
        a_, t = face_mid(z0_, 0.35)
        c_, _ = face_mid(z1_, 0.35)
        off = t * 0.5
        b.limb(a_ + off, c_ + off, 0.06, 0.06, 4, 'Krata', 1.0)
        b.limb(a_ + off * 1.0 + [0, 0, 0], c_ + off, 0.035, 0.035, 6, 'Kabel', 1.0)
    info = {}
    lad_c, lad_t = face_mid(0.3, 0.35)
    ladder_ang = math.atan2(lad_c[1], lad_c[0])
    tower_top_kit(b, top_poly, H, ladder_ang, info, lambda z: face_mid(z, 0.35)[0] + face_mid(z, 0.35)[1] * 0.5, nsect=n_pipes)
    # maszt odgromowy, lampy przeszkodowe
    b.limb([0, 0, H], [0, 0, H + top_mast], 0.07, 0.04, 8, paint(H - 0.1) if painted else 'Stal_Ocynk', 1.0)
    b.limb([0, 0, H + top_mast], [0, 0, H + top_mast + 1.2], 0.015, 0.006, 6, 'Stal_Ocynk', 1.0)
    for i in range(legs):
        c = leg(i, H) + [0, 0, 1.15]
        b.limb(c, c + [0, 0, 0.18], 0.06, 0.06, 10, 'Lampa_Przeszk', 1.0, caps=True)
        c = leg(i, H * 0.5)
        o = c / max(np.linalg.norm(c[:2]), 1e-6) * 0.12
        o[2] = 0
        b.limb(c + o, c + o + [0, 0, 0.16], 0.05, 0.05, 10, 'Lampa_Przeszk', 1.0, caps=True)
    b.limb([0, 0, H + top_mast - 0.05], [0, 0, H + top_mast + 0.12], 0.06, 0.06, 10, 'Lampa_Przeszk', 1.0, caps=True)
    PROTOS[name] = b.finish()
    tb = face_mid(2.43, 0.35)
    info.update(height=float(H), legR=float(width(0) / (2 * math.sin(math.pi / legs))), legs=legs,
                ladder=[float(v) for v in lad_c[:2]], ladderDir=[float(v) for v in lad_t[:2]],
                ladder_bottom=[float(v) for v in face_mid(0.0, 0.77)[0][:2]] + [0.0],
                ladder_top=[float(v) for v in face_mid(H, 0.77)[0][:2]] + [float(H)],
                tray_bottom=[float(v) for v in (tb[0] + tb[1] * 0.5)[:2]] + [2.43],
                tray_top=[float(v) for v in (face_mid(H - 0.22, 0.35)[0] + face_mid(H - 0.22, 0.35)[1] * 0.5)[:2]] + [float(H - 0.22)])
    info['prof'] = [[float(z), float(np.linalg.norm(leg(0, z)[:2]))] for z in np.linspace(0, H, 24)]
    info['tenant_off'] = 1.25 if name == 'tower_lattice80' else 0.75
    info['tenant_z'] = [50.2, 44.2, 38.2, 31.2] if name == 'tower_lattice80' else [float(H - 6.0), float(H - 11.0)] + ([float(H - 20.0)] if H > 50 else [])
    TOWER_INFO[name] = info


def build_monopole(name, H, r0, r1):
    b = B(name, TOWER_MATS)
    b.box(-1.4, -1.4, -0.4, 1.4, 1.4, 0.25, 'Beton', skip_bottom=False)
    b.limb([0, 0, 0.25], [0, 0, 0.32], r0 + 0.25, r0 + 0.25, 24, 'Stal_Ocynk', 1.0, caps=True)   # kołnierz kotwowy
    n = 3
    for k in range(n):
        z0, z1 = H * k / n, H * (k + 1) / n
        b.limb([0, 0, max(z0, 0.3)], [0, 0, z1], _lerp(r0, r1, z0 / H), _lerp(r0, r1, z1 / H), 24, 'Stal_Ocynk', 1.0)
        if k:
            rr = _lerp(r0, r1, z0 / H)
            b.limb([0, 0, z0 - 0.05], [0, 0, z0 + 0.05], rr + 0.035, rr + 0.035, 24, 'Stal_Ocynk', 1.0)
    for z in np.arange(0.6, H - 0.2, 0.33):   # stopnie do wspinania (śruby) i linka asekuracyjna
        rr = _lerp(r0, r1, z / H)
        s_ = 1 if int(z / 0.33) % 2 else -1
        b.limb([rr - 0.01, s_ * 0.1, z], [rr + 0.18, s_ * 0.1, z], 0.012, 0.012, 4, 'Stal_Ocynk', 1.0)
    b.limb([r0 + 0.2, 0.0, 0.5], [r1 + 0.2, 0.0, H], 0.006, 0.006, 4, 'Stal_Ocynk', 1.0)
    # pomost trójkątny z barierką
    poly = [np.array([2.0 * math.cos(a), 2.0 * math.sin(a), H]) for a in (math.pi / 2, math.pi / 2 + 2.0944, math.pi / 2 + 4.1888)]
    b.bm.faces.new([b.bm.verts.new(tuple(p)) for p in poly]).material_index = b.mi['Krata']
    b.bm.faces.new([b.bm.verts.new(tuple(p - [0, 0, 0.05])) for p in reversed(poly)]).material_index = b.mi['Krata']
    for i in range(3):
        p, q = poly[i], poly[(i + 1) % 3]
        b.limb(p - [0, 0, 0.05], q - [0, 0, 0.05], 0.04, 0.04, 6, 'Stal_Ocynk', 1.0)
        for hh in (0.55, 1.1):
            b.limb(p + [0, 0, hh], q + [0, 0, hh], 0.022, 0.022, 4, 'Stal_Ocynk', 1.0)
        b.limb(p, p + [0, 0, 1.1], 0.026, 0.026, 4, 'Stal_Ocynk', 1.0)
        b.limb([0, 0, H - 1.6], p - [0, 0, 0.05], 0.04, 0.04, 6, 'Stal_Ocynk', 1.0)
    info = {}
    tray = lambda z: np.array([_lerp(r0, r1, z / H) * 0.92, -0.25, z])
    tower_top_kit(b, poly, H, 0.0, info, tray)
    b.limb(tray(0.4), tray(H - 0.25), 0.035, 0.035, 6, 'Kabel', 1.0)   # kable wzdłuż rury
    b.limb([0, 0, H], [0, 0, H + 2.5], 0.05, 0.02, 8, 'Stal_Ocynk', 1.0)
    b.limb([0, 0, H + 2.5], [0, 0, H + 2.65], 0.05, 0.05, 10, 'Lampa_Przeszk', 1.0, caps=True)
    PROTOS[name] = b.finish()
    info.update(height=float(H), legR=float(r0), legs=1, ladder=[float(r0 + 0.1), 0.0], ladderDir=[0.0, 1.0],
                ladder_bottom=[float(r0 + 0.55), 0.0, 0.0], ladder_top=[float(r1 + 0.55), 0.0, float(H)],
                tray_bottom=[float(v) for v in tray(2.43)], tray_top=[float(v) for v in tray(H - 0.22)],
                prof=[[0.0, float(r0)], [float(H), float(r1)]], tenant_z=[float(H - 6.0)])
    TOWER_INFO[name] = info


def build_roof_mast(name):
    b = B(name, ['Stal_Ocynk', 'Beton', 'Metal_Pipe', 'Kabel'])
    # rama balastowa z bloczkami betonowymi (bez kotwienia w dachu)
    for s_ in (-1, 1):
        b.box(-1.6, s_ * 1.2 - 0.06, 0.0, 1.6, s_ * 1.2 + 0.06, 0.14, 'Stal_Ocynk', skip_bottom=False)
        b.box(s_ * 1.2 - 0.06, -1.6, 0.0, s_ * 1.2 + 0.06, 1.6, 0.14, 'Stal_Ocynk', skip_bottom=False)
        for t in (-1.2, 0.0, 1.2):
            b.box(t - 0.25, s_ * 1.2 - 0.2, 0.14, t + 0.25, s_ * 1.2 + 0.2, 0.34, 'Beton', skip_bottom=False)
    b.limb([0, 0, 0.0], [0, 0, 6.0], 0.085, 0.085, 16, 'Stal_Ocynk', 1.0, caps=True)
    for a in (0.785, 2.356, 3.927, 5.498):
        b.limb([1.2 * math.cos(a) * 1.41, 1.2 * math.sin(a) * 1.41, 0.14], [0.08 * math.cos(a), 0.08 * math.sin(a), 2.4], 0.035, 0.035, 6, 'Stal_Ocynk', 1.0)
    pipes = []
    for k in range(3):
        a = math.pi / 2 + 2.094 * k
        d = np.array([math.cos(a), math.sin(a), 0.0])
        for zz in (4.4, 5.6):
            b.limb(d * 0.08 + [0, 0, zz], d * 0.7 + [0, 0, zz], 0.03, 0.03, 6, 'Stal_Ocynk', 1.0)
        p = d * 0.7
        pipes.append((float(p[0]), float(p[1])))
        b.limb(p + [0, 0, 3.9], p + [0, 0, 6.1], PIPE_RAD, PIPE_RAD, 10, 'Metal_Pipe', 1.0, caps=True)
    PROTOS[name] = b.finish()
    TOWER_INFO[name] = dict(height=6.0, mount=5.0, pipes=pipes, legR=1.6, legs=0, ladder=[1.8, 0.0], ladderDir=[0.0, 1.0])


build_lattice('tower_lattice62', 4, 56.0, 6.4, 1.5, 40.0, top_mast=6.0, platforms=(20.0, 40.0))     # jak na zdjęciu: 4 nogi, ~62 m
build_lattice('tower_lattice40', 3, 40.0, 4.2, 1.4, 34.0, top_mast=3.0, platforms=(20.0,))         # trójnożna 40 m
build_lattice('tower_lattice30', 3, 30.0, 3.2, 1.3, 30.0, top_mast=2.5, painted=False, platforms=())  # ocynkowana 30 m


def build_mega_tower(name, H=56.0, Htop=80.0):
    """Potężna wieża węzłowa (jak na zdjęciu): czworoboczna, ocynkowana; szeroka podstawa mocno zwężająca się do ~1/3
    wysokości, dalej smukły trzon; wystające kwadratowe spoczniki z barierkami (jeden z talerzami radiolinii),
    pomost roboczy z 9 sektorami na H, a nad nim dalszy trzon kratowy z kilkoma „klatkami” pomostów aż do szczytu."""
    b = B(name, TOWER_MATS)
    legs = 4

    def width(z):
        if z <= 22.0:
            return 3.2 + 6.8 * (1.0 - z / 22.0) ** 1.6     # szeroka „stopa” i szybkie zwężenie
        if z <= H:
            return _lerp(3.2, 2.5, (z - 22.0) / (H - 22.0))
        return _lerp(2.5, 1.9, (z - H) / (Htop - H))

    def leg(i, z):
        r = width(z) / (2 * math.sin(math.pi / legs))
        a = 2 * math.pi * i / legs + math.pi / 4
        return np.array([r * math.cos(a), r * math.sin(a), z])

    zs = [0.0]
    while zs[-1] < Htop - 0.01:
        z = zs[-1]
        h = 3.8 if z < 22 else 3.0 if z < H else 2.2
        zs.append(min(Htop, z + h))
    M = 'Stal_Ocynk'
    for i in range(legs):
        c = leg(i, 0.0)
        b.box(c[0] - 0.7, c[1] - 0.7, -0.4, c[0] + 0.7, c[1] + 0.7, 0.3, 'Beton', skip_bottom=False)   # fundament
        b.box(c[0] - 0.3, c[1] - 0.3, 0.3, c[0] + 0.3, c[1] + 0.3, 0.34, M)
    for k in range(len(zs) - 1):
        z0, z1 = zs[k], zs[k + 1]
        zm = (z0 + z1) / 2
        rl = 0.11 if zm < 22 else 0.075 if zm < H else 0.055
        for i in range(legs):
            b.limb(leg(i, z0), leg(i, z1), rl, rl, 8, M, 1.0)
            if k > 0:
                c = leg(i, z0)
                b.limb(c - [0, 0, 0.06], c + [0, 0, 0.06], rl + 0.03, rl + 0.03, 8, M, 1.0)
        for i in range(legs):
            j = (i + 1) % legs
            a0, a1, c0, c1 = leg(i, z0), leg(i, z1), leg(j, z0), leg(j, z1)
            rb = rl * 0.45
            door = (k == 0 and i == 0)   # wejście do wnętrza stopy (do drabiny) w dolnym panelu ściany z drabiną
            if door:
                fm = (a0 + c0) / 2
                tt = (c0 - a0) / np.linalg.norm(c0 - a0)
                for sd in (-0.7, 0.7):   # ościeżnica
                    b.limb(fm + tt * sd, fm + tt * sd + [0, 0, 2.4], rb, rb, 4, M, 1.0)
                b.limb(fm - tt * 0.7 + [0, 0, 2.4], fm + tt * 0.7 + [0, 0, 2.4], rb, rb, 4, M, 1.0)
                for e, f in ((a0, fm - tt * 0.7), (c0, fm + tt * 0.7)):   # krzyżulce omijają drzwi
                    b.limb(e + [0, 0, 0.35], f + [0, 0, 0.35], rb, rb, 4, M, 1.0)
                b.limb(fm - tt * 0.7 + [0, 0, 2.4], a1, rb, rb, 4, M, 1.0)
                b.limb(fm + tt * 0.7 + [0, 0, 2.4], c1, rb, rb, 4, M, 1.0)
            else:
                b.limb(a0, c1, rb, rb, 4, M, 1.0)       # krzyżulce X w każdej ścianie
                b.limb(c0, a1, rb, rb, 4, M, 1.0)
            b.limb(a1, c1, rb * 0.9, rb * 0.9, 4, M, 1.0)   # rygle poziome
            if zm < 22 and not door:   # w szerokiej stopie dodatkowe rygle w połowie panelu (sztywność)
                am, cm = (a0 + a1) / 2, (c0 + c1) / 2
                b.limb(am, cm, rb * 0.8, rb * 0.8, 4, M, 1.0)
            if k == 0 and not door:
                b.limb(a0 + [0, 0, 0.35], c0 + [0, 0, 0.35], rb, rb, 4, M, 1.0)
        if zm < 22:   # przepona pozioma (ukośnik w rzucie) co panel w dolnej części
            b.limb(leg(0, z1), leg(2, z1), rl * 0.35, rl * 0.35, 4, M, 1.0)

    def square_platform(zp, extra, rail=True, grate=True):
        w = width(zp) + extra
        r = w / (2 * math.sin(math.pi / legs))
        pts = [np.array([r * math.cos(2 * math.pi * i / legs + math.pi / 4), r * math.sin(2 * math.pi * i / legs + math.pi / 4), zp])
               for i in range(legs)]
        if grate:   # krata jako pierścień wokół trzonu – środek wolny (drabina, kable)
            inner = [np.array([leg(i, zp)[0] * 0.97, leg(i, zp)[1] * 0.97, zp]) for i in range(legs)]
            for i in range(legs):
                j = (i + 1) % legs
                for dz, quad in ((0.0, (pts[i], pts[j], inner[j], inner[i])), (-0.06, (inner[i], inner[j], pts[j], pts[i]))):
                    vs = [b.bm.verts.new(tuple(p + [0, 0, dz])) for p in quad]
                    b.bm.faces.new(vs).material_index = b.mi['Krata']
        for i in range(legs):
            p, q = pts[i], pts[(i + 1) % legs]
            b.limb(p - [0, 0, 0.06], q - [0, 0, 0.06], 0.035, 0.035, 4, M, 1.0)
            if rail:
                for hh in (0.55, 1.1):
                    b.limb(p + [0, 0, hh], q + [0, 0, hh], 0.022, 0.022, 4, M, 1.0)
                for f in np.linspace(0, 1, 4)[:-1]:   # słupki barierki
                    c = p + (q - p) * f
                    b.limb(c, c + [0, 0, 1.1], 0.022, 0.022, 4, M, 1.0)
            b.limb(p - [0, 0, 0.06], leg(i, max(zp - 1.4, 0.1)), 0.03, 0.03, 4, M, 1.0)   # wspornik do nogi
        return pts

    # wystające spoczniki (jak na zdjęciu: kilka na środkowej wysokości); talerze radiolinii wiesza gracz (zamówione przęsła)
    for zp in (30.0, 37.0, 43.0, 49.0):
        square_platform(zp, 1.4)
    # pomost roboczy z 9 sektorami
    top_poly = square_platform(H, 2.6)
    # trzon nad pomostem z „klatkami” (małe pomosty z barierkami co ~4 m) aż do szczytu
    for zp in (61.0, 65.0, 69.0, 73.0, 77.0):
        square_platform(zp, 0.9)
    # drabina w środku jednej ściany, kosz ochronny, koryto kablowe
    def face_mid(z, inward):
        a, c = leg(0, z), leg(1, z)
        m_ = (a + c) / 2
        n = np.array([-m_[0], -m_[1], 0.0])
        n /= max(np.linalg.norm(n), 1e-6)
        t = (c - a)
        t[2] = 0
        t /= np.linalg.norm(t)
        return m_ + n * inward, t
    face_mid_wall = face_mid
    LAD_OFF = width(H) / 2 - 0.35   # do pomostu drabina idzie pionowo (w stopie – w środku wieży), wyżej po ścianie

    def face_mid(z, inward):
        m_, t = face_mid_wall(min(z, H), inward)
        if z <= H:
            d = m_[:2] / max(np.linalg.norm(m_[:2]), 1e-6)
            m_ = np.array([d[0] * (LAD_OFF + 0.35 - inward), d[1] * (LAD_OFF + 0.35 - inward), z])
            return m_, t
        return face_mid_wall(z, inward)
    zl = [0.3, H, Htop - 0.5]
    for side in (-0.22, 0.22):
        for za, zb in zip(zl[:-1], zl[1:]):
            pa, ta = face_mid(za, 0.35)
            pb, tb = face_mid(zb, 0.35)
            b.limb(pa + ta * side, pb + tb * side, 0.02, 0.02, 4, M, 1.0)
    z = 0.6
    while z < Htop - 0.6:
        m_, t = face_mid(z, 0.35)
        b.limb(m_ - t * 0.22, m_ + t * 0.22, 0.012, 0.012, 4, M, 1.0)
        z += 0.33
    for z in np.arange(1.2, 22.0, 2.4):   # wsporniki pionowej drabiny w stopie (do rygli poziomych ściany)
        m_, t = face_mid(z, 0.35)
        w_, _ = face_mid_wall(z, 0.0)
        for sd in (-0.22, 0.22):
            b.limb(m_ + t * sd, w_ + t * sd, 0.02, 0.02, 4, M, 1.0)
    for z in np.arange(2.5, Htop - 1.0, 0.9):
        m_, t = face_mid(z, 0.35)
        n = np.cross(t, [0, 0, 1.0])
        if np.dot(n, m_[:2].tolist() + [0]) > 0:
            n = -n
        ring = [m_ + t * 0.36 * math.cos(a) + n * (0.36 + 0.36 * math.sin(a)) for a in np.linspace(0, math.pi, 7)]
        for p, q in zip(ring[:-1], ring[1:]):
            b.limb(p, q, 0.01, 0.01, 4, M, 1.0)
    for za, zb in ((0.3, H),):
        pa, ta = face_mid(za, 0.35)
        pb, tb = face_mid(zb, 0.35)
        b.limb(pa + ta * 0.5, pb + tb * 0.5, 0.06, 0.06, 4, 'Krata', 1.0)
        b.limb(pa + ta * 0.5, pb + tb * 0.5, 0.035, 0.035, 6, 'Kabel', 1.0)
    info = {}
    lad_c, lad_t = face_mid(0.3, 0.35)
    ladder_ang = math.atan2(lad_c[1], lad_c[0])
    tower_top_kit(b, top_poly, H, ladder_ang, info, lambda z: face_mid(z, 0.35)[0] + face_mid(z, 0.35)[1] * 0.5, nsect=9)
    # szczyt: iglica odgromowa i lampy przeszkodowe
    b.limb([0, 0, Htop], [0, 0, Htop + 2.5], 0.05, 0.015, 8, M, 1.0)
    for i in range(legs):
        c = leg(i, Htop) + [0, 0, 0.2]
        b.limb(c, c + [0, 0, 0.18], 0.06, 0.06, 10, 'Lampa_Przeszk', 1.0, caps=True)
        c = leg(i, H * 0.55)
        o = c / max(np.linalg.norm(c[:2]), 1e-6) * 0.14
        o[2] = 0
        b.limb(c + o, c + o + [0, 0, 0.16], 0.05, 0.05, 10, 'Lampa_Przeszk', 1.0, caps=True)
    PROTOS[name] = b.finish()
    tb = face_mid(2.43, 0.35)
    info.update(height=float(Htop), legR=float(width(0) / (2 * math.sin(math.pi / legs))), legs=legs,
                ladder=[float(v) for v in lad_c[:2]], ladderDir=[float(v) for v in lad_t[:2]],
                ladder_bottom=[float(v) for v in face_mid(0.0, 0.77)[0][:2]] + [0.0],
                ladder_top=[float(v) for v in face_mid(H, 0.77)[0][:2]] + [float(H)],
                tray_bottom=[float(v) for v in (tb[0] + tb[1] * 0.5)[:2]] + [2.43],
                tray_top=[float(v) for v in (face_mid(H - 0.22, 0.35)[0] + face_mid(H - 0.22, 0.35)[1] * 0.5)[:2]] + [float(H - 0.22)])
    info['prof'] = [[float(z), float(np.linalg.norm(leg(0, z)[:2]))] for z in np.linspace(0, H, 24)]
    info['tenant_off'] = 1.25 if name == 'tower_lattice80' else 0.75
    info['tenant_z'] = [50.2, 44.2, 38.2, 31.2] if name == 'tower_lattice80' else [float(H - 6.0), float(H - 11.0)] + ([float(H - 20.0)] if H > 50 else [])
    TOWER_INFO[name] = info


build_mega_tower('tower_lattice80')

def ring(b, c, z, R, r, m='Stal_Ocynk', seg=20, sides=5):
    """poziomy pierścień z rury"""
    p = [np.array([c[0] + R * math.cos(2 * math.pi * i / seg), c[1] + R * math.sin(2 * math.pi * i / seg), z]) for i in range(seg)]
    for i in range(seg):
        b.limb(p[i], p[(i + 1) % seg], r, r, sides, m, 1.0)


def grate_ring(b, z, r0, R, seg=20):
    """okrągły podest z kraty wokół trzonu"""
    for zz, flip in ((z, False), (z - 0.05, True)):
        for i in range(seg):
            a0, a1 = 2 * math.pi * i / seg, 2 * math.pi * (i + 1) / seg
            q = [(r0 * math.cos(a0), r0 * math.sin(a0), zz), (R * math.cos(a0), R * math.sin(a0), zz),
                 (R * math.cos(a1), R * math.sin(a1), zz), (r0 * math.cos(a1), r0 * math.sin(a1), zz)]
            b.bm.faces.new([b.bm.verts.new(v) for v in (reversed(q) if flip else q)]).material_index = b.mi['Krata']


def shaft_tower(name, H, sections, mat, R, Hcrown, joints=(), rod=2.6, spikes=False, tenant_z=(), anchor=True):
    """Słup (stal albo beton wirowany) z okrągłym koszem na anteny – jak na zdjęciach z Polski:
    trzon z grubiejących ku dołowi odcinków, z boku pionowa drabina z szyną asekuracyjną i wiązką kabli, na górze kosz
    z trzech pierścieni, do którego przykręcone są rury anten; niżej pierścienie pod radiolinie i sprzęt innych operatorów.
    sections: [(z0, z1, r0, r1)] od dołu; R – promień kosza; Hcrown – wysokość kosza nad podestem"""
    b = B(name, TOWER_MATS)

    def rad(z):
        for z0, z1, r0, r1 in sections:
            if z <= z1:
                return _lerp(r0, r1, max(0.0, (z - z0) / (z1 - z0)))
        return sections[-1][3]
    rb = sections[0][2]
    b.box(-rb - 0.9, -rb - 0.9, -0.4, rb + 0.9, rb + 0.9, 0.2, 'Beton', skip_bottom=False)
    if anchor:   # kołnierz kotwowy ze śrubami
        b.limb([0, 0, 0.2], [0, 0, 0.26], rb + 0.2, rb + 0.2, 24, 'Stal_Ocynk', 1.0, caps=True)
        for i in range(16):
            a = 2 * math.pi * i / 16
            c = np.array([(rb + 0.13) * math.cos(a), (rb + 0.13) * math.sin(a), 0.26])
            b.limb(c, c + [0, 0, 0.07], 0.02, 0.02, 6, 'Metal_Pipe', 1.0, caps=True)
    prev = None
    for z0, z1, r0, r1 in sections:
        if prev is not None and prev > r0 + 0.005:   # wyraźny „schodek” tam, gdzie cieńszy odcinek wchodzi w grubszy
            b.limb([0, 0, z0], [0, 0, z0 + 0.10], prev, r0, 24, mat, 1.0)
        b.limb([0, 0, z0], [0, 0, z1], r0, r1, 24, mat, 2.0)
        prev = r1
    for z in joints:
        b.limb([0, 0, z - 0.06], [0, 0, z + 0.06], rad(z) + 0.05, rad(z) + 0.05, 24, 'Stal_Ocynk', 1.0, caps=True)
    top = sections[-1][1]
    b.limb([0, 0, top], [0, 0, top + 0.04], sections[-1][3] + 0.03, sections[-1][3] + 0.03, 20, 'Stal_Ocynk', 1.0, caps=True)
    # drabina: pionowo obok trzonu, wsporniki co 1,8 m, szyna asekuracyjna pośrodku, obok wiązka kabli w uchwytach
    lx = rb + 0.24
    for sy in (-0.2, 0.2):
        b.limb([lx, sy, 0.4], [lx, sy, H + 1.2], 0.02, 0.02, 4, 'Stal_Ocynk', 1.0)
    b.limb([lx, 0.0, 0.4], [lx, 0.0, H + 1.2], 0.014, 0.014, 4, 'Metal_Pipe', 1.0)
    for z in np.arange(0.6, H + 1.1, 0.3):
        b.limb([lx, -0.2, z], [lx, 0.2, z], 0.011, 0.011, 3, 'Stal_Ocynk', 1.0)
    for z in np.arange(1.2, H, 1.8):
        for sy in (-0.2, 0.2):
            b.limb([lx, sy, z], [rad(z) * 0.95, sy * 0.6, z], 0.016, 0.016, 4, 'Stal_Ocynk', 1.0)
        b.limb([lx - 0.03, 0.24, z], [lx - 0.03, 0.46, z], 0.014, 0.014, 4, 'Stal_Ocynk', 1.0)   # uchwyt wiązki
    ty = 0.35
    # podest i kosz
    grate_ring(b, H, rad(H) + 0.02, R)
    levels = (0.0, 1.1, Hcrown)
    for dz in levels:
        ring(b, (0, 0), H + dz, R, 0.03)
    nv = 12
    for i in range(nv):
        a = 2 * math.pi * (i + 0.5) / nv
        d = np.array([math.cos(a), math.sin(a), 0.0])
        b.limb(d * R + [0, 0, H], d * R + [0, 0, H + (Hcrown if i % 2 == 0 else 1.1)], 0.022, 0.022, 5, 'Stal_Ocynk', 1.0)
        if i % 2 == 0:
            b.limb(d * rad(H - 0.9) + [0, 0, H - 0.9], d * R + [0, 0, H - 0.05], 0.03, 0.03, 5, 'Stal_Ocynk', 1.0)      # zastrzał pod podestem
            if top > H + Hcrown - 0.4:
                b.limb(d * rad(H + Hcrown) + [0, 0, min(top - 0.05, H + Hcrown)], d * R + [0, 0, H + Hcrown], 0.022, 0.022, 5, 'Stal_Ocynk', 1.0)
    # pierścienie niżej: radiolinie i kosze innych operatorów
    for z in tenant_z:
        for dz in (0.0, 1.5):
            ring(b, (0, 0), z + dz, rad(z) + 0.42, 0.026, seg=16)
            for i in range(3):
                a = 2 * math.pi * i / 3 + math.pi / 6
                d = np.array([math.cos(a), math.sin(a), 0.0])
                b.limb(d * rad(z) * 0.95 + [0, 0, z + dz], d * (rad(z) + 0.42) + [0, 0, z + dz], 0.024, 0.024, 5, 'Stal_Ocynk', 1.0)
    poly = [np.array([R * math.cos(2 * math.pi * i / 16), R * math.sin(2 * math.pi * i / 16), H]) for i in range(16)]

    def pipe_pos(k, second):
        a = 2 * math.pi * k / 3 + math.pi / 2 + (0.52 if second else 0.0)
        d = np.array([math.cos(a), math.sin(a)])
        return d * (R + 0.03 + PIPE_RAD + 0.03), d

    info = {}
    tray = lambda z: np.array([lx - 0.06, ty, z])
    tower_top_kit(b, poly, H, 0.0, info, tray, pipe_pos=pipe_pos, arm=lambda P, o, zz: o * (R + 0.02), arm_z=(0.0, 1.1, Hcrown))
    b.limb(tray(0.4), tray(H - 0.25), 0.03, 0.03, 5, 'Kabel', 1.0)
    # iglica, igły przeciw ptakom na obręczy, lampy
    b.limb([0, 0, top], [0, 0, top + rod], 0.02, 0.006, 5, 'Stal_Ocynk', 1.0)
    if spikes:
        for i in range(10):
            a = 2 * math.pi * i / 10 + 0.2
            d = np.array([math.cos(a), math.sin(a), 0.0])
            b.limb(d * R + [0, 0, H + Hcrown], d * (R + (0.45 if i % 3 == 0 else 0.12)) + [0, 0, H + Hcrown + 0.95], 0.006, 0.002, 3, 'Stal_Ocynk', 1.0)
    b.limb([0.12, 0, top], [0.12, 0, top + 0.2], 0.05, 0.05, 8, 'Lampa_Przeszk', 1.0, caps=True)
    PROTOS[name] = b.finish()
    q = R * 0.80
    info.update(platform=[[-q, -q, float(H)], [q, -q, float(H)], [q, q, float(H)], [-q, q, float(H)]],
                height=float(H), legR=float(min(rb, 0.45)), legs=1, ladder=[float(lx), 0.0], ladderDir=[0.0, 1.0],
                ladder_bottom=[float(rb + 0.75), 0.0, 0.0], ladder_top=[float(lx + 0.25), 0.0, float(H)],
                tray_bottom=[float(v) for v in tray(2.43)], tray_top=[float(v) for v in tray(H - 0.22)],
                tenant_z=[float(z) for z in tenant_z], tenant_ring=0.42,
                prof=[[float(z), float(rad(z))] for z in np.linspace(0, H, 12)])
    TOWER_INFO[name] = info


# słup rurowy jak na zdjęciu gracza: jasnoszary, trzy odcinki coraz cieńsze ku górze, okrągły kosz, pierścień z radiolinią niżej
shaft_tower('tower_tube36', 32.0, [(0.2, 12.0, 0.56, 0.54), (12.0, 23.0, 0.45, 0.43), (23.0, 34.2, 0.35, 0.33)], 'Farba_Slup', 1.65, 2.3,
            spikes=True, tenant_z=(26.0,))
# wieża strunobetonowa: gładki stożek z betonu wirowanego skręcany kołnierzami, stalowy kosz i wysoka iglica
shaft_tower('tower_beton42', 38.0, [(0.0, 41.0, 0.78, 0.33)], 'Beton_Wir', 1.75, 2.6, joints=(14.0, 27.0), rod=3.4, tenant_z=(32.0, 27.6), anchor=False)


def slim_tower(name, legs, H, Htop, base_w, top_w, taper_h, painted, tenant_z, rests=()):
    """Smukła kratownica z rur (typowa wieża operatora infrastruktury): bez dużego pomostu; na nogach wysięgniki z dwóch
    poziomych rur, na ich końcach pionowe rury z antenami, za antenami radia, pod nimi pętle jumperów. Kolejni operatorzy
    mają takie same zestawy kilka metrów niżej. Drabina i koryto wewnątrz, małe podesty spoczynkowe."""
    b = B(name, TOWER_MATS)
    a0 = math.pi / 4 if legs == 4 else math.pi / 2
    sn = math.sin(math.pi / legs)

    def width(z):
        return _lerp(base_w, top_w, min(z / taper_h, 1.0))

    def leg(i, z):
        r = width(z) / (2 * sn)
        a = 2 * math.pi * i / legs + a0
        return np.array([r * math.cos(a), r * math.sin(a), z])
    zs = [0.0]
    while zs[-1] < Htop - 0.4:
        zs.append(min(Htop, zs[-1] + width(zs[-1]) * _lerp(1.15, 1.35, zs[-1] / Htop)))
    zs[-1] = Htop

    def paint(z):
        return 'Stal_Ocynk' if not painted else ('Farba_Czerwona' if int(min(z / Htop, 0.9999) * 7) % 2 == 0 else 'Farba_Biala')
    for i in range(legs):
        c = leg(i, 0.0)
        b.limb([c[0], c[1], -0.4], [c[0], c[1], 0.3], 0.45, 0.45, 12, 'Beton', 1.0, caps=True)     # okrągła głowica pala
        b.limb([c[0], c[1], 0.3], [c[0], c[1], 0.34], 0.22, 0.22, 10, 'Stal_Ocynk', 1.0, caps=True)
    for k in range(len(zs) - 1):
        z0, z1 = zs[k], zs[k + 1]
        zm = (z0 + z1) / 2
        m = paint(zm)
        rl = _lerp(0.09, 0.045, zm / Htop)
        for i in range(legs):
            j = (i + 1) % legs
            b.limb(leg(i, z0), leg(i, z1), rl, rl, 7, m, 1.0)
            if k % 3 == 0 and k:
                c = leg(i, z0)
                b.limb(c - [0, 0, 0.04], c + [0, 0, 0.04], rl + 0.035, rl + 0.035, 7, 'Stal_Ocynk', 1.0)
            rb = max(rl * 0.45, 0.02)
            if (k + i) % 2 == 0:   # krzyżulce „zygzak” + X w co drugim polu, jak w prawdziwych kratownicach rurowych
                b.limb(leg(i, z0), leg(j, z1), rb, rb, 4, m, 1.0)
            else:
                b.limb(leg(j, z0), leg(i, z1), rb, rb, 4, m, 1.0)
            if zm < taper_h * 0.6:
                b.limb(leg(j if (k + i) % 2 == 0 else i, z0), leg(i if (k + i) % 2 == 0 else j, z1), rb, rb, 4, m, 1.0)
            b.limb(leg(i, z1), leg(j, z1), rb * 0.9, rb * 0.9, 4, m, 1.0)
    # podesty: roboczy (wystaje poza nogi) i małe spoczynkowe
    def tri(zp, w):
        r = w / (2 * sn)
        return [np.array([r * math.cos(2 * math.pi * i / legs + a0), r * math.sin(2 * math.pi * i / legs + a0), zp]) for i in range(legs)]
    for zp, w, rail in [(z, width(z) * 0.98, False) for z in rests] + [(H, 2.6 if legs == 3 else 2.2, True)]:
        pts = tri(zp, w)
        b.bm.faces.new([b.bm.verts.new(tuple(p)) for p in pts]).material_index = b.mi['Krata']
        b.bm.faces.new([b.bm.verts.new(tuple(p - [0, 0, 0.05])) for p in reversed(pts)]).material_index = b.mi['Krata']
        for i in range(legs):
            p, q = pts[i], pts[(i + 1) % legs]
            b.limb(p - [0, 0, 0.05], q - [0, 0, 0.05], 0.03, 0.03, 4, 'Stal_Ocynk', 1.0)
            if rail:
                for hh in (0.55, 1.1):
                    b.limb(p + [0, 0, hh], q + [0, 0, hh], 0.02, 0.02, 4, 'Stal_Ocynk', 1.0)
                b.limb(p, p + [0, 0, 1.1], 0.024, 0.024, 4, 'Stal_Ocynk', 1.0)
                b.limb(p - [0, 0, 0.05], leg(i, zp - 0.9), 0.028, 0.028, 4, 'Stal_Ocynk', 1.0)
    top_poly = tri(H, 2.6 if legs == 3 else 2.2)
    # drabina i koryto w środku trzonu, równolegle do osi ściany 0–1 (pionowo)
    def mid(z, off):
        a, c = leg(0, H), leg(1, H)
        m_ = (a + c) / 2
        n = np.array([m_[0], m_[1], 0.0]) / np.linalg.norm(m_[:2])
        t = np.array([c[0] - a[0], c[1] - a[1], 0.0])
        t /= np.linalg.norm(t)
        d = np.linalg.norm(m_[:2]) - off
        return np.array([n[0] * d, n[1] * d, z]), t
    for side in (-0.2, 0.2):
        p, t = mid(0.3, 0.12)
        q, _ = mid(H + 1.0, 0.12)
        b.limb(p + t * side, q + t * side, 0.02, 0.02, 4, 'Stal_Ocynk', 1.0)
    for z in np.arange(0.6, H + 0.9, 0.3):
        p, t = mid(z, 0.12)
        b.limb(p - t * 0.2, p + t * 0.2, 0.011, 0.011, 3, 'Stal_Ocynk', 1.0)
    for z in np.arange(2.0, H, 2.4):   # wsporniki drabiny do ściany kratownicy
        p, t = mid(z, 0.12)
        n = np.array([p[0], p[1], 0.0]) / max(np.linalg.norm(p[:2]), 1e-6)
        f = (leg(0, z) + leg(1, z)) / 2
        b.limb(p, f, 0.016, 0.016, 4, 'Stal_Ocynk', 1.0)
    tray = lambda z: mid(z, 0.12)[0] + mid(z, 0.12)[1] * 0.36
    b.limb(tray(0.4), tray(H - 0.25), 0.06, 0.06, 4, 'Krata', 1.0)
    b.limb(tray(0.4), tray(H - 0.25), 0.032, 0.032, 5, 'Kabel', 1.0)

    # wysięgniki: rura pionowa trzymana dwiema poziomymi rurami od nogi; druga rura sektora obok, na wspólnej poprzeczce
    def nearest_leg(a, z):
        return min((leg(i, z) for i in range(legs)), key=lambda c: abs((math.atan2(c[1], c[0]) - a + math.pi) % (2 * math.pi) - math.pi))

    def pipe_pos(k, second):
        a = 2 * math.pi * k / 3 + math.pi / 2
        c = nearest_leg(a, H + 1.0)
        la = math.atan2(c[1], c[0])
        d = np.array([math.cos(la), math.sin(la)])
        t = np.array([-d[1], d[0]])
        P = d * (np.linalg.norm(tri(H, 2.6 if legs == 3 else 2.2)[0][:2]) + 0.32)
        return P + (t * 0.75 if second else 0.0) , np.array([math.cos(a), math.sin(a)])

    def arm(P, out, zz):
        c = nearest_leg(math.atan2(P[1], P[0]), zz)
        return c[:2]
    info = {}
    lc, lt = mid(0.3, 0.12)
    tower_top_kit(b, top_poly, H, math.atan2(lc[1], lc[0]), info, tray, pipe_pos=pipe_pos, arm=arm, arm_z=(0.25, 2.2))
    b.limb([0, 0, Htop], [0, 0, Htop + 2.4], 0.02, 0.006, 5, 'Stal_Ocynk', 1.0)
    for i in range(legs):
        b.limb(leg(i, Htop), [0, 0, Htop + 0.05], 0.025, 0.025, 4, 'Stal_Ocynk', 1.0)
        if painted:
            c = leg(i, Htop) + [0, 0, 0.02]
            b.limb(c, c + [0, 0, 0.18], 0.055, 0.055, 8, 'Lampa_Przeszk', 1.0, caps=True)
    PROTOS[name] = b.finish()
    cl = lambda z: [float(v) for v in mid(z, 0.55)[0][:2]]
    info.update(height=float(Htop), legR=float(width(0) / (2 * sn)), legs=legs, ladder=[float(v) for v in lc[:2]], ladderDir=[float(v) for v in lt[:2]],
                ladder_bottom=cl(0.0) + [0.0], ladder_top=cl(H) + [float(H)],
                tray_bottom=[float(v) for v in tray(2.43)[:2]] + [2.43], tray_top=[float(v) for v in tray(H - 0.22)[:2]] + [float(H - 0.22)],
                tenant_z=[float(z) for z in tenant_z],
                prof=[[float(z), float(np.linalg.norm(leg(0, z)[:2]))] for z in np.linspace(0, H, 16)])
    TOWER_INFO[name] = info


slim_tower('tower_slim45', 3, 41.0, 44.0, 4.4, 1.35, 30.0, False, (34.0, 28.0), rests=(14.0, 25.0))     # ocynkowana, trójnożna
slim_tower('tower_slim54', 4, 50.0, 53.0, 5.0, 1.3, 36.0, True, (43.0, 37.0, 31.0), rests=(16.0, 26.0))  # czworoboczna, biało-czerwona

build_monopole('tower_monopole30', 30.0, 0.62, 0.26)


# ------------------------------------------------------------------ stacja dachowa na bloku (model 'block': dach 45,6 × 11,6 m na 15,9 m)
ROOF_Z = 15.9
ROOF_HX, ROOF_HY = 22.8, 5.8


def build_roof_kit(name):
    """pełna stacja na dachu bloku: 3 podwójne maszty sektorowe na ramach balastowych, maszt radiolinii, balustrada,
    drabina z koszem na tylnej ścianie (+Y), wysięgnik wciągarki, koryta kablowe, bębny z kablami, licznik.
    Początek układu: środek dachu na jego poziomie (z = 0); ziemia pod blokiem z = −15,9."""
    b = B(name, ['Stal_Ocynk', 'Beton', 'Metal_Pipe', 'Kabel', 'Krata', 'Farba_Zolta', 'Wood_Drum', 'Swiatlowod', 'Torba', 'Bialy_Plastik'])
    HX, HY = ROOF_HX, ROOF_HY
    LAD_X = 19.0
    # balustrada 1,1 m przy krawędziach (przerwa przy wyjściu z drabiny)
    e = 0.15
    corners = [(-HX + e, -HY + e), (HX - e, -HY + e), (HX - e, HY - e), (-HX + e, HY - e)]
    for i in range(4):
        a, c = np.array(corners[i]), np.array(corners[(i + 1) % 4])
        L = np.linalg.norm(c - a)
        n = max(2, int(L / 2.4))
        u = (c - a) / L
        for k in range(n + 1):
            q = a + u * (L * k / n)
            if i == 2 and abs(q[0] - LAD_X) < 0.7:
                continue
            b.limb((q[0], q[1], 0.0), (q[0], q[1], 1.1), 0.022, 0.022, 6, 'Stal_Ocynk', 1.0)
        for zz in (0.55, 1.1):
            if i == 2:   # tylna krawędź: dwa odcinki, przerwa na drabinę
                b.limb((a[0], a[1], zz), (LAD_X + 0.7, a[1], zz), 0.02, 0.02, 6, 'Stal_Ocynk', 1.0)
                b.limb((LAD_X - 0.7, c[1], zz), (c[0], c[1], zz), 0.02, 0.02, 6, 'Stal_Ocynk', 1.0)
            else:
                b.limb((a[0], a[1], zz), (c[0], c[1], zz), 0.02, 0.02, 6, 'Stal_Ocynk', 1.0)
    # drabina na tylnej ścianie (+Y) z koszem ochronnym
    yl = 6.25
    for sx in (-0.25, 0.25):
        b.limb((LAD_X + sx, yl, -ROOF_Z), (LAD_X + sx, yl, 1.1), 0.025, 0.025, 6, 'Stal_Ocynk', 1.0)
    z = -ROOF_Z + 0.3
    while z < 0.9:
        b.limb((LAD_X - 0.25, yl, z), (LAD_X + 0.25, yl, z), 0.014, 0.014, 6, 'Stal_Ocynk', 1.0)
        z += 0.3
    for k in range(int((ROOF_Z - 2.5) / 0.9) + 2):
        zz = -ROOF_Z + 2.5 + k * 0.9
        if zz > 1.0:
            break
        pts = [(LAD_X + 0.38 * math.cos(t), yl + 0.38 * math.sin(t), zz) for t in np.linspace(0, math.pi, 9)]
        for p0, p1 in zip(pts[:-1], pts[1:]):
            b.limb(p0, p1, 0.012, 0.012, 4, 'Stal_Ocynk', 1.0)
    for t in (0.3, 1.57, 2.84):   # pręty kosza
        b.limb((LAD_X + 0.38 * math.cos(t), yl + 0.38 * math.sin(t), -ROOF_Z + 2.5), (LAD_X + 0.38 * math.cos(t), yl + 0.38 * math.sin(t), 1.0),
               0.01, 0.01, 4, 'Stal_Ocynk', 1.0)
    # maszty sektorowe jak na typowych blokach: rury antenowe przykręcone wspornikami do attyki, tuż za krawędzią dachu
    # (anteny nad krawędzią, monter sięga z dachu zza balustrady); w sektorze dwie rury obok siebie
    SECT = [((0.0, -6.35), -math.pi / 2), ((-23.45, 0.6), math.pi), ((23.45, -1.2), 0.0)]
    slots, routes, pipes = [], [], []
    for k, (base, a) in enumerate(SECT):
        out = np.array([math.cos(a), math.sin(a)])
        tg = np.array([-out[1], out[0]])
        bc = np.array(base)
        P = [bc - tg * 0.375, bc + tg * 0.375]
        for Pp in P:
            b.limb((Pp[0], Pp[1], -1.3), (Pp[0], Pp[1], 3.0), PIPE_RAD, PIPE_RAD, 12, 'Stal_Ocynk', 1.0, caps=True)
            b.limb((Pp[0], Pp[1], 3.0), (Pp[0], Pp[1], 3.03), PIPE_RAD + 0.004, PIPE_RAD + 0.004, 12, 'Kabel', 1.0, caps=True)
            wall = Pp - out * 0.32   # lico ściany / attyki
            for zz in (-1.0, -0.3):   # wsporniki kotwione w ścianie pod krawędzią dachu
                b.box(wall[0] - 0.06 * abs(tg[0]) - 0.02 * abs(out[0]), wall[1] - 0.06 * abs(tg[1]) - 0.02 * abs(out[1]), zz - 0.08,
                      wall[0] + 0.06 * abs(tg[0]) + 0.02 * abs(out[0]), wall[1] + 0.06 * abs(tg[1]) + 0.02 * abs(out[1]), zz + 0.08, 'Stal_Ocynk',
                      skip_bottom=False)
                b.limb((wall[0], wall[1], zz), (Pp[0] - out[0] * PIPE_RAD, Pp[1] - out[1] * PIPE_RAD, zz), 0.025, 0.025, 6, 'Stal_Ocynk', 1.0)
                clamp_on_pipe(b, Pp, zz, out)
            inner = Pp - out * 0.75   # trzeci wspornik: do słupka balustrady na dachu
            b.limb((inner[0], inner[1], 0.0), (inner[0], inner[1], 1.0), 0.03, 0.03, 6, 'Stal_Ocynk', 1.0)
            b.limb((inner[0], inner[1], 1.0), (Pp[0] - out[0] * PIPE_RAD, Pp[1] - out[1] * PIPE_RAD, 1.0), 0.022, 0.022, 6, 'Stal_Ocynk', 1.0)
            clamp_on_pipe(b, Pp, 1.0, out)
        rot = a + math.pi / 2
        P1, P2 = P
        slots.append(dict(id='sec%d_ant' % k, accepts='antenna', sector=k, rot=float(rot), origin=[float(P1[0]), float(P1[1]), 1.40]))
        slots.append(dict(id='sec%d_rru' % k, accepts='rru', sector=k, rot=float(rot), origin=[float(P1[0]), float(P1[1]), 0.45]))
        slots.append(dict(id='sec%d_rru2' % k, accepts='rru', sector=k, rot=float(rot + math.pi), origin=[float(P1[0]), float(P1[1]), 0.45]))
        slots.append(dict(id='sec%d_ant2' % k, accepts='antenna', sector=k, rot=float(rot), origin=[float(P2[0]), float(P2[1]), 1.40]))
        slots.append(dict(id='sec%d_rru3' % k, accepts='rru', sector=k, rot=float(rot), origin=[float(P2[0]), float(P2[1]), 0.45]))
        slots.append(dict(id='sec%d_rru4' % k, accepts='rru', sector=k, rot=float(rot + math.pi), origin=[float(P2[0]), float(P2[1]), 0.45]))
        pipes.append((float(P1[0]), float(P1[1])))
        bb = bc - out * 0.9
        routes.append([[float(bb[0]), float(bb[1]), 0.25], [float(P1[0] - out[0] * 0.25), float(P1[1] - out[1] * 0.25), 0.35]])
    # maszt radiolinii na środku dachu: rura na płaskim stojaku balastowym (płyty betonowe), cztery krótkie zastrzały
    b.box(-0.8, -0.8, 0.0, 0.8, 0.8, 0.06, 'Stal_Ocynk', skip_bottom=False)
    for cx in (-0.5, 0.5):
        for cy in (-0.5, 0.5):
            b.box(cx - 0.28, cy - 0.28, 0.06, cx + 0.28, cy + 0.28, 0.16, 'Beton', skip_bottom=False)
    b.limb((0, 0, 0.0), (0, 0, 3.6), 0.06, 0.06, 12, 'Stal_Ocynk', 1.0, caps=True)
    for t in (0.0, 1.571, 3.142, 4.712):
        b.limb((0.75 * math.cos(t), 0.75 * math.sin(t), 0.06), (0.06 * math.cos(t), 0.06 * math.sin(t), 1.1), 0.018, 0.018, 6, 'Stal_Ocynk', 1.0)
    # szafa (stawia ją gra) + bębny i koryta kablowe
    CAB = (-12.0, 3.2)
    drums = {}
    for key, (yy, r_, mat_) in {'drum_fiber': (3.8, 0.35, 'Swiatlowod'), 'drum_dc': (2.5, 0.45, 'Kabel'), 'drum_ac': (1.2, 0.45, 'Kabel')}.items():
        u_, v_ = -17.0, yy
        b.limb((u_ - 0.28, v_, r_), (u_ - 0.22, v_, r_), r_, r_, 16, 'Wood_Drum', 1.0, caps=True)
        b.limb((u_ + 0.22, v_, r_), (u_ + 0.28, v_, r_), r_, r_, 16, 'Wood_Drum', 1.0, caps=True)
        b.limb((u_ - 0.23, v_, r_), (u_ + 0.23, v_, r_), r_ * 0.7, r_ * 0.7, 14, mat_, 1.0, caps=True)
        drums[key] = [float(u_), float(v_), float(r_)]
    TB, TT = (-11.0, 2.45), (0.0, 1.2)
    tray = [TB, TT]
    def tray_seg(a, c):
        a, c = np.array(a), np.array(c)
        d = c - a
        L = np.linalg.norm(d)
        if L < 1e-3:
            return
        n = np.array([-d[1], d[0]]) / L
        for s_ in (-0.08, 0.08):
            b.limb((a[0] + n[0] * s_, a[1] + n[1] * s_, 0.22), (c[0] + n[0] * s_, c[1] + n[1] * s_, 0.22), 0.012, 0.012, 4, 'Krata', 1.0)
        for f in np.arange(0.0, 1.0, 0.4 / L):
            q = a + d * f
            b.limb((q[0] - n[0] * 0.08, q[1] - n[1] * 0.08, 0.21), (q[0] + n[0] * 0.08, q[1] + n[1] * 0.08, 0.21), 0.008, 0.008, 4, 'Krata', 1.0)
        for f in np.arange(0.0, 1.0, 3.0 / L):
            q = a + d * f
            b.box(q[0] - 0.07, q[1] - 0.07, 0.0, q[0] + 0.07, q[1] + 0.07, 0.2, 'Kabel', skip_bottom=False)   # gumowe podkładki pod koryto
    tray_seg(TB, TT)
    for r_ in routes:
        tray_seg(TT, r_[0][:2])
    # licznik / rozdzielnica przy wyjściu z drabiny
    MT = (16.5, 5.05)
    b.limb((MT[0], MT[1] + 0.12, 0.0), (MT[0], MT[1] + 0.12, 1.6), 0.04, 0.04, 6, 'Stal_Ocynk', 1.0)
    b.box(MT[0] - 0.25, MT[1] + 0.02, 0.9, MT[0] + 0.25, MT[1] + 0.09, 1.5, 'Bialy_Plastik', skip_bottom=False)
    # wysięgnik wciągarki nad tylną ścianą
    HXW = 8.0
    b.limb((HXW, HY - 0.15, 0.0), (HXW, HY - 0.15, 2.3), 0.035, 0.035, 8, 'Stal_Ocynk', 1.0)
    b.limb((HXW, HY - 0.15, 2.3), (HXW, 7.3, 2.3), 0.03, 0.03, 8, 'Stal_Ocynk', 1.0)
    b.limb((HXW, HY - 0.9, 0.1), (HXW, HY - 0.15, 1.6), 0.02, 0.02, 6, 'Stal_Ocynk', 1.0)
    b.limb((HXW - 0.025, 7.3, 2.18), (HXW + 0.025, 7.3, 2.18), 0.09, 0.09, 16, 'Metal_Pipe', 1.0, caps=True)
    b.box(HXW - 0.09, HY - 0.75, 0.75, HXW + 0.09, HY - 0.57, 0.95, 'Farba_Zolta')
    # torba z jumperami
    JB = (2.0, 2.6)
    b.box(JB[0] - 0.18, JB[1] - 0.12, 0.0, JB[0] + 0.18, JB[1] + 0.12, 0.3, 'Torba', skip_bottom=False)
    PROTOS[name] = b.finish()
    TOWER_INFO[name] = dict(
        height=3.6, mount=1.05, pipes=pipes, legR=0.3, legs=0, ladder=[LAD_X, yl], ladderDir=[0.0, -1.0],
        platform=[[-HX + 0.3, -HY + 0.3, 0.0], [HX - 0.3, -HY + 0.3, 0.0], [HX - 0.3, HY - 0.3, 0.0], [-HX + 0.3, HY - 0.3, 0.0]], platform_h=0.03,
        tower_slots=slots, sector_routes=routes,
        hoist=dict(top=[HXW, 7.3, 2.1], bottom=[HXW, 7.3, -ROOF_Z], winch=[HXW, HY - 0.66, 0.85]),
        jumper_source=[JB[0], JB[1], 0.2],
        ladder_bottom=[LAD_X, 6.9, -ROOF_Z], ladder_top=[LAD_X, 6.05, 0.0],
        tray_bottom=[TB[0], TB[1], 0.3], tray_top=[TT[0], TT[1], 0.3],
        yard=dict(size=46.0, cab=[CAB[0], CAB[1], 0.0], meter=[MT[0], MT[1], 1.05], meter_dir=[0.0, -1.0, 0.0], **drums))


build_roof_kit('tower_roof6')


# ------------------------------------------------------------------ plac stacji: ogrodzenie, żwir, szafa, licznik, most kablowy
M('Zwir_Plac', (0.47, 0.45, 0.42), rough=0.95)
SITE_MATS = ['Metal_Pipe', 'Stal_Ocynk', 'Zwir_Plac', 'Beton', 'Kabel', 'Krata', 'Szafa_Zewn', 'Serwer', 'Bialy_Plastik', 'Farba_Zolta',
             'Wood_Drum', 'Swiatlowod', 'CEE_Blue']


def build_site_fence(name, size, tray=(0.0, 0.0), tower=None):
    """kwadratowe ogrodzenie z siatki (słupki co ~2,5 m, druty, drut kolczasty na wysięgnikach), brama 4 m od frontu (−Y),
    plac ze żwiru (z fartuchem w dół – na nierównym terenie nie widać szczeliny), most kablowy szafa → wieża"""
    b = B(name, SITE_MATS)
    h = size / 2
    # płyta placu z nasypem: na zboczu plac stoi na wysokości najwyższego punktu terenu, skarpa schodzi 0,8 m na 1 m
    D_, F_ = 6.0, 6.0 * 1.25
    top_ = [b.bm.verts.new(p) for p in ((-h, -h, 0.06), (h, -h, 0.06), (h, h, 0.06), (-h, h, 0.06))]
    bot_ = [b.bm.verts.new(p) for p in ((-h - F_, -h - F_, -D_), (h + F_, -h - F_, -D_), (h + F_, h + F_, -D_), (-h - F_, h + F_, -D_))]
    b.bm.faces.new(top_).material_index = b.mi['Zwir_Plac']
    for i_ in range(4):
        j_ = (i_ + 1) % 4
        b.bm.faces.new((bot_[i_], bot_[j_], top_[j_], top_[i_])).material_index = b.mi['Zwir_Plac']
    sides = [((-h, -h), (h, -h), True), ((h, -h), (h, h), False), ((h, h), (-h, h), False), ((-h, h), (-h, -h), False)]
    for pa, pb, gate in sides:
        pa, pb = np.array(pa, float), np.array(pb, float)
        L = np.linalg.norm(pb - pa)
        d = (pb - pa) / L
        out = np.array([d[1], -d[0]])
        g0, g1 = (L / 2 - 2.0, L / 2 + 2.0) if gate else (-1, -1)
        n = max(1, int(L / 2.5))
        for k in range(n + 1):
            t = k * L / n
            if g0 < t < g1:
                continue
            q = pa + d * t
            b.limb((q[0], q[1], -0.3), (q[0], q[1], 2.05), 0.038, 0.038, 6, 'Stal_Ocynk', 1.0)
            o = q + out * 0.32
            b.limb((q[0], q[1], 2.0), (o[0], o[1], 2.35), 0.018, 0.018, 4, 'Stal_Ocynk', 1.0)   # wysięgnik drutu kolczastego
        segs = [(0, L)] if not gate else [(0, g0), (g1, L)]
        for s0, s1 in segs:
            a0, a1 = pa + d * s0, pa + d * s1
            for zz in (0.1, 0.55, 1.0, 1.45, 1.9):
                b.limb((a0[0], a0[1], zz), (a1[0], a1[1], zz), 0.008, 0.008, 4, 'Metal_Pipe', 1.0)
            b.limb((a0[0], a0[1], 2.0), (a1[0], a1[1], 2.0), 0.022, 0.022, 6, 'Stal_Ocynk', 1.0)   # rura górna
            for k in range(-5, int((s1 - s0) / 0.3) + 1):   # siatka: ukośne druty w obie strony (oczka ~30 cm)
                for dirn in (1, -1):
                    t0 = s0 + k * 0.3
                    t1 = t0 + 1.8 * dirn
                    ta, tb = max(min(t0, s1), s0), max(min(t1, s1), s0)
                    if abs(tb - ta) < 0.05:
                        continue
                    za = 0.1 + (ta - t0) / (t1 - t0) * 1.8
                    zb = 0.1 + (tb - t0) / (t1 - t0) * 1.8
                    p0, p1 = pa + d * ta, pa + d * tb
                    b.limb((p0[0], p0[1], za), (p1[0], p1[1], zb), 0.005, 0.005, 3, 'Metal_Pipe', 1.0)
            for zz, oo in ((2.12, 0.1), (2.22, 0.2), (2.32, 0.3)):
                q0, q1 = a0 + out * oo, a1 + out * oo
                b.limb((q0[0], q0[1], zz), (q1[0], q1[1], zz), 0.006, 0.006, 3, 'Kabel', 1.0)
        if gate:   # słupy bramy (skrzydła to osobny model – otwierają się w grze)
            for side_ in (-1, 1):
                c0 = pa + d * (L / 2 + side_ * 2.06)
                b.limb((c0[0], c0[1], -0.3), (c0[0], c0[1], 2.15), 0.055, 0.055, 8, 'Stal_Ocynk', 1.0)
                b.limb((c0[0], c0[1], 2.15), (c0[0], c0[1], 2.2), 0.065, 0.065, 8, 'Stal_Ocynk', 1.0, caps=True)
            m_ = pa + d * (L / 2 - 3.2)
            b.box(m_[0] - 0.25, m_[1] - 0.05, 1.1, m_[0] + 0.25, m_[1] - 0.03, 1.45, 'Farba_Zolta')   # tabliczka ostrzegawcza
    # most kablowy szafa -> wieża (na słupkach, 2,4 m)
    cx, cy = h - 1.9, -h + 2.4
    tx, ty = tray[0], tray[1]
    b.limb((cx, cy + 0.6, 2.4), (tx, ty, 2.4), 0.07, 0.07, 4, 'Krata', 1.0)
    for t in (0.0, 0.5):
        q = (cx + (tx - cx) * t, cy + 0.6 + (ty - cy - 0.6) * t)
        b.limb((q[0], q[1], -0.2), (q[0], q[1], 2.38), 0.035, 0.035, 6, 'Stal_Ocynk', 1.0)
    # bębny: światłowód CPRI, kabel DC −48 V, przewód 230 V z wtyczką CEE (do licznika)
    drums = {}
    for key, (yy, r_, mat_) in {'drum_fiber': (2.0, 0.35, 'Swiatlowod'), 'drum_dc': (3.3, 0.45, 'Kabel'), 'drum_ac': (4.7, 0.45, 'Kabel')}.items():
        u_, v_ = -h + 1.8, -h + yy
        b.limb((u_ - 0.28, v_, r_), (u_ - 0.22, v_, r_), r_, r_, 16, 'Wood_Drum', 1.0, caps=True)
        b.limb((u_ + 0.22, v_, r_), (u_ + 0.28, v_, r_), r_, r_, 16, 'Wood_Drum', 1.0, caps=True)
        b.limb((u_ - 0.23, v_, r_), (u_ + 0.23, v_, r_), r_ * 0.7, r_ * 0.7, 14, mat_, 1.0, caps=True)
        drums[key] = [float(u_), float(v_), float(r_)]
    if tower:
        TOWER_INFO[tower]['yard'] = dict(size=float(size), cab=[float(cx), float(cy), 0.0], meter=[-2.8, float(-h + 0.47), 1.05],
                                         meter_dir=[0.0, 1.0, 0.0], **drums)
    # licznik energii na słupku przy bramie
    b.limb((-2.8, -h + 0.5, -0.2), (-2.8, -h + 0.5, 1.6), 0.04, 0.04, 6, 'Stal_Ocynk', 1.0)
    b.box(-3.05, -h + 0.38, 0.9, -2.55, -h + 0.45, 1.5, 'Bialy_Plastik', skip_bottom=False)
    for sx_, sz_ in ((-2.8, 1.05), (-2.95, 1.28), (-2.65, 1.28)):   # gniazda siłowe CEE: prostownik 1, 2, 3
        b.box(sx_ - 0.055, -h + 0.45, sz_ - 0.055, sx_ + 0.055, -h + 0.49, sz_ + 0.055, 'CEE_Blue', skip_bottom=False)
    PROTOS[name] = b.finish()


def build_gate_leaf(name):
    """skrzydło bramy placu stacji: zawias w początku układu, skrzydło wzdłuż +X (1,97 m), rama z rur i pręty"""
    b = B(name, SITE_MATS)
    Lg = 1.97
    for zz in (0.12, 1.0, 1.9):
        b.limb((0.03, 0.0, zz), (Lg, 0.0, zz), 0.022, 0.022, 6, 'Stal_Ocynk', 1.0)
    for xx in (0.04, Lg):
        b.limb((xx, 0.0, 0.12), (xx, 0.0, 1.9), 0.024, 0.024, 6, 'Stal_Ocynk', 1.0)
    for k in range(9):
        xx = 0.04 + (Lg - 0.04) * (k + 0.5) / 9
        b.limb((xx, 0.0, 0.12), (xx, 0.0, 1.9), 0.007, 0.007, 4, 'Metal_Pipe', 1.0)
    for zz in (0.4, 1.6):   # zawiasy
        b.limb((-0.02, 0.0, zz), (0.06, 0.0, zz), 0.03, 0.03, 6, 'Metal_Pipe', 1.0, caps=True)
    b.box(Lg - 0.12, -0.05, 0.95, Lg - 0.02, 0.05, 1.12, 'Kabel', skip_bottom=False)   # zamek z kłódką
    PROTOS[name] = b.finish()


def build_site_cabinet(name):
    """zamknięta szafa telekomunikacyjna zewnętrzna (BBU, prostownik, akumulatory) z klimatyzatorem – front −Y"""
    b = B(name, SITE_MATS)
    W, D, H_ = 1.3, 0.8, 1.95
    b.box(-W / 2 - 0.2, -D / 2 - 0.3, -0.5, W / 2 + 0.2, D / 2 + 0.2, 0.2, 'Beton', skip_bottom=False)   # cokół
    b.box(-W / 2, -D / 2, 0.2, W / 2, D / 2, H_, 'Szafa_Zewn', skip_bottom=False)
    b.box(-W / 2 - 0.03, -D / 2 - 0.03, H_, W / 2 + 0.03, D / 2 + 0.03, H_ + 0.06, 'Szafa_Zewn', skip_bottom=False)
    b.box(-0.003, -D / 2 - 0.006, 0.25, 0.003, -D / 2, H_ - 0.05, 'Kabel')                       # szczelina drzwi
    for sx in (-0.08, 0.08):
        b.box(sx - 0.015, -D / 2 - 0.03, 1.0, sx + 0.015, -D / 2, 1.2, 'Metal_Pipe')              # klamki
    for zz in (0.45, 1.55):
        for sx in (-0.4, 0.4):
            b.box(sx - 0.18, -D / 2 - 0.01, zz, sx + 0.18, -D / 2, zz + 0.14, 'Serwer')           # żaluzje
    b.box(W / 2, -0.3, 0.9, W / 2 + 0.28, 0.3, 1.6, 'Bialy_Plastik', skip_bottom=False)          # klimatyzator na boku
    for k in range(6):
        b.box(W / 2 + 0.281, -0.25 + k * 0.09, 1.0, W / 2 + 0.29, -0.21 + k * 0.09, 1.5, 'Serwer')
    b.box(-0.15, -D / 2 - 0.008, 1.62, 0.15, -D / 2, 1.78, 'Farba_Zolta')                         # znak „wysokie napięcie”
    PROTOS[name] = b.finish()


SITE_FENCE = {'tower_lattice62': 16.0, 'tower_lattice40': 12.0, 'tower_lattice30': 11.0, 'tower_monopole30': 9.0, 'tower_lattice80': 18.0,
              'tower_beton42': 10.0, 'tower_tube36': 13.0, 'tower_slim45': 14.0, 'tower_slim54': 15.0}
for _t, _s in SITE_FENCE.items():
    build_site_fence('site_fence_%d' % int(_s), _s, TOWER_INFO[_t]['tray_bottom'][:2], _t)
build_site_cabinet('site_cabinet')


def build_tenant_gear():
    """osprzęt operatora wchodzącego na cudzą wieżę: rura z obejmami na dwóch wysięgnikach, odcinek korytka, słupek mostka,
    nowsza stacja – dwie smukłe szafki na stalowej ramie z daszkiem i skrzynką licznika"""
    b = B('mount_pipe', ['Stal_Ocynk', 'Metal_Pipe'])            # początek = dół rury
    b.limb((0, 0, 0), (0, 0, 2.6), PIPE_RAD, PIPE_RAD, 10, 'Stal_Ocynk', 1.0, caps=True)
    for z in (0.4, 1.9):
        for o in ((0.0, -1.0), (0.0, 1.0)):
            clamp_on_pipe(b, (0.0, 0.0), z, o)
        b.box(-0.06, -0.06, z - 0.05, 0.06, 0.06, z + 0.05, 'Stal_Ocynk', skip_bottom=False)
    PROTOS['mount_pipe'] = b.finish()
    b = B('cable_tray1', ['Krata', 'Stal_Ocynk', 'Kabel'])       # 1 m korytka wzdłuż -Y (silnik: +Z), skalowane na długość
    for sx in (-0.11, 0.11):
        b.box(sx - 0.008, -1.0, -0.03, sx + 0.008, 0.0, 0.03, 'Stal_Ocynk', skip_bottom=False)
    for k in range(4):
        y_ = -0.125 - k * 0.25
        b.box(-0.11, y_ - 0.012, -0.03, 0.11, y_ + 0.012, -0.02, 'Stal_Ocynk', skip_bottom=False)
    PROTOS['cable_tray1'] = b.finish()
    b = B('tray_post', ['Stal_Ocynk', 'Beton'])
    b.limb((0, 0, -0.2), (0, 0, 2.38), 0.032, 0.032, 6, 'Stal_Ocynk', 1.0)
    b.box(-0.16, -0.16, -0.1, 0.16, 0.16, 0.12, 'Beton')
    b.box(-0.16, -0.03, 2.33, 0.16, 0.03, 2.38, 'Stal_Ocynk', skip_bottom=False)
    PROTOS['tray_post'] = b.finish()
    b = B('site_cabinet_b', SITE_MATS)
    b.box(-0.95, -0.55, -0.5, 0.95, 0.55, 0.1, 'Beton', skip_bottom=False)
    for sx in (-0.85, 0.85):                                      # rama z kątownika
        for sy in (-0.4, 0.4):
            b.box(sx - 0.03, sy - 0.03, 0.1, sx + 0.03, sy + 0.03, 2.25, 'Stal_Ocynk')
    b.box(-0.95, -0.6, 2.25, 0.95, 0.55, 2.29, 'Stal_Ocynk', skip_bottom=False)
    for x0, w, h0, h1 in ((-0.78, 0.68, 0.35, 1.85), (0.02, 0.62, 0.35, 1.45)):
        b.box(x0, -0.32, h0, x0 + w, 0.32, h1, 'Szafa_Zewn', skip_bottom=False)
        b.box(x0 + 0.03, -0.335, h0 + 0.05, x0 + w - 0.03, -0.32, h1 - 0.05, 'Bialy_Plastik', skip_bottom=False)
        b.box(x0 + w - 0.1, -0.355, (h0 + h1) / 2 - 0.1, x0 + w - 0.07, -0.335, (h0 + h1) / 2 + 0.1, 'Metal_Pipe')
        for k in range(5):
            b.box(x0 + 0.1, -0.34, h0 + 0.12 + k * 0.05, x0 + w - 0.16, -0.334, h0 + 0.14 + k * 0.05, 'Serwer')
    b.box(0.1, -0.2, 1.55, 0.45, -0.02, 2.0, 'Bialy_Plastik', skip_bottom=False)      # skrzynka licznika
    b.box(-0.72, -0.342, 1.6, -0.55, -0.335, 1.72, 'Farba_Zolta')
    for sx in (-0.85, 0.85):
        b.box(sx - 0.03, -0.4, 0.3, sx + 0.03, 0.4, 0.35, 'Stal_Ocynk', skip_bottom=False)
    PROTOS['site_cabinet_b'] = b.finish()


build_tenant_gear()
build_gate_leaf('site_gate_leaf')


# ------------------------------------------------------------------ radiolinie (ODU + antena paraboliczna z osłoną)
RL_MATS = ['Talerz', 'ODU_Szary', 'RRU_Ciemny', 'RRU_Alu', 'Stal_Ocynk', 'Metal_Pipe', 'Faceplate', 'Kabel', 'Zlacze', 'Bialy_Plastik']


def dish(b, D, depth, y0, m_shell='Talerz', m_radome='Talerz', seg=40):
    """antena paraboliczna z płaską osłoną, oś = -Y, czoło w y = y0 (zwrócone w -Y)"""
    R = D / 2
    prof = [(R, 0.0), (R, 0.02), (R * 0.97, depth * 0.35), (R * 0.82, depth * 0.7), (R * 0.55, depth * 0.92), (R * 0.25, depth)]
    rings = []
    for (r, d) in prof:
        rings.append([(r * math.cos(2 * math.pi * k / seg), y0 + d, r * math.sin(2 * math.pi * k / seg)) for k in range(seg)])
    for a, c in zip(rings[:-1], rings[1:]):
        for k in range(seg):
            k2 = (k + 1) % seg
            f = b.bm.faces.new([b.bm.verts.new(a[k]), b.bm.verts.new(a[k2]), b.bm.verts.new(c[k2]), b.bm.verts.new(c[k])])
            f.material_index = b.mi[m_shell]
            f.smooth = True
    # osłona (radom) – lekko wypukła
    cen = b.bm.verts.new((0.0, y0 - D * 0.03, 0.0))
    ring = [b.bm.verts.new(p) for p in rings[0]]
    for k in range(seg):
        f = b.bm.faces.new([ring[(k + 1) % seg], ring[k], cen])
        f.material_index = b.mi[m_radome]
        f.smooth = True
    back = [b.bm.verts.new(p) for p in rings[-1]]
    b.bm.faces.new(list(reversed(back))).material_index = b.mi[m_shell]
    return y0 + depth


def build_radiolink(name, D, odu, label, body='ODU_Szary', flat=False):
    """odu: (szer, wys, gł) – jednostka zewnętrzna za anteną; flat=True: płaska antena pasma E (80 GHz)"""
    b = B(name, RL_MATS)
    zc = 0.0
    if flat:
        w = D
        b.box(-w / 2, -0.06, -w / 2, w / 2, 0.0, w / 2, 'Bialy_Plastik', skip_bottom=False)
        yb = 0.0
    else:
        yb = dish(b, D, D * 0.32, -D * 0.1)
    ow, oh, od = odu
    b.box(-ow / 2, yb, -oh / 2, ow / 2, yb + od, oh / 2, body, skip_bottom=False)     # ODU
    for i in range(7):   # żebra radiatora
        x = -ow / 2 + 0.02 + i * (ow - 0.04) / 6
        b.box(x - 0.004, yb + od, -oh / 2 + 0.02, x + 0.004, yb + od + 0.025, oh / 2 - 0.02, body)
    label_quad(b, label, -ow * 0.35, ow * 0.35, oh / 2 - 0.06, oh / 2 - 0.06 + ow * 0.7 * 120 / 640, yb + od + 0.026)
    b.limb((ow / 2 - 0.04, yb + od * 0.5, -oh / 2), (ow / 2 - 0.04, yb + od * 0.5, -oh / 2 - 0.05), 0.012, 0.012, 10, 'Zlacze', 1.0, caps=True)
    b.limb((-ow / 2 + 0.05, yb + od * 0.5, -oh / 2), (-ow / 2 + 0.05, yb + od * 0.5, -oh / 2 - 0.25), 0.008, 0.008, 6, 'Kabel', 1.0)
    # uchwyt na rurę (rura za radiolinią)
    yp = yb + od + 0.12
    b.box(-0.07, yb + od, -0.08, 0.07, yp - PIPE_RAD, 0.08, 'Stal_Ocynk')
    b.limb((0.0, yp, -0.6), (0.0, yp, 0.6), PIPE_RAD, PIPE_RAD, 10, 'Metal_Pipe', 1.0, caps=True)
    PROTOS[name] = b.finish_keep_smooth()


build_radiolink('rl_minilink_e', 0.6, (0.30, 0.30, 0.13), 'ericsson')        # Ericsson MINI-LINK E (RAU1)
build_radiolink('rl_flexihopper', 0.3, (0.26, 0.26, 0.11), 'nokia')          # Nokia FlexiHopper
build_radiolink('rl_minilink_tn', 0.6, (0.28, 0.28, 0.12), 'ericsson')       # Ericsson MINI-LINK TN (RAU2)
build_radiolink('rl_rtn950', 0.6, (0.26, 0.26, 0.10), 'huawei', 'RRU_Alu')   # Huawei OptiX RTN 950 + ODU XMC
build_radiolink('rl_ml6352', 0.32, (0.24, 0.24, 0.08), 'ericsson', 'RRU_Ciemny', flat=True)   # MINI-LINK 6352 (pasmo E)
build_radiolink('rl_wavence', 0.3, (0.25, 0.25, 0.09), 'nokia', 'RRU_Ciemny')   # Nokia Wavence UBT-SA

build_radiolink('rl_tn7', 1.2, (0.28, 0.28, 0.12), 'andrew')                 # antena 1,2 m (typ VHLP4) z MINI-LINK TN 7 GHz
build_radiolink('rl_rtn13', 1.2, (0.26, 0.26, 0.10), 'huawei', 'RRU_Alu')    # RTN 950A 13 GHz z anteną 1,2 m
build_radiolink('rl_eband6', 0.6, (0.24, 0.24, 0.08), 'huawei', 'RRU_Alu')   # RTN 380 (pasmo E) z anteną 0,6 m

# ramię uchwytu radiolinii: rura pozioma od uchwytu anteny do konstrukcji wieży (długość 1 m wzdłuż −Y Blendera,
# w silniku skalowana wzdłuż lokalnego +Z do odległości od wieży), z obejmami na obu końcach
b = B('rl_arm', ['Stal_Ocynk', 'Metal_Pipe'])
b.limb((0.0, 0.0, 0.0), (0.0, -1.0, 0.0), 0.024, 0.024, 10, 'Stal_Ocynk', 1.0, caps=True)
b.box(-0.05, -0.03, -0.06, 0.05, 0.03, 0.06, 'Metal_Pipe', skip_bottom=False)
b.box(-0.05, -1.0, -0.06, 0.05, -0.94, 0.06, 'Metal_Pipe', skip_bottom=False)
PROTOS['rl_arm'] = b.finish_keep_smooth()


# ------------------------------------------------------------------ ekipa pomiarowa PEM: wyposażenie auta i statyw z sondą
b = B('van_pem_gear', ['Aluminium', 'Pomarancz', 'Kabel', 'Stal_Ocynk', 'Bialy_Plastik', 'Faceplate'])
for s_ in (-1, 1):   # bagażnik dachowy
    b.box(s_ * 0.80 - 0.03, -0.9, 2.55, s_ * 0.80 + 0.03, 2.55, 2.60, 'Aluminium', skip_bottom=False)
for yy in (-0.8, 0.2, 1.2, 2.4):
    b.box(-0.82, yy - 0.025, 2.60, 0.82, yy + 0.025, 2.64, 'Aluminium', skip_bottom=False)
b.box(-0.16, -1.05, 2.54, 0.16, -0.93, 2.64, 'Pomarancz', skip_bottom=False)          # kogut ostrzegawczy
b.box(-0.55, -0.6, 2.64, -0.05, 0.5, 2.82, 'Aluminium', skip_bottom=False)           # skrzynia na sondy
b.box(0.15, 0.6, 2.64, 0.65, 1.6, 2.80, 'Aluminium', skip_bottom=False)
b.limb((0.4, -0.7, 2.70), (0.4, 2.4, 2.70), 0.05, 0.035, 10, 'Bialy_Plastik', 1.0, caps=True)   # złożony maszt teleskopowy
PROTOS['van_pem_gear'] = b.finish()

b = B('pem_tripod', ['Aluminium', 'Kabel', 'Bialy_Plastik', 'Pomarancz', 'Faceplate', 'Stal_Ocynk'])
for k in range(3):   # statyw z włókna (niemetalowy, by nie zaburzać pola)
    a = 2 * math.pi * k / 3
    b.limb((0.55 * math.cos(a), 0.55 * math.sin(a), 0.0), (0.0, 0.0, 1.05), 0.012, 0.012, 6, 'Bialy_Plastik', 1.0)
b.limb((0.0, 0.0, 1.0), (0.0, 0.0, 1.6), 0.016, 0.016, 8, 'Bialy_Plastik', 1.0)
b.limb((0.0, 0.0, 1.6), (0.0, 0.0, 1.78), 0.09, 0.09, 16, 'Pomarancz', 1.0, caps=True)       # sonda izotropowa
b.limb((0.0, 0.0, 1.78), (0.0, 0.0, 1.82), 0.05, 0.03, 12, 'Pomarancz', 1.0, caps=True)
b.box(-0.15, -0.9, 0.0, 0.15, -0.6, 0.22, 'Aluminium', skip_bottom=False)               # miernik (walizka)
b.box(-0.11, -0.905, 0.12, 0.11, -0.9, 0.2, 'Kabel')
b.limb((0.0, -0.75, 0.22), (0.0, 0.0, 1.0), 0.006, 0.006, 4, 'Kabel', 1.0)               # światłowód sondy
PROTOS['pem_tripod'] = b.finish()
# ------------------------------------------------------------------ monter (pracownik firmy): kask, kamizelka odblaskowa, szelki
M('Skora', (0.78, 0.57, 0.45), rough=0.7)
M('Granat', (0.10, 0.13, 0.24), rough=0.85)
M('Odblask', (0.85, 0.95, 0.15), rough=0.35)
b = B('worker', ['Granat', 'Odblask', 'Aluminium', 'Skora', 'Farba_Biala', 'Kabel', 'Pomarancz'])
for sx in (-1, 1):
    hip, knee, ank = np.array([sx * 0.10, 0.0, 0.92]), np.array([sx * 0.11, -0.03, 0.50]), np.array([sx * 0.11, 0.0, 0.10])
    b.limb(hip, knee, 0.082, 0.068, 10, 'Granat', 1.0)                     # spodnie robocze
    b.limb(knee, ank, 0.066, 0.055, 10, 'Granat', 1.0)
    b.box(sx * 0.11 - 0.065, -0.17, 0.0, sx * 0.11 + 0.065, 0.07, 0.12, 'Kabel', skip_bottom=False)   # buty
    b.limb(knee + [0, -0.06, 0.02], knee + [0, -0.06, -0.02], 0.07, 0.07, 10, 'Aluminium', 1.0)      # nakolannik (pas odblaskowy)
b.limb((0, 0, 0.88), (0, 0, 1.02), 0.17, 0.18, 14, 'Kabel', 1.0, caps=True)    # pas z narzędziami
b.limb((0, 0, 1.0), (0, 0, 1.46), 0.18, 0.2, 14, 'Odblask', 1.0, caps=True)   # kamizelka
for z in (1.14, 1.3):
    b.limb((0, 0, z), (0, 0, z + 0.035), 0.183 + (z - 1.0) * 0.045, 0.184 + (z - 1.0) * 0.045, 14, 'Aluminium', 1.0)   # pasy odblaskowe
for sx in (-1, 1):   # szelki (uprząż do pracy na wysokości)
    b.limb((sx * 0.1, -0.2, 1.45), (sx * 0.09, -0.19, 0.95), 0.018, 0.018, 4, 'Pomarancz', 1.0)
    b.limb((sx * 0.1, 0.2, 1.45), (sx * 0.09, 0.19, 0.95), 0.018, 0.018, 4, 'Pomarancz', 1.0)
    sh, el, hd = np.array([sx * 0.24, 0.0, 1.42]), np.array([sx * 0.29, -0.12, 1.16]), np.array([sx * 0.2, -0.36, 1.18])
    b.limb(sh, el, 0.062, 0.055, 10, 'Granat', 1.0)
    b.limb(el, hd, 0.052, 0.045, 10, 'Granat', 1.0)
    b.limb(hd, hd + [0, -0.09, 0.0], 0.045, 0.04, 8, 'Kabel', 1.0, caps=True)   # rękawice
b.limb((0, 0, 1.46), (0, 0, 1.54), 0.055, 0.055, 10, 'Skora', 1.0)           # szyja
b.limb((0, 0, 1.52), (0, 0, 1.73), 0.1, 0.095, 14, 'Skora', 1.0, caps=True)    # głowa
b.limb((0, 0, 1.69), (0, 0, 1.80), 0.125, 0.085, 14, 'Farba_Biala', 1.0, caps=True)   # kask
b.limb((0, -0.02, 1.685), (0, -0.02, 1.70), 0.15, 0.15, 14, 'Farba_Biala', 1.0, caps=True)   # daszek kasku
PROTOS['worker'] = b.finish()
# ------------------------------------------------------------------ światłowód do stacji: słupy, osprzęt, bęben, minikoparka
# (początek układu: poziom gruntu w osi słupa; przód = −Y, w grze +Z)
M('Guma', (0.05, 0.05, 0.055), rough=0.85)
M('Ekran_Spaw', (0.10, 0.42, 0.62), rough=0.2)
M('Skrzynka_Biala', (0.86, 0.87, 0.87), rough=0.38)   # tworzywo ABS skrzynki
M('Skrzynka_Spoina', (0.30, 0.31, 0.32), rough=0.8)
M('HDPE', (0.95, 0.38, 0.06), rough=0.5)           # pomarańczowa rura osłonowa / taśma „uwaga kabel”

# słup teletechniczny: drewniany, na żelbetowej szczudle, 7,4 m nad gruntem
b = B('fib_slup', ['Pole_Wood', 'Beton', 'Stal_Ocynk', 'Bialy_Plastik', 'Farba_Zolta'])
b.limb((0, 0, 0.12), (0, 0, 7.4), 0.125, 0.085, 12, 'Pole_Wood', 2.0, caps=True)
b.box(-0.09, 0.115, -0.9, 0.09, 0.30, 1.55, 'Beton', skip_bottom=False)
for z in (0.45, 1.25):                                                        # obejmy z drutu na szczudle
    b.box(-0.145, -0.135, z, 0.145, -0.122, z + 0.05, 'Stal_Ocynk', skip_bottom=False)
    for sx in (-1, 1):
        b.box(sx * 0.14 - 0.006, -0.135, z, sx * 0.14 + 0.006, 0.31, z + 0.05, 'Stal_Ocynk', skip_bottom=False)
    b.box(-0.145, 0.30, z, 0.145, 0.312, z + 0.05, 'Stal_Ocynk', skip_bottom=False)
b.box(-0.07, -0.128, 1.85, 0.07, -0.112, 2.05, 'Farba_Zolta', skip_bottom=False)   # tabliczka z numerem słupa
b.limb((0, 0, 7.4), (0, 0, 7.44), 0.10, 0.06, 12, 'Stal_Ocynk', 1.0, caps=True)     # daszek
PROTOS['fib_slup'] = b.finish()

# uchwyt przelotowy na słupie: taśma stalowa, wspornik i zacisk kabla 0,22 m przed osią (początek układu: wysokość zawieszenia)
b = B('fib_uchwyt', ['Stal_Ocynk', 'Kabel'])
for z in (-0.09, 0.07):
    b.limb((0, 0, z), (0, 0, z + 0.022), 0.128, 0.128, 14, 'Stal_Ocynk', 1.0)
b.box(-0.03, -0.14, -0.12, 0.03, -0.12, 0.12, 'Stal_Ocynk', skip_bottom=False)
b.limb((0, -0.13, 0.05), (0, -0.215, 0.03), 0.011, 0.011, 8, 'Stal_Ocynk', 1.0, caps=True)
b.limb((0, -0.13, -0.08), (0, -0.20, 0.0), 0.008, 0.008, 6, 'Stal_Ocynk', 1.0)
b.limb((-0.05, -0.22, 0.0), (0.05, -0.22, 0.0), 0.020, 0.020, 10, 'Kabel', 1.0, caps=True)      # wkładka zacisku
b.box(-0.022, -0.243, -0.024, 0.022, -0.197, 0.034, 'Stal_Ocynk', skip_bottom=False)
for sx in (-1, 1):                                                                             # oplot tłumiący drgania
    b.limb((sx * 0.05, -0.22, 0.0), (sx * 0.34, -0.22, -0.012), 0.0145, 0.012, 8, 'Stal_Ocynk', 1.0)
PROTOS['fib_uchwyt'] = b.finish()

# mufa światłowodowa ze stelażem zapasu kabla
b = B('fib_mufa', ['Kabel', 'Stal_Ocynk', 'Bialy_Plastik', 'HDPE'])
for a in (45, 135):                                                                           # krzyżak stelaża
    c_, s_ = math.cos(math.radians(a)) * 0.36, math.sin(math.radians(a)) * 0.36
    b.limb((-c_, -0.15, -s_), (c_, -0.15, s_), 0.012, 0.012, 6, 'Stal_Ocynk', 1.0, caps=True)
for rr, yy in ((0.31, -0.172), (0.30, -0.186), (0.325, -0.165), (0.29, -0.198), (0.315, -0.20)):   # zwoje zapasu
    pr = [(rr * math.cos(2 * math.pi * k / 26), yy, rr * math.sin(2 * math.pi * k / 26)) for k in range(27)]
    for p_, q_ in zip(pr, pr[1:]):
        b.limb(p_, q_, 0.0075, 0.0075, 5, 'Kabel', 1.0)
b.limb((0, -0.235, -0.20), (0, -0.235, 0.20), 0.078, 0.070, 16, 'Kabel', 1.0, caps=True)          # klosz mufy
b.limb((0, -0.235, -0.225), (0, -0.235, -0.195), 0.092, 0.092, 16, 'Stal_Ocynk', 1.0, caps=True)
b.box(-0.05, -0.318, -0.06, 0.05, -0.305, 0.08, 'Bialy_Plastik', skip_bottom=False)
for ox in (-0.03, 0.03):
    b.limb((ox, -0.235, -0.225), (ox * 3, -0.19, -0.33), 0.0075, 0.0075, 6, 'Kabel', 1.0)
PROTOS['fib_mufa'] = b.finish()

# skrzynka światłowodowa (drugi typ mufy): biała, prostokątna, drzwiczki na dwóch zawiasach, zamek na kluczyk, ucho u dołu;
# wisi w środku kółka z zapasem kabla (ten sam stelaż co przy mufie kopułowej), słup za plecami
b = B('fib_skrzynka', ['Skrzynka_Biala', 'Skrzynka_Spoina', 'Stal_Ocynk', 'Kabel'])


def _rbox(b, w, h, r, y0, y1, m, bevel=0.0, seg=5, cx=0.0, cz=0.0):
    """prostopadłościan z zaokrąglonymi rogami (w płaszczyźnie XZ), przód w y1 (< y0), fazka przy froncie"""
    def ring(ins, y):
        o = []
        for (sx, sz, a0) in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
            for k in range(seg + 1):
                a = math.radians(a0 + 90 * k / seg)
                rr = max(r - ins, 0.001)
                o.append((cx + sx * (w / 2 - r) + rr * math.cos(a), y, cz + sz * (h / 2 - r) + rr * math.sin(a)))
        return o
    rs = [ring(0, y0), ring(0, y1 + bevel)] + ([ring(bevel, y1)] if bevel else [])
    n = len(rs[0])
    for A, C in zip(rs, rs[1:]):
        for k in range(n):
            q = (k + 1) % n
            b.quad_uv([A[k], A[q], C[q], C[k]], [(0, 0), (0.1, 0), (0.1, 0.1), (0, 0.1)], m)
    f = rs[-1]
    for k in range(n // 2 - 1):                                              # front z pasków
        b.quad_uv([f[k], f[n - 1 - k], f[n - 2 - k], f[k + 1]][::-1], [(0, 0), (1, 0), (1, 0.1), (0, 0.1)], m)


_W, _H = 0.27, 0.42
_rbox(b, _W, _H, 0.028, -0.150, -0.232, 'Skrzynka_Biala', 0.004)                              # korpus
_rbox(b, _W - 0.012, _H - 0.012, 0.024, -0.230, -0.236, 'Skrzynka_Spoina')                    # uszczelka między korpusem a drzwiczkami
_rbox(b, _W, _H, 0.028, -0.236, -0.262, 'Skrzynka_Biala', 0.006)                              # drzwiczki
_rbox(b, _W - 0.040, _H - 0.040, 0.020, -0.262, -0.2632, 'Skrzynka_Spoina')                   # rowek dookoła płyciny
_rbox(b, _W - 0.046, _H - 0.046, 0.018, -0.262, -0.272, 'Skrzynka_Biala', 0.007)              # wypukła płycina
b.quad_uv([(-_W / 2 + 0.02, -0.150, -_H / 2 + 0.02), (-_W / 2 + 0.02, -0.150, _H / 2 - 0.02), (_W / 2 - 0.02, -0.150, _H / 2 - 0.02), (_W / 2 - 0.02, -0.150, -_H / 2 + 0.02)],
          [(0, 0), (0, 1), (1, 1), (1, 0)], 'Skrzynka_Biala')                                 # plecy
for z in (-0.125, 0.125):                                                                     # zawiasy z prawej strony
    b.box(_W / 2 - 0.004, -0.256, z - 0.028, _W / 2 + 0.014, -0.212, z + 0.028, 'Skrzynka_Biala', skip_bottom=False)
    b.limb((_W / 2 + 0.016, -0.236, z - 0.030), (_W / 2 + 0.016, -0.236, z + 0.030), 0.010, 0.010, 10, 'Skrzynka_Biala', 1.0, caps=True)
    b.limb((_W / 2 + 0.016, -0.236, z - 0.033), (_W / 2 + 0.016, -0.236, z + 0.033), 0.004, 0.004, 8, 'Stal_Ocynk', 1.0, caps=True)
b.box(-_W / 2 - 0.020, -0.262, -0.026, -_W / 2 + 0.004, -0.205, 0.026, 'Skrzynka_Biala', skip_bottom=False)   # zamek na kluczyk z lewej
b.limb((-_W / 2 - 0.010, -0.258, 0), (-_W / 2 - 0.010, -0.274, 0), 0.023, 0.021, 18, 'Skrzynka_Biala', 1.0, caps=True)
b.limb((-_W / 2 - 0.010, -0.272, 0), (-_W / 2 - 0.010, -0.2765, 0), 0.0135, 0.0135, 16, 'Stal_Ocynk', 1.0, caps=True)
b.limb((-_W / 2 - 0.010, -0.275, 0), (-_W / 2 - 0.010, -0.2775, 0), 0.0065, 0.0065, 3, 'Skrzynka_Spoina', 1.0, caps=True)
for sz in (-1, 1):                                                                            # ucha montażowe: podwójne u dołu i u góry
    for sx in (-1, 1):
        b.box(sx * 0.022 - 0.017, -0.158, min(sz * _H / 2, sz * (_H / 2 + 0.036)), sx * 0.022 + 0.017, -0.150, max(sz * _H / 2, sz * (_H / 2 + 0.036)), 'Skrzynka_Biala', skip_bottom=False)
        b.limb((sx * 0.022, -0.1505, sz * (_H / 2 + 0.036)), (sx * 0.022, -0.1575, sz * (_H / 2 + 0.036)), 0.017, 0.017, 14, 'Skrzynka_Biala', 1.0, caps=True)
        b.limb((sx * 0.022, -0.157, sz * (_H / 2 + 0.032)), (sx * 0.022, -0.1635, sz * (_H / 2 + 0.032)), 0.0085, 0.0085, 6, 'Stal_Ocynk', 1.0, caps=True)
for a in (45, 135):                                                                           # krzyżak stelaża
    c_, s_ = math.cos(math.radians(a)) * 0.36, math.sin(math.radians(a)) * 0.36
    b.limb((-c_, -0.140, -s_), (c_, -0.140, s_), 0.012, 0.012, 6, 'Stal_Ocynk', 1.0, caps=True)
    for sg in (-1, 1):                                                                        # haczyki trzymające zwoje
        b.limb((sg * c_ * 0.985, -0.140, sg * s_ * 0.985), (sg * c_ * 0.985, -0.222, sg * s_ * 0.985), 0.007, 0.007, 6, 'Stal_Ocynk', 1.0, caps=True)
for rr, yy in ((0.310, -0.172), (0.300, -0.186), (0.325, -0.165), (0.297, -0.200), (0.315, -0.200), (0.330, -0.184)):   # zwoje zapasu dookoła skrzynki
    pr = [(rr * math.cos(2 * math.pi * k / 32), yy, rr * math.sin(2 * math.pi * k / 32)) for k in range(33)]
    for p_, q_ in zip(pr, pr[1:]):
        b.limb(p_, q_, 0.0075, 0.0075, 5, 'Kabel', 1.0)
for z in (-0.10, 0.10):                                                                       # wspornik i taśmy stalowe na słupie
    b.box(-0.060, -0.150, z - 0.020, 0.060, -0.080, z + 0.020, 'Stal_Ocynk', skip_bottom=False)
    b.limb((0, 0, z - 0.009), (0, 0, z + 0.009), 0.121, 0.121, 18, 'Stal_Ocynk', 1.0)
for x, x1 in ((-0.085, -0.17), (-0.052, -0.13), (0.052, 0.13), (0.085, 0.17)):                # dławiki od spodu i kable z zapasu
    z1 = -math.sqrt(0.300 ** 2 - x1 ** 2)
    b.limb((x, -0.195, -_H / 2 + 0.002), (x, -0.195, -_H / 2 - 0.020), 0.0125, 0.011, 10, 'Kabel', 1.0, caps=True)
    pr = [(x, -0.195, -_H / 2 - 0.015), (x * 1.02, -0.196, -_H / 2 - 0.040), (x * 0.75 + x1 * 0.25, -0.198, -_H / 2 - 0.058), (x1 * 0.75 + x * 0.25, -0.199, z1 - 0.012), (x1, -0.199, z1)]
    for p_, q_ in zip(pr, pr[1:]):
        b.limb(p_, q_, 0.0065, 0.0065, 6, 'Kabel', 1.0)
PROTOS['fib_skrzynka'] = b.finish()

# słupek oznaczeniowy nad kablem ziemnym
b = B('fib_slupek', ['HDPE', 'Bialy_Plastik', 'Beton'])
b.box(-0.055, -0.055, -0.25, 0.055, 0.055, 0.74, 'Beton', skip_bottom=False)
b.box(-0.06, -0.06, 0.74, 0.06, 0.06, 0.92, 'HDPE', skip_bottom=False)
b.box(-0.045, -0.064, 0.52, 0.045, -0.055, 0.70, 'Bialy_Plastik', skip_bottom=False)
PROTOS['fib_slupek'] = b.finish()

# studnia kablowa: rama i dwudzielna pokrywa
b = B('fib_studnia', ['Beton', 'Stal_Ocynk'])
b.box(-0.68, -0.48, -0.3, 0.68, 0.48, 0.05, 'Beton')
for x0, x1 in ((-0.56, -0.01), (0.01, 0.56)):
    b.box(x0, -0.36, 0.04, x1, 0.36, 0.065, 'Stal_Ocynk')
    b.box((x0 + x1) / 2 - 0.05, -0.02, 0.065, (x0 + x1) / 2 + 0.05, 0.02, 0.078, 'Beton')
PROTOS['fib_studnia'] = b.finish()

# bęben z kablem na jednoosiowej przyczepce
b = B('fib_beben', ['Wood_Drum', 'Kabel', 'Stal_Ocynk', 'Guma', 'HDPE', 'Lampa_Przeszk'])
for sx in (-1, 1):
    b.limb((sx * 0.45, 0, 1.05), (sx * 0.50, 0, 1.05), 0.82, 0.82, 28, 'Wood_Drum', 1.0, caps=True)       # tarcze
    b.limb((sx * 0.505, 0, 1.05), (sx * 0.515, 0, 1.05), 0.16, 0.16, 14, 'Stal_Ocynk', 1.0, caps=True)
    b.box(sx * 0.62 - 0.04, -0.95, 0.42, sx * 0.62 + 0.04, 0.95, 0.52, 'Stal_Ocynk', skip_bottom=False)    # rama
    b.limb((sx * 0.62, -0.42, 0.5), (sx * 0.62, 0, 1.05), 0.035, 0.035, 8, 'Stal_Ocynk', 1.0)
    b.limb((sx * 0.62, 0.42, 0.5), (sx * 0.62, 0, 1.05), 0.035, 0.035, 8, 'Stal_Ocynk', 1.0)
    b.limb((sx * 0.74, 0.1, 0.32), (sx * 0.92, 0.1, 0.32), 0.32, 0.32, 20, 'Guma', 1.0, caps=True)          # koła
    b.limb((sx * 0.921, 0.1, 0.32), (sx * 0.93, 0.1, 0.32), 0.17, 0.17, 14, 'Stal_Ocynk', 1.0, caps=True)
    b.limb((sx * 0.62, 0.95, 0.47), (0, 1.9, 0.47), 0.035, 0.035, 8, 'Stal_Ocynk', 1.0)                    # dyszel
    b.box(sx * 0.6 - 0.07, -0.99, 0.44, sx * 0.6 + 0.07, -0.95, 0.52, 'Lampa_Przeszk', skip_bottom=False)
b.limb((-0.66, 0, 1.05), (0.66, 0, 1.05), 0.035, 0.035, 10, 'Stal_Ocynk', 1.0, caps=True)                  # oś bębna
b.limb((-0.9, 0.1, 0.32), (0.9, 0.1, 0.32), 0.04, 0.04, 8, 'Stal_Ocynk', 1.0)
for k in range(15):                                                                                      # zwoje kabla
    x0 = -0.44 + k * 0.0587
    b.limb((x0, 0, 1.05), (x0 + 0.03, 0, 1.05), 0.60, 0.625, 24, 'Kabel', 1.0)
    b.limb((x0 + 0.03, 0, 1.05), (x0 + 0.0587, 0, 1.05), 0.625, 0.60, 24, 'Kabel', 1.0)
b.limb((0, 1.9, 0.47), (0, 1.9, 0.0), 0.03, 0.03, 8, 'Stal_Ocynk', 1.0, caps=True)                         # podpora dyszla
PROTOS['fib_beben'] = b.finish()

# drabina oparta o słup (przód do słupa: −Y od strony wejścia)
b = B('fib_drabina', ['Aluminium', 'Guma'])
lo_, hi_ = np.array([0.0, -1.55, 0.0]), np.array([0.0, -0.16, 6.3])
for sx in (-1, 1):
    b.limb(lo_ + [sx * 0.21, 0, 0], hi_ + [sx * 0.17, 0, 0], 0.022, 0.022, 6, 'Aluminium', 1.0, caps=True)
    b.limb(lo_ + [sx * 0.21, 0, 0.0], lo_ + [sx * 0.21, 0.02, 0.07], 0.034, 0.030, 8, 'Guma', 1.0, caps=True)
for k in range(1, 22):
    q_ = lo_ + (hi_ - lo_) * k / 22.0
    w_ = 0.21 - 0.04 * k / 22.0
    b.limb(q_ - [w_, 0, 0], q_ + [w_, 0, 0], 0.014, 0.014, 6, 'Aluminium', 1.0)
PROTOS['fib_drabina'] = b.finish()

# minikoparka 1,7 t: kopie za sobą w stronę −Y (łyżka w wykopie), gąsienice po obu stronach rowu
b = B('fib_koparka', ['Farba_Zolta', 'Guma', 'Stal_Lopata', 'Kabel', 'Stal_Ocynk', 'Aluminium', 'Krzeslo'])
for sx in (-1, 1):
    x0, x1 = sx * 0.50 - 0.12, sx * 0.50 + 0.12
    b.box(x0, -0.55, 0.0, x1, 0.55, 0.42, 'Guma', skip_bottom=False)                                       # gąsienica
    for yy in (-0.55, 0.55):
        b.limb((x0, yy, 0.21), (x1, yy, 0.21), 0.21, 0.21, 16, 'Guma', 1.0, caps=True)
        b.limb((x1 if sx > 0 else x0, yy, 0.21), ((x1 + 0.01) if sx > 0 else (x0 - 0.01), yy, 0.21), 0.12, 0.12, 12, 'Farba_Zolta', 1.0, caps=True)
    for yy in np.arange(-0.6, 0.65, 0.1):                                                                  # klocki bieżnika
        b.box(x0 - 0.005, yy - 0.02, 0.41, x1 + 0.005, yy + 0.02, 0.435, 'Kabel')
    b.box(sx * 0.36 - 0.03, -0.45, 0.14, sx * 0.36 + 0.03, 0.45, 0.32, 'Stal_Lopata', skip_bottom=False)
b.box(-0.36, -0.3, 0.2, 0.36, 0.3, 0.36, 'Stal_Lopata', skip_bottom=False)
b.box(-0.58, 0.86, 0.06, 0.58, 0.92, 0.36, 'Farba_Zolta', skip_bottom=False)                               # lemiesz
for sx in (-1, 1):
    b.box(sx * 0.25 - 0.03, 0.3, 0.18, sx * 0.25 + 0.03, 0.88, 0.25, 'Farba_Zolta', skip_bottom=False)
b.limb((0, 0, 0.36), (0, 0, 0.50), 0.27, 0.27, 20, 'Kabel', 1.0)                                          # wieniec obrotu
b.box(-0.50, -0.42, 0.50, 0.50, 0.62, 0.62, 'Kabel', skip_bottom=False)                                   # nadwozie
b.box(-0.50, 0.12, 0.62, 0.50, 0.66, 1.12, 'Farba_Zolta')                                                 # silnik z przeciwwagą
b.limb((-0.50, 0.62, 0.86), (0.50, 0.62, 0.86), 0.24, 0.24, 16, 'Farba_Zolta', 1.0, caps=True)
for k in range(5):
    b.box(-0.36, 0.858, 0.74 + k * 0.055, 0.36, 0.866, 0.765 + k * 0.055, 'Kabel', skip_bottom=False)      # żaluzja chłodnicy
b.box(-0.24, -0.12, 0.62, 0.24, 0.30, 0.84, 'Krzeslo')                                                    # fotel
b.box(-0.24, 0.16, 0.84, 0.24, 0.28, 1.34, 'Krzeslo')
for sx in (-1, 1):
    b.limb((sx * 0.46, 0.52, 1.1), (sx * 0.44, 0.44, 2.28), 0.025, 0.025, 8, 'Kabel', 1.0)                 # daszek ROPS
    b.limb((sx * 0.46, -0.40, 0.62), (sx * 0.44, -0.34, 2.28), 0.022, 0.022, 8, 'Kabel', 1.0)
    b.limb((sx * 0.20, -0.30, 0.62), (sx * 0.18, -0.26, 1.02), 0.012, 0.012, 6, 'Stal_Ocynk', 1.0, caps=True)   # dźwignie
b.box(-0.52, -0.46, 2.27, 0.52, 0.56, 2.33, 'Farba_Zolta', skip_bottom=False)
b.box(-0.11, -0.62, 0.46, 0.11, -0.40, 0.80, 'Stal_Lopata', skip_bottom=False)                            # sworzeń wysięgnika


def _arm(p, q, w, h0, h1, m):
    """belka skrzynkowa między punktami w płaszczyźnie YZ"""
    p, q = np.array(p, float), np.array(q, float)
    d = (q - p) / np.linalg.norm(q - p)
    n = np.array([0, -d[2], d[1]])
    A = [p - n * h0 / 2, p + n * h0 / 2, q + n * h1 / 2, q - n * h1 / 2]
    L_, R_ = [a - [w / 2, 0, 0] for a in A], [a + [w / 2, 0, 0] for a in A]
    for f in ([L_[0], L_[1], L_[2], L_[3]], [R_[3], R_[2], R_[1], R_[0]], [L_[1], R_[1], R_[2], L_[2]], [L_[3], R_[3], R_[0], L_[0]],
              [L_[0], R_[0], R_[1], L_[1]], [L_[2], R_[2], R_[3], L_[3]]):
        b.quad_uv(f, [(0, 0), (1, 0), (1, 1), (0, 1)], m)


_arm((0, -0.55, 0.68), (0, -1.10, 1.72), 0.15, 0.17, 0.20, 'Farba_Zolta')                                  # wysięgnik
_arm((0, -1.06, 1.70), (0, -2.00, 1.62), 0.15, 0.20, 0.15, 'Farba_Zolta')
_arm((0, -1.92, 1.78), (0, -2.22, 0.42), 0.12, 0.17, 0.11, 'Farba_Zolta')                                  # ramię
b.limb((0, -0.72, 0.62), (0, -1.02, 1.32), 0.045, 0.045, 10, 'Kabel', 1.0, caps=True)                     # siłowniki
b.limb((0, -1.02, 1.32), (0, -1.12, 1.56), 0.024, 0.024, 8, 'Aluminium', 1.0)
b.limb((0, -1.12, 1.86), (0, -1.62, 1.92), 0.040, 0.040, 10, 'Kabel', 1.0, caps=True)
b.limb((0, -1.62, 1.92), (0, -1.94, 1.86), 0.022, 0.022, 8, 'Aluminium', 1.0)
b.limb((0, -2.10, 1.62), (0, -2.24, 0.98), 0.034, 0.034, 10, 'Kabel', 1.0, caps=True)
b.limb((0, -2.24, 0.98), (0, -2.33, 0.52), 0.018, 0.018, 8, 'Aluminium', 1.0)
bk = [(-2.20, 0.46), (-2.36, 0.46), (-2.52, 0.20), (-2.46, -0.10), (-2.22, -0.26), (-1.98, -0.20)]          # łyżka (profil YZ)
for (y0, z0), (y1, z1) in zip(bk, bk[1:]):
    for off_, mm_ in ((0.0, 'Stal_Lopata'),):
        b.quad_uv([(-0.19, y0, z0), (0.19, y0, z0), (0.19, y1, z1), (-0.19, y1, z1)], [(0, 0), (1, 0), (1, 1), (0, 1)], mm_)
        b.quad_uv([(0.19, y0, z0), (-0.19, y0, z0), (-0.19, y1, z1), (0.19, y1, z1)], [(0, 0), (1, 0), (1, 1), (0, 1)], mm_)
for sx in (-0.19, 0.19):
    for k in range(1, len(bk) - 1):
        tri_ = [(sx, bk[0][0], bk[0][1]), (sx, bk[k][0], bk[k][1]), (sx, bk[k + 1][0], bk[k + 1][1]), (sx, bk[k + 1][0], bk[k + 1][1])]
        b.bm.faces.new([b.bm.verts.new(p_) for p_ in tri_[:3]]).material_index = b.mi['Stal_Lopata']
        b.bm.faces.new([b.bm.verts.new(p_) for p_ in reversed(tri_[:3])]).material_index = b.mi['Stal_Lopata']
for k in range(4):                                                                                       # zęby
    xx = -0.15 + k * 0.1
    b.box(xx - 0.02, -2.00, -0.215, xx + 0.02, -1.88, -0.19, 'Stal_Ocynk', skip_bottom=False)
PROTOS['fib_koparka'] = b.finish()

# stolik monterski ze spawarką światłowodową, otwartą mufą i walizką (spawacz stoi od strony −Y)
b = B('fib_spaw', ['Aluminium', 'Kabel', 'Farba_Zolta', 'Bialy_Plastik', 'Ekran_Spaw', 'Stal_Ocynk', 'HDPE', 'Guma', 'Farba_Biala'])
b.box(-0.55, -0.28, 0.74, 0.55, 0.28, 0.77, 'Aluminium', skip_bottom=False)                                # blat
for sx in (-1, 1):
    for sy in (-1, 1):
        b.limb((sx * 0.50, sy * 0.24, 0.0), (sx * 0.34, sy * 0.24, 0.74), 0.014, 0.014, 6, 'Aluminium', 1.0)   # nogi
    b.limb((sx * 0.42, -0.24, 0.36), (sx * 0.42, 0.24, 0.36), 0.010, 0.010, 6, 'Aluminium', 1.0)
b.box(-0.36, -0.12, 0.77, -0.12, 0.12, 0.90, 'Farba_Zolta', skip_bottom=False)                             # spawarka
b.box(-0.37, -0.13, 0.775, -0.11, 0.13, 0.81, 'Guma', skip_bottom=False)
b.box(-0.33, 0.00, 0.90, -0.15, 0.10, 0.935, 'Kabel', skip_bottom=False)                                   # pokrywa łuku
b.quad_uv([(-0.33, -0.125, 0.905), (-0.15, -0.125, 0.905), (-0.15, -0.075, 1.02), (-0.33, -0.075, 1.02)], [(0, 0), (1, 0), (1, 1), (0, 1)], 'Ekran_Spaw')   # ekran
b.quad_uv([(-0.15, -0.070, 1.02), (-0.15, -0.120, 0.905), (-0.33, -0.120, 0.905), (-0.33, -0.070, 1.02)], [(0, 0), (1, 0), (1, 1), (0, 1)], 'Kabel')
b.box(-0.02, -0.10, 0.77, 0.34, 0.06, 0.785, 'Kabel', skip_bottom=False)                                   # otwarta mufa: szkielet z kasetami
for k in range(4):
    b.box(0.01 + 0.012 * k, -0.09, 0.79 + 0.016 * k, 0.24 + 0.012 * k, 0.05, 0.798 + 0.016 * k, 'Farba_Biala', skip_bottom=False)
    b.limb((0.10 + 0.012 * k, -0.02, 0.798 + 0.016 * k), (0.10 + 0.012 * k, -0.02, 0.801 + 0.016 * k), 0.035, 0.035, 12, 'HDPE', 1.0, caps=True)
b.limb((0.32, -0.02, 0.83), (0.40, -0.02, 0.83), 0.055, 0.055, 14, 'Stal_Ocynk', 1.0, caps=True)              # głowica mufy
b.limb((0.26, 0.19, 0.835), (0.50, 0.19, 0.835), 0.062, 0.055, 14, 'Kabel', 1.0, caps=True)                   # klosz odłożony na blat
for k in range(3):                                                                                       # żółte patchcordy do reflektometru
    b.limb((-0.12, 0.02 * k, 0.83), (-0.02, 0.01 * k - 0.02, 0.805), 0.003, 0.003, 4, 'Farba_Zolta', 1.0)
b.box(0.70, -0.16, 0.0, 1.18, 0.20, 0.30, 'Kabel', skip_bottom=False)                                      # walizka na narzędzia
b.box(0.69, -0.17, 0.17, 1.19, 0.21, 0.185, 'Aluminium', skip_bottom=False)
b.box(0.86, -0.185, 0.19, 1.02, -0.165, 0.23, 'Aluminium', skip_bottom=False)
b.box(-0.34, 0.16, 0.77, -0.16, 0.24, 0.86, 'Bialy_Plastik', skip_bottom=False)                             # pudełko z chusteczkami
# parasol monterski: maszt w stojaku i czasza z 8 klinów
b.limb((-0.66, 0.34, 0.0), (-0.66, 0.34, 2.32), 0.018, 0.016, 8, 'Aluminium', 1.0, caps=True)
b.box(-0.86, 0.14, 0.0, -0.46, 0.54, 0.06, 'Guma', skip_bottom=False)
for k in range(8):
    a0, a1 = 2 * math.pi * k / 8, 2 * math.pi * (k + 1) / 8
    top_ = (-0.66 + 0.30, 0.34 - 0.16, 2.36)
    e0 = (top_[0] + 1.12 * math.cos(a0), top_[1] + 1.12 * math.sin(a0), 2.02)
    e1 = (top_[0] + 1.12 * math.cos(a1), top_[1] + 1.12 * math.sin(a1), 2.02)
    m_ = 'Farba_Zolta' if k % 2 else 'Farba_Biala'
    b.quad_uv([e0, e1, top_, top_], [(0, 0), (1, 0), (1, 1), (0, 1)], m_)
    b.quad_uv([(e1[0], e1[1], 2.015), (e0[0], e0[1], 2.015), (top_[0], top_[1], 2.35), (top_[0], top_[1], 2.35)], [(0, 0), (1, 0), (1, 1), (0, 1)], m_)
    b.limb((e0[0], e0[1], 2.012), (top_[0], top_[1], 2.34), 0.006, 0.006, 4, 'Stal_Ocynk', 1.0)
b.limb((-0.66, 0.34, 2.30), (-0.36, 0.18, 2.35), 0.014, 0.014, 6, 'Aluminium', 1.0)
PROTOS['fib_spaw'] = b.finish()
print('[map01] wieże do katalogu:', {k: round(v['height'], 1) for k, v in TOWER_INFO.items()})
