# Przyszłe drogi: mapa rośnie z biegiem lat. Wykonywany przez generate_map01.py (exec) po GROWTH, a przed drzewami.
# Powstają: nowe kwartały ulic wokół miast, uliczki we wsiach, obwodnice i nowe połączenia między miejscowościami, a przy nich
# domy. Gra otwiera każdą drogę w jej roku. Własne generatory losowe – to, co już jest na mapie, zostaje bez zmian.
print('[mapa] przyszłe drogi')
FUTURE = []
frng = np.random.default_rng(SEED + 950)
bocc_vis = bocc.copy()          # podwórka pod przyszłymi domami nie trafiają do tekstury terenu
_bnear = box_blur(bocc, 3) > 1e-9
_poles = np.array([(p[0], p[1]) for p in inst['power_pole'] + inst['fence_wood']]).reshape(-1, 2)
_avoid = np.array(list(CFG['avoid']) + [(BASE['x'], BASE['y'])], float)
_seg = dict(a=np.zeros((0, 2)), b=np.zeros((0, 2)), ha=np.zeros(0), hb=np.zeros(0), hw=np.zeros(0), id=np.zeros(0, int))


def seg_add(pts, h, hw, rid):
    pts = np.asarray(pts, float)
    n = len(pts) - 1
    _seg['a'] = np.vstack([_seg['a'], pts[:-1]])
    _seg['b'] = np.vstack([_seg['b'], pts[1:]])
    _seg['ha'] = np.concatenate([_seg['ha'], h[:-1]])
    _seg['hb'] = np.concatenate([_seg['hb'], h[1:]])
    _seg['hw'] = np.concatenate([_seg['hw'], np.full(n, hw)])
    _seg['id'] = np.concatenate([_seg['id'], np.full(n, rid)])


def seg_near(pts, skip=()):
    """najbliższa droga dla każdego punktu: odległość od osi, wysokość, kierunek, pół-szerokość, numer, punkt na osi"""
    pts = np.asarray(pts, float).reshape(-1, 2)
    if len(pts) > 600:       # kawałkami – macierz punkty × odcinki zajmowałaby gigabajty
        parts = [seg_near(pts[i:i + 600], skip) for i in range(0, len(pts), 600)]
        return tuple(np.concatenate(c_) for c_ in zip(*parts))
    A, Bb = _seg['a'], _seg['b']
    mg = 500.0 if len(pts) < 5 else 130.0
    x0, y0, x1, y1 = pts[:, 0].min() - mg, pts[:, 1].min() - mg, pts[:, 0].max() + mg, pts[:, 1].max() + mg
    near = np.nonzero((np.maximum(A[:, 0], Bb[:, 0]) > x0) & (np.minimum(A[:, 0], Bb[:, 0]) < x1) & (np.maximum(A[:, 1], Bb[:, 1]) > y0) & (np.minimum(A[:, 1], Bb[:, 1]) < y1)
                      & ~np.isin(_seg['id'], skip))[0]
    if not len(near):
        n0 = len(pts)
        return np.full(n0, 1e9), np.zeros(n0), np.zeros((n0, 2)), np.zeros(n0), np.full(n0, -1), pts.copy()
    A, Bb = A[near], Bb[near]
    e = Bb - A
    L2 = np.maximum((e ** 2).sum(1), 1e-9)
    d_ = pts[:, None, :] - A[None]
    t = np.clip((d_ * e[None]).sum(2) / L2, 0, 1)
    q = A[None] + e[None] * t[..., None]
    d = np.hypot(pts[:, None, 0] - q[..., 0], pts[:, None, 1] - q[..., 1])
    k = d.argmin(1)
    r = np.arange(len(pts))
    tt = t[r, k]
    kk = near[k]
    return d[r, k], _seg['ha'][kk] * (1 - tt) + _seg['hb'][kk] * tt, e[k] / np.sqrt(L2[k])[:, None], _seg['hw'][kk], _seg['id'][kk], q[r, k]


for _i, rd_ in enumerate(ROADS):
    seg_add(rd_['pts'], rd_['h'], rd_['hw'], _i)


