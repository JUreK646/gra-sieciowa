"""Światło wnętrz (Cycles, na wierzchołki) i eksport siedzib do assets/office/office.{json,bin}. Uruchamiane bez okna:
flatpak run org.blender.Blender -b --factory-startup --python /home/jurek/Desktop/gra/tools/blender/office_export.py -- 1 2 3 czesci [probki=64]
Każdy poziom zapisuje się osobno (assets/office/poziomN.npz), na końcu wszystkie razem trafiają do jednej paczki."""
import bpy, bmesh, json, math, os, sys, time
import numpy as np
ARG = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
CO = tuple(a for a in ARG if '=' not in a) or ('1', '2', '3', 'czesci'); PR = int(next((a[7:] for a in ARG if a.startswith('probki=')), 64))
ns = {'CO': CO}
exec(compile(open('/home/jurek/Desktop/gra/tools/blender/office.py').read(), 'office.py', 'exec'), ns)
PROJECT, MATS, META_PLIK = ns['PROJECT'], ns['MATS'], ns['META_PLIK']; OUT = PROJECT + '/assets/office/'; TMP = PROJECT + '/build/office/'; os.makedirs(TMP, exist_ok=True)
ZEW = ('Bryła', 'Elewacja', 'Dach', 'Teren')
sc = bpy.data.scenes[ns['SCN']]; sc.render.engine = 'CYCLES'; sc.cycles.device = 'CPU'; sc.cycles.use_denoising = False; sc.cycles.max_bounces = 5; sc.cycles.diffuse_bounces = 4; sc.cycles.transparent_max_bounces = 16; sc.cycles.caustics_reflective = sc.cycles.caustics_refractive = False; sc.render.threads_mode = 'FIXED'; sc.render.threads = 6; sc.cycles.use_light_tree = True
sc.render.bake.target = 'VERTEX_COLORS'
W = sc.world or bpy.data.worlds.new('W'); sc.world = W; W.use_nodes = True; BG = next(n for n in W.node_tree.nodes if n.type == 'BACKGROUND')


def swiat(v): BG.inputs[0].default_value = (v, v, v, 1); BG.inputs[1].default_value = 1 if v else 0


def proste(m, lampy):
    """materiał do wypalania: kolor rozproszony, szkło przezroczyste, lampy tylko w pierwszym przebiegu"""
    d = MATS[m.name]; nt = m.node_tree; nt.nodes.clear(); o = nt.nodes.new('ShaderNodeOutputMaterial')
    if d['kind'] == 8: s = nt.nodes.new('ShaderNodeBsdfTransparent'); s.inputs[0].default_value = (.86, .88, .88, 1)
    elif d['kind'] == 6 or (d['kind'] == 9 and d['emis']): s = nt.nodes.new('ShaderNodeEmission'); s.inputs[0].default_value = (*[min(1, c) * (.35 if d['kind'] == 9 else 1) for c in d['color']], 1); s.inputs[1].default_value = d['emis'] if lampy else 0
    else:
        s = nt.nodes.new('ShaderNodeBsdfDiffuse'); f = {'dab': (.36, .22, .13), 'fornir': (.42, .29, .18), 'gres': (.52, .52, .51), 'wykladzina': (.3, .3, .32), 'brick': (.33, .19, .14), 'concrete': (.33, .32, .30), 'plaster': (.45, .41, .36), 'pavement': (.2, .19, .18), 'planks': (.32, .24, .17)}.get(d['tex'], (1, 1, 1)); s.inputs[0].default_value = (*[min(.82, c * k) for c, k in zip(d['color'], f)], 1)
    nt.links.new(s.outputs[0], o.inputs[0])


def zagesc(ob, dl):
    b = bmesh.new(); b.from_mesh(ob.data); piec = [i for i, m in enumerate(ob.data.materials) if MATS[m.name]['kind'] in (0, 4)]
    for _ in range(7):
        e = [e for e in b.edges if e.calc_length() > dl and any(f.material_index in piec for f in e.link_faces)]
        if not e: break
        bmesh.ops.subdivide_edges(b, edges=e, cuts=1, use_grid_fill=True)
    b.to_mesh(ob.data); b.free()