def direction(pts):
    t = np.gradient(np.asarray(pts, float), axis=0)
    return t / np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-9)


def ground_ok(pts, hw, river=False, grade=0.14, win=7):
    """miejsce na jezdnię: w granicach mapy, bez wody, domów, słupów, działek, wież i zbyt stromych stoków"""
    pts = np.asarray(pts, float)
    if np.abs(pts).max() > S / 2 - 30:
        return False
    if (lake_e(pts[:, 0], pts[:, 1]) < 1.16).any():
        return False
    if not river:
        rd, _, rw = river_info_at(pts[:, 0], pts[:, 1])
        if (rd < rw + 32).any():
            return False
    n = np.stack([-direction(pts)[:, 1], direction(pts)[:, 0]], 1)
    for off in (-hw, 0.0, hw):
        q = pts + n * off
        jj, ii = occ_idx(q[:, 0], q[:, 1])
        if _bnear[jj, ii].any():
            return False
    for P, lim in ((_poles, hw + 1.6), (_avoid, hw + 34.0)):
        if len(P):
            m = (P[:, 0] > pts[:, 0].min() - 60) & (P[:, 0] < pts[:, 0].max() + 60) & (P[:, 1] > pts[:, 1].min() - 60) & (P[:, 1] < pts[:, 1].max() + 60)
            if m.any() and point_polyline_dist(P[m, 0], P[m, 1], pts)[0].min() < lim:
                return False
    h = smooth1d(sample_grid(H, pts[:, 0], pts[:, 1]), min(win, len(pts)))
    ds = np.hypot(*np.diff(pts, axis=0).T)
    return bool((np.abs(np.diff(h)) / np.maximum(ds, 0.1)).max() < grade)


def no_double(pts, skip_ends=3, gap=30.0):
    """nie biegnie tuż obok innej drogi (zdublowana jezdnia); skrzyżowania są w porządku"""
    if len(pts) <= 2 * skip_ends:
        return True
    d, _, e, hw, _, _ = seg_near(pts)
    par = np.abs((direction(pts) * e).sum(1)) > 0.7
    bad = (d < hw + gap) & par
    return not bad[skip_ends:-skip_ends].any()


def add_future(pts, hw, cls, year, title, town):
    """wysokość jezdni (dowiązana do istniejących dróg) i wyrównanie gruntu pod nią"""
    global H
    pts = np.asarray(pts, float)
    h = sample_grid(H, pts[:, 0], pts[:, 1]) + 0.15
    w_ = min(7 if cls == 'ulica' else 21, len(h))
    h = smooth1d(smooth1d(h, w_), w_)
    rdist, rwl, rw = river_info_at(pts[:, 0], pts[:, 1])
    near = rdist < rw + 30
    h = np.where(near, np.maximum(h, rwl + 4.5), h)
    h = np.maximum(smooth1d(h, min(5, len(h))), LV_ + 1.2)
    d, hr, _, rhw, _, _ = seg_near(pts)
    on = np.nonzero(d < rhw + 2.0)[0]          # tu nowa jezdnia leży na istniejącej: ta sama wysokość, płynne dojście
    if len(on):
        k = np.arange(len(pts))
        dist_i = np.abs(k[:, None] - on[None])
        j = dist_i.argmin(1)
        w = np.clip(1 - dist_i[k, j] / 7.0, 0, 1)
        h = h + (hr[on] - h[on])[j] * w * w * (3 - 2 * w)
    dist, arc, cum = polyline_field(pts, hw + 14, GX, GY, -S / 2, CELL, N)
    m = np.isfinite(dist) & (dist < hw + 9)
    jm, im = np.nonzero(m)
    q = np.stack([GX[jm, im], GY[jm, im]], 1)
    dr, _, _, rh2, _, _ = seg_near(q)
    w = (1 - smoothstep(hw + 1.0, hw + 8.0, dist[jm, im])) * smoothstep(1.0, 9.0, dr - rh2)
    w *= smoothstep(4.0, 22.0, river_dist_all[jm, im] - 8.0)
    jj, ii = occ_idx(q[:, 0], q[:, 1])
    w = w * ~_bnear[jj, ii]
    hn = np.interp(arc[jm, im], cum, h) - 0.15
    H[jm, im] += (hn - H[jm, im]) * w
    seg_add(pts, h, hw, 1000 + len(FUTURE))
    FUTURE.append(dict(name='Nowa_%03d' % len(FUTURE), title=title, town=town, cls=cls, hw=hw, pts=pts, h=h, year=float(round(year, 2)),
                       bridge=rdist < rw + 6))


STREET_NAMES = ['Akacjowa', 'Brzozowa', 'Cicha', 'Długa', 'Dworcowa', 'Fiołkowa', 'Górna', 'Jaśminowa', 'Jesienna', 'Klonowa', 'Konwaliowa', 'Krótka', 'Kasztanowa',
                'Leśna', 'Letnia', 'Łąkowa', 'Makowa', 'Miodowa', 'Morelowa', 'Nowa', 'Ogrodnicza', 'Osiedlowa', 'Piaskowa', 'Pogodna', 'Poziomkowa', 'Promienna',
                'Różana', 'Rumiankowa', 'Sadowa', 'Słoneczna', 'Sosnowa', 'Spacerowa', 'Spokojna', 'Szeroka', 'Świerkowa', 'Tęczowa', 'Topolowa', 'Truskawkowa',
                'Widokowa', 'Wiosenna', 'Wiśniowa', 'Wrzosowa', 'Zachodnia', 'Zacisze', 'Zielona', 'Złota', 'Źródlana', 'Żytnia', 'Modrzewiowa', 'Jarzębinowa',
                'Bukowa', 'Dębowa', 'Jodłowa', 'Lawendowa', 'Malinowa', 'Nadrzeczna', 'Okrężna', 'Pagórkowa', 'Polna', 'Przemysłowa', 'Rolna', 'Rzemieślnicza',
                'Srebrna', 'Stokrotki', 'Tulipanowa', 'Urocza', 'Wierzbowa', 'Willowa', 'Zakole', 'Żurawinowa', 'Agrestowa', 'Bzowa', 'Cedrowa', 'Daliowa',
                'Chabrowa', 'Irysowa', 'Jagodowa', 'Kalinowa', 'Liliowa', 'Narcyzowa', 'Orzechowa', 'Perłowa', 'Radosna', 'Storczykowa', 'Werbeny', 'Zimowa']
_used = {t['name']: set() for t in TOWNS}


def street_name(town):
    free = [n for n in STREET_NAMES if n not in _used[town]] or STREET_NAMES
    n = str(frng.choice(free))
    _used[town].add(n)
    return 'ul. ' + n


def by_name(nm):
    return next(r for r in ROADS if r['name'] == nm)


# --- obwodnice: łuk wokół miejscowości od jednej drogi do drugiej (kilka promieni do wyboru)
for tn, k_r, ra_, rb_, yr, title in CFG['ring']:
    t = TOWN_BY_NAME[tn]
    c0 = np.array(t['pos'])
    done = False
    for mul in (1.0, 1.06, 0.94, 1.12, 0.88, 1.2, 1.3, 1.4):
        R = t['r'] * k_r * mul
        ends = []
        for nm in (ra_, rb_):
            p = np.asarray(by_name(nm)['pts'], float)
            dd = np.abs(np.hypot(p[:, 0] - c0[0], p[:, 1] - c0[1]) - R)
            ends.append(p[int(dd.argmin())])
        r0, r1 = (np.hypot(*(e_ - c0)) for e_ in ends)
        a0, a1 = (math.atan2(e_[1] - c0[1], e_[0] - c0[0]) for e_ in ends)
        for sgn in (0, 1):
            d_a = (a1 - a0 + math.pi) % (2 * math.pi) - math.pi
            if sgn:
                d_a -= math.copysign(2 * math.pi, d_a)
            if abs(d_a) > 3.6:
                continue
            nseg = max(6, int(abs(d_a) * R / 8.0))
            u = np.linspace(0, 1, nseg + 1)
            rr = r0 + (r1 - r0) * u + 0.05 * R * np.sin(u * math.pi * 2) * np.sin(u * math.pi)
            aa = a0 + d_a * u
            pts = np.stack([c0[0] + rr * np.cos(aa), c0[1] + rr * np.sin(aa)], 1)
            if ground_ok(pts, 4.5, river=True, grade=0.17, win=21) and no_double(pts, 5):
                add_future(pts, 4.5, 'glowna', yr, title, tn)
                done = True
                break
        if done:
            break
    print('   ', title, 'OK' if done else 'BRAK MIEJSCA')