def wypal(obs, attr, pr):
    bpy.ops.object.select_all(action='DESELECT')
    for o in obs:
        a = o.data.color_attributes.get(attr) or o.data.color_attributes.new(attr, 'FLOAT_COLOR', 'CORNER'); o.data.color_attributes.active_color = a; o.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]; sc.cycles.samples = pr; bpy.ops.object.bake(type='DIFFUSE', pass_filter={'DIRECT', 'INDIRECT'}, target='VERTEX_COLORS', use_clear=False)


def tablice(ob):
    ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()); me = ev.to_mesh(); me.calc_loop_triangles(); nt = len(me.loop_triangles); nl = len(me.loops)
    g = lambda col, a, n, t: (lambda x: (col.foreach_get(a, x), x)[1])(np.empty(n, t))
    tl = g(me.loop_triangles, 'loops', nt * 3, np.int64); tm = g(me.loop_triangles, 'material_index', nt, np.int64); lv = g(me.loops, 'vertex_index', nl, np.int64); co = g(me.vertices, 'co', len(me.vertices) * 3, np.float32).reshape(-1, 3); cn = g(me.corner_normals, 'vector', nl * 3, np.float32).reshape(-1, 3)
    uv = g(me.uv_layers.active.data, 'uv', nl * 2, np.float32).reshape(-1, 2) if me.uv_layers.active else np.zeros((nl, 2), np.float32); M = np.array(ob.matrix_world, np.float32)
    r = dict(tl=tl, tm=np.repeat(tm, 3), pos=co[lv] @ M[:3, :3].T + M[:3, 3], nrm=cn, uv=uv, lv=lv, ed=g(me.edges, 'vertices', len(me.edges) * 2, np.int64).reshape(-1, 2), mats=[m.name for m in me.materials]); ev.to_mesh_clear(); return r


def swiatlo(ob, A):
    """wartości z rogów: średnia w punktach o tej samej normalnej, potem zasypanie punktów schowanych w innych bryłach"""
    n = len(A['lv']); buf = np.empty(n * 4, np.float32); v = np.empty((n, 2), np.float32)
    for k, a in enumerate(('lampy', 'niebo')): ob.data.color_attributes[a].data.foreach_get('color', buf); v[:, k] = buf.reshape(-1, 4)[:, :3].mean(1)
    key = np.concatenate([np.round(A['pos'] * 500), np.round(A['nrm'] * 4)], 1).astype(np.int64); _, inv = np.unique(key, axis=0, return_inverse=True); inv = inv.ravel(); m = inv.max() + 1
    s = np.stack([np.bincount(inv, v[:, k], m) for k in (0, 1)], 1) / np.bincount(inv, minlength=m)[:, None]; zle = s.sum(1) < 2e-3
    tri = inv[A['tl']].reshape(-1, 3); E = np.concatenate([tri[:, [0, 1]], tri[:, [1, 2]], tri[:, [2, 0]]]); E = np.concatenate([E, E[:, ::-1]])
    for _ in range(4):
        e = E[zle[E[:, 0]] & ~zle[E[:, 1]]]
        if not len(e): break
        c = np.bincount(e[:, 0], minlength=m); ok = c > 0
        for k in (0, 1): s[ok, k] = np.bincount(e[:, 0], s[e[:, 1], k], m)[ok] / c[ok]
        zle &= ~ok
    # lekkie wygładzenie szumu po krawędziach
    for _ in range(2): c = np.bincount(E[:, 0], minlength=m).clip(1); s = .6 * s + .4 * np.stack([np.bincount(E[:, 0], s[E[:, 1], k], m) / c for k in (0, 1)], 1)
    return s[inv].astype(np.float32)


def paczka(nazwa, czesci, wyn):
    P = {}
    for A, L in czesci:
        for i, mn in enumerate(A['mats']):
            l = A['tl'][A['tm'] == i]
            if not len(l): continue
            pos = A['pos'][l]; nrm = A['nrm'][l]; uv = A['uv'][l]; k = MATS[mn]['kind'] if mn in MATS else None
            if L is not None and k in (0, 4): uv = L[l]
            P.setdefault(mn, []).append((pos[:, [0, 2, 1]] * (1, 1, -1), nrm[:, [0, 2, 1]] * (1, 1, -1), uv, L is not None and k in (0, 4)))
    for mn, q in P.items(): wyn['%s|%s|%d' % (nazwa, mn, q[0][3])] = np.concatenate([np.concatenate([a, b, c], 1) for a, b, c, _ in q]).astype('<f4')


for nr in [c for c in CO if c in '123']:
    t0 = time.time(); c = bpy.data.collections['Biuro ' + nr]; obs = [o for o in c.objects if o.type == 'MESH']
    for q in bpy.data.collections:
        if q.name.startswith('Biuro '): q.hide_render = q is not c; q.hide_viewport = q is not c
    for o in obs: zagesc(o, .42 if 'Bryła' in o.name else 1.1 if o.name.split(' ', 1)[1] in ZEW else .6)
    zewn = []   # grunt i zamknięta brama tylko na czas wypalania
    for nm, v, m in (('grunt', [(-60, -60, 0), (60, -60, 0), (60, 60, 0), (-60, 60, 0)], (.20, .20, .15)), ('brama', [(-1.45, -2.68, .1), (1.45, -2.68, .1), (1.45, -2.68, 2.4), (-1.45, -2.68, 2.4)], (.5, .5, .5))):
        me = bpy.data.meshes.new(nm); me.from_pydata(v, [], [(0, 1, 2, 3)]); o = bpy.data.objects.new(nm, me); c.objects.link(o); zewn.append(o); mt = bpy.data.materials.new('T_' + nm); mt.use_nodes = True; mt.node_tree.nodes.clear(); d = mt.node_tree.nodes.new('ShaderNodeBsdfDiffuse'); d.inputs[0].default_value = (*m, 1); mt.node_tree.links.new(d.outputs[0], mt.node_tree.nodes.new('ShaderNodeOutputMaterial').inputs[0]); me.materials.append(mt)
    mm = {m.name: m for o in obs for m in o.data.materials}
    for a, lampy in (('lampy', True), ('niebo', False)):
        for m in mm.values(): proste(m, lampy)
        swiat(0 if lampy else 1); wypal(obs, a, PR if lampy else PR // 2 + 8); print('[biuro %s] %s %.0f s' % (nr, a, time.time() - t0), flush=True)
    A = {o.name.split(' ', 1)[1]: (lambda t: (t, swiatlo(o, t)))(tablice(o)) for o in obs}; wyn = {}
    for t, L in A.values():   # część garażowa: jedna świetlówka to za mało na wygodne wpinanie kabli
        q = t['pos']; L[(q[:, 0] > -1.565) & (q[:, 0] < 1.61) & (q[:, 1] > -2.75) & (q[:, 1] < 2.77) & (q[:, 2] < 2.76), 0] *= 1.7
    if nr == '3':   # piętro ma ciemniejsze meble i ściany – mocniejsze lampy
        for t, L in A.values(): L[:, 0] *= 1 + 1.1 * np.clip((t['pos'][:, 2] - 3.0) / .3, 0, 1)
    paczka('siedziba_%s' % nr, [v for k, v in A.items() if k in ZEW], wyn); paczka('siedziba_%s_w' % nr, [v for k, v in A.items() if k not in ZEW], wyn); np.savez_compressed(TMP + 'poziom%s.npz' % nr, **wyn)
    for nm in ('siedziba_%s' % nr, 'siedziba_%s_w' % nr): print('[biuro %s] %s: %d trójkątów, %d materiałów' % (nr, nm, sum(len(v) for k, v in wyn.items() if k.split('|')[0] == nm) // 3, sum(k.split('|')[0] == nm for k in wyn)), flush=True)
    for o in zewn: bpy.data.objects.remove(o)

if 'czesci' in CO:
    wyn = {}
    for o in bpy.data.collections['Biuro części'].objects: paczka(o.name, [(tablice(o), None)], wyn)
    # szafa, rozdzielnica i ich kable z dotychczasowego wnętrza garażu (bez biurka i półki)
    with bpy.data.libraries.load(PROJECT + '/blender/map01.blend', link=False) as (a, b): b.objects = ['base_garage_interior']
    o = b.objects[0]; bm = bmesh.new(); bm.from_mesh(o.data); widz = set(); zle = []
    for f in bm.faces:
        if f in widz: continue
        st = [f]; wys = []; widz.add(f)
        while st:
            q = st.pop(); wys.append(q)
            for v in q.verts:
                for r in v.link_faces:
                    if r not in widz: widz.add(r); st.append(r)
        P = np.array([v.co[:] for q in wys for v in q.verts]); mn, mx = P.min(0), P.max(0)
        if not ((mn[0] > .74 and mn[1] > 1.69) or (mn[0] > 1.35 and mn[1] > -.05 and mx[1] < .55 and mn[2] > 1.1)): zle += wys
    bmesh.ops.delete(bm, geom=zle, context='FACES'); bm.to_mesh(o.data); bm.free(); sc.collection.objects.link(o); o.matrix_world.identity(); bpy.context.view_layer.update()
    paczka('siedziba_szafa', [(tablice(o), None)], wyn); np.savez_compressed(TMP + 'czesci.npz', **wyn); print('szafa:', sum(len(v) for k, v in wyn.items() if k.startswith('siedziba_szafa')) // 3, 'trójkątów')

# --- jedna paczka dla gry
meshes = {}; blob = bytearray(); razem = [0, 0]


def wspolne(v):
    """wierzchołki wspólne dla sąsiednich trójkątów zapisane raz (kolejność pierwszego użycia – dobra dla pamięci podręcznej karty)"""
    _, a, inv = np.unique(np.round(v * (2000, 2000, 2000, 60, 60, 60, 300, 300)).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    kol = np.argsort(a); nr = np.empty_like(kol); nr[kol] = np.arange(len(kol)); return v[a[kol]], nr[inv.ravel()].astype('<u4')


for pl in ('poziom1', 'poziom2', 'poziom3', 'czesci'):
    if not os.path.exists(TMP + pl + '.npz'): continue
    Z = np.load(TMP + pl + '.npz')
    for k in Z.files:
        nazwa, mn, piecz = k.split('|'); v = Z[k]; n = len(v); v, ix = wspolne(v); e = meshes.setdefault(nazwa, dict(submeshes=[], bounds=[[1e9] * 3, [-1e9] * 3], proto=1)); off = []
        for a, b_ in ((0, 3), (3, 6), (6, 8)): off.append(len(blob)); blob += np.ascontiguousarray(v[:, a:b_], '<f4').tobytes()
        oi = len(blob); blob += ix.tobytes(); razem[0] += n; razem[1] += len(v)
        d = MATS.get(mn); s = dict(material=dict(name=mn, color=d['color'] if d else [.8] * 3, rough=d['rough'] if d else .8), count=n, index=oi, position=off[0], normal=off[1], uv=off[2])
        if d: s['material'].update(kind=d['kind'], tex=d['tex'], metal=d['metal'], tile=d['tile'], emis=d['emis'], bake=int(piecz))
        e['submeshes'].append(s); e['bounds'] = [np.minimum(e['bounds'][0], v[:, :3].min(0)).tolist(), np.maximum(e['bounds'][1], v[:, :3].max(0)).tolist()]
open(OUT + 'office.bin', 'wb').write(blob); json.dump(dict(meshes=meshes, poziomy=json.load(open(META_PLIK))), open(OUT + 'office.json', 'w'), ensure_ascii=False)
print('[biuro] zapisano', len(meshes), 'modeli, %.1f MB, wierzchołków %d zamiast %d' % (len(blob) / 1e6, razem[1], razem[0]))