# --- nowe połączenia między miejscowościami
for li, (na, nb, hw, yr, title) in enumerate(CFG['links']):
    done = False
    # punkty zaczepienia: środek miejscowości, a gdy zabudowa nie puszcza – dowolna droga na jej skraju
    def anchor(tn_, tr_):
        t_ = TOWN_BY_NAME[tn_]
        if tr_ < 6:
            return t_['pos']
        p_ = np.vstack([np.asarray(r['pts'], float)[3:-3] for r in ROADS])
        dd_ = np.hypot(p_[:, 0] - t_['pos'][0], p_[:, 1] - t_['pos'][1]) / t_['r']
        p_ = p_[(dd_ > 0.5) & (dd_ < 2.2)]
        return tuple(p_[int(frng.integers(len(p_)))])
    for tr_ in range(160):
        pts = around_lakes(make_road_path(anchor(na, tr_), anchor(nb, tr_), SEED + 960 + li * 200 + tr_, 0.05 + 0.006 * (tr_ % 20)))
        # początek i koniec tam, gdzie trasa odchodzi od istniejących dróg
        d, _, e, rhw, _, q = seg_near(pts)
        par = np.abs((direction(pts) * e).sum(1)) > 0.55
        busy = (d < rhw + 34) & par
        mid = len(pts) // 2
        bi = np.nonzero(busy[:mid])[0]
        ei = np.nonzero(busy[mid:])[0]
        i0 = int(bi[-1]) + 1 if len(bi) else 0
        i1 = mid + int(ei[0]) if len(ei) else len(pts)
        if i1 - i0 < 25:
            continue
        core_ = pts[i0:i1]

        def join(p):   # prosty dojazd do najbliższej drogi
            _, _, _, _, _, qq = seg_near(p)
            m_ = max(1, int(np.hypot(*(qq[0] - p)) / 8.0))
            return [qq[0] + (p - qq[0]) * s / m_ for s in range(m_)]
        full = np.array(join(core_[0]) + list(core_) + join(core_[-1])[::-1])
        for _ in range(3):
            full[1:-1] = (full[:-2] + 2 * full[1:-1] + full[2:]) / 4
        if ground_ok(full, hw, river=True, grade=0.24, win=31) and no_double(full, 8, 16.0):
            add_future(full, hw, 'glowna', yr, title, na)
            done = True
            break
    print('   ', title, 'OK' if done else 'BRAK MIEJSCA')

# --- miasta: siatka ulic rośnie na zewnątrz, ulica po ulicy
Y0, Y1 = 2000.5, 2031.0
SP = 82.0
for t in TOWNS:
    if t['kind'] != 'miasto':
        continue
    cx, cy = t['pos']
    want = int(CFG['streets'][0] * (1.0 if t['r'] > 400 else 0.55))
    ca_, sa_ = math.cos(0.32), math.sin(0.32)
    nn = int(t['r'] * 1.75 / SP)
    node = lambda i, j: np.array([cx + (i * ca_ - j * sa_) * SP, cy + (i * sa_ + j * ca_) * SP])
    ij = [(i, j) for i in range(-nn, nn + 1) for j in range(-nn, nn + 1) if math.hypot(i, j) * SP < t['r'] * 1.75]
    P = np.array([node(*k) for k in ij])
    d = seg_near(P)[0]
    linked = {k for k, dd in zip(ij, d) if dd < 5.0}
    edge = {}

    def edge_ok(a, b):
        k = (min(a, b), max(a, b))
        if k not in edge:
            pa, pb = node(*a), node(*b)
            pts = pa + (pb - pa) * np.linspace(0, 1, 11)[:, None]
            mid = seg_near(pts[4:7])[0]
            edge[k] = max(math.hypot(*a), math.hypot(*b)) * SP < t['r'] * 1.72 and mid.max() > 9.0 and ground_ok(pts, 3.5) and no_double(pts, 2, 26.0)
        return edge[k]

    # ulice mogą też odchodzić od dróg wylotowych: krawędź siatki, która przecina drogę główną, zaczyna się na skrzyżowaniu
    cross = []
    for a in ij:
        for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            b_ = (a[0] + di, a[1] + dj)
            pts = node(*a) + (node(*b_) - node(*a)) * np.linspace(0, 1, 42)[:, None]
            dd, _, e_, rhw_, idd, _ = seg_near(pts)
            q_ = int(dd.argmin())
            if dd[q_] < 1.5 and 4 < q_ < 30 and (idd[q_] >= 1000 or ROADS[idd[q_]]['cls'] != 'ulica') and math.hypot(*b_) > math.hypot(*a) * 0.9 and edge_ok(a, b_):
                cross.append((a, b_, q_ / 41.0))
    made = 0
    noise = {}
    lastyear = Y0
    while made < want:
        best = None
        starts = [(a, d2, 0.0, [a]) for a in linked for d2 in ((1, 0), (-1, 0), (0, 1), (0, -1))]
        starts += [(a, (b_[0] - a[0], b_[1] - a[1]), u_, [a, b_]) for a, b_, u_ in cross if edge_ok(a, b_)]
        if starts:
            for a, (di, dj), u0, run in starts:
                while len(run) < 4:
                    b_ = (run[-1][0] + di, run[-1][1] + dj)
                    if not edge_ok(run[-1], b_):
                        break
                    run.append(b_)
                    if b_ in linked:
                        break
                if len(run) < 2:
                    continue
                key_ = (a, di, dj, u0 > 0)
                if key_ not in noise:
                    noise[key_] = frng.uniform(0, 0.55)
                cost = math.hypot(*run[-1]) * SP / t['r'] + noise[key_] - 0.1 * len(run)
                if best is None or cost < best[0]:
                    best = (cost, run, u0)
        if best is None:
            break
        run = best[1]
        p0 = node(*run[0]) + (node(*run[1]) - node(*run[0])) * best[2]
        L_ = np.hypot(*(node(*run[-1]) - p0))
        pts = p0 + (node(*run[-1]) - p0) * np.linspace(0, 1, int(round(L_ / 8.0)) + 1)[:, None]
        dd = seg_near(pts)[0]                      # odetnij początek leżący na istniejącej ulicy
        i0 = 0
        while i0 + 6 < len(pts) and dd[i0 + 1] < 4.0:
            i0 += 1
        year = max(lastyear, Y0 + (Y1 - Y0) * made / want) + frng.uniform(0.0, 0.25)
        lastyear = year
        add_future(pts[i0:], 3.5, 'ulica', year, street_name(t['name']), t['name'])
        for a, b_ in zip(run[:-1], run[1:]):
            edge[(min(a, b_), max(a, b_))] = False
            linked.add(b_)
        made += 1
    print('   ', t['name'], 'nowe ulice:', made)

# --- wsie: uliczki odchodzące od istniejących i od nowych dróg
for t in TOWNS:
    if t['kind'] == 'miasto':
        continue
    want = CFG['streets'][1]
    made = tries = 0
    lastyear = Y0 + frng.uniform(0, 3)
    c0 = np.array(t['pos'])
    while made < want and tries < 500:
        tries += 1
        src = [(r, 1999.0) for r in ROADS] + [(r, r['year']) for r in FUTURE]
        A = c0 + np.array([math.cos(a_ := frng.uniform(0, 6.283)), math.sin(a_)]) * frng.uniform(0.1, 1.25) * t['r']
        dq, _, eq, hq, idq, qq = seg_near(A[None])
        if dq[0] > t['r'] * 0.8:
            continue
        rid = int(idq[0])
        py = 1999.0 if rid < 1000 else FUTURE[rid - 1000]['year']
        side = 1 if frng.random() < 0.5 else -1
        dv = np.array([-eq[0][1], eq[0][0]]) * side
        j_ = math.radians(frng.uniform(-12, 12))
        dv = np.array([dv[0] * math.cos(j_) - dv[1] * math.sin(j_), dv[0] * math.sin(j_) + dv[1] * math.cos(j_)])
        L_ = frng.uniform(120, 230)
        pts = make_road_path(qq[0], qq[0] + dv * L_, SEED + 2000 + tries + int(c0[0]) + 7000, 0.05)
        # dojazd do innej drogi kończy ulicę skrzyżowaniem
        do, _, _, ho, _, qo = seg_near(pts, skip=(rid,))
        hit = np.nonzero(do < 15.0)[0]
        if len(hit):
            if hit[0] < 9:
                continue
            pts = np.vstack([pts[:hit[0] + 1], qo[hit[0]]])
        if np.hypot(*(pts[-1] - c0)) > t['r'] * 1.6 or not ground_ok(pts, 3.0) or not no_double(pts, 3, 34.0):
            continue
        year = max(lastyear, py + 0.6, Y0 + (Y1 - Y0) * made / want) + frng.uniform(0.0, 3.0)
        if year > Y1 + 1:
            break
        lastyear = max(lastyear, year - 2.5)
        add_future(pts, 3.0, 'ulica', year, street_name(t['name']), t['name'])
        made += 1

# --- rezerwa pod przyszłe drogi: bez drzew i domów
for rd_ in FUTURE:
    dist, _, _ = polyline_field(rd_['pts'], rd_['hw'] + 6, LX, LY, -S / 2 + LCELL / 2, LCELL, LN)
    occ |= dist < rd_['hw'] + 2.5

# --- domy przy nowych drogach: powstają 3–60 miesięcy po otwarciu drogi (gra skraca lata domów trzykrotnie, stąd mnożnik)
_n0 = len(GROWTH)
for rd_ in FUTURE:
    pts = rd_['pts']
    seg = np.diff(pts, axis=0)
    seglen = np.hypot(seg[:, 0], seg[:, 1])
    cum = np.concatenate([[0], np.cumsum(seglen)])
    s = frng.uniform(4, 14)
    main = rd_['cls'] != 'ulica'
    while s < cum[-1] - 2:
        k = max(min(np.searchsorted(cum, s) - 1, len(seg) - 1), 0)
        p = pts[k] + seg[k] * (s - cum[k]) / max(seglen[k], 1e-6)
        dx, dy = seg[k] / max(seglen[k], 1e-6)
        ang = math.atan2(dy, dx)
        town, rel = nearest_town(p[0], p[1])
        city = town['kind'] == 'miasto'
        step = 8.0
        for side in (1, -1):
            if frng.random() > ((0.05 if main else 0.62) if city else (0.04 if main else 0.5)):
                continue
            if city:
                proto = frng.choice(['house_modern', 'house_tall', 'block', 'townhouse', 'shop'], p=[0.46, 0.16, 0.2, 0.1, 0.08])
                setback = frng.uniform(3.5, 7.0)
            else:
                proto = frng.choice(['house_modern', 'house_small', 'house_tall'], p=[0.6, 0.18, 0.22])
                setback = frng.uniform(6.0, 11.0)
            w, d = PROTO_DIMS[str(proto)]
            off = rd_['hw'] + setback + d / 2
            cx, cy = p[0] - dy * side * off, p[1] + dx * side * off
            if len(_avoid) and np.hypot(_avoid[:, 0] - cx, _avoid[:, 1] - cy).min() < 45:
                continue
            if try_place(str(proto), cx, cy, ang if side == 1 else ang + math.pi, tint=float(frng.random())):
                year = rd_['year'] + 0.25 + frng.uniform(0, 1) ** 1.5 * 5.0
                pop = {'block': 120, 'townhouse': 14, 'shop': 0}.get(str(proto), 3.4)
                GROWTH.append(dict(proto=str(proto), x=float(cx), y=float(cy), year=float(2000 + (year - 2000) * 3), town=town['name'], pop=float(pop)))
                step = max(step, w + frng.uniform(3, 8))
        s += step
print('[mapa] przyszłe drogi:', len(FUTURE), 'domy przy nich:', len(GROWTH) - _n0)
