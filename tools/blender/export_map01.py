"""
Eksport sceny Blendera (kolekcja "Map01") do formatu silnika.

    exec(open('/home/jurek/Desktop/gra/tools/blender/export_map01.py').read())   # po generatorze (używa CFG)

Czyta to, co jest w scenie (a nie dane generatora), więc ręczne poprawki w Blenderze
(rzeźbienie terenu, przesuwanie punktów instancji, nowe drogi) trafiają do gry.

Układ silnika (jak glTF / WebGL): X = wschód, Y = góra, Z = południe.
Blender (x, y, z)  ->  silnik (x, z, -y). Obrót wokół osi pionowej pozostaje ten sam.

Pliki w public/maps/map01/:
  map.json        opis mapy (miejscowości, drogi, rzeki, pliki)
  heightmap.bin   Float32 res*res, wiersz 0 = północ (z = -size/2)
  albedo.png      kolor terenu (zapisany przez generator)
  meshes.json/bin siatki prototypów (budynki, drzewa) i obiektów statycznych (drogi, woda)
  instances.bin   Float32 [x, y, z, rot, scale, tint] na instancję
"""
import bpy, json, os, sys, hashlib
import numpy as np

PROJECT = '/home/jurek/Desktop/gra'
MAP = next((a[4:] for a in sys.argv if a.startswith('map=')), 'map01')
OUT = os.path.join(PROJECT, 'assets', 'maps', MAP)
bpy.context.view_layer.update()  # w trybie bez UI macierze świata nie są jeszcze przeliczone
os.makedirs(OUT, exist_ok=True)


def to_engine(co):
    co = np.asarray(co, dtype=np.float32).reshape(-1, 3)
    return np.stack([co[:, 0], co[:, 2], -co[:, 1]], 1)


def coll_objects(name):
    c = bpy.data.collections.get(name)
    return list(c.objects) if c else []


# ---------------- teren
ter = bpy.data.objects['Terrain']
size = float(ter['map_size'])
res = int(ter['map_res'])
me = ter.data
co = np.empty(len(me.vertices) * 3, dtype=np.float32)
me.vertices.foreach_get('co', co)
H = co.reshape(res, res, 3)[:, :, 2]
H = H[::-1, :].astype('<f4')          # wiersz 0 = północ
H.tofile(os.path.join(OUT, 'heightmap.bin'))

# ---------------- siatki
blob = bytearray()


def push(arr):
    global blob
    arr = np.ascontiguousarray(arr, dtype='<f4')
    HASH.update(arr.tobytes())
    off = len(blob)
    blob += arr.tobytes()
    return off


def mat_info(m):
    if m is None:
        return dict(name='None', color=[0.8, 0.8, 0.8], tint=0, rough=0.8, emissive=0.0)
    col = list(m.get('engine_color', list(m.diffuse_color)[:3]))
    return dict(name=m.name, color=[float(v) for v in col], tint=int(m.get('engine_tint', 0)),
                rough=float(m.get('engine_rough', 0.8)), emissive=float(m.get('engine_emissive', 0.0)))


def export_mesh(ob, apply_world):
    global HASH
    HASH = hashlib.md5()
    me_ = ob.data
    me_.calc_loop_triangles()
    nt = len(me_.loop_triangles)
    if nt == 0:
        return None
    tl = np.empty(nt * 3, dtype=np.int64)
    me_.loop_triangles.foreach_get('loops', tl)
    tm = np.empty(nt, dtype=np.int64)
    me_.loop_triangles.foreach_get('material_index', tm)
    lv = np.empty(len(me_.loops), dtype=np.int64)
    me_.loops.foreach_get('vertex_index', lv)
    vco = np.empty(len(me_.vertices) * 3, dtype=np.float64)
    me_.vertices.foreach_get('co', vco)
    vco = vco.reshape(-1, 3)
    cn = np.empty(len(me_.loops) * 3, dtype=np.float64)
    me_.corner_normals.foreach_get('vector', cn)
    cn = cn.reshape(-1, 3)
    uv = None
    if me_.uv_layers.active:
        uv = np.empty(len(me_.loops) * 2, dtype=np.float64)
        me_.uv_layers.active.data.foreach_get('uv', uv)
        uv = uv.reshape(-1, 2)
    if apply_world:
        M = np.array(ob.matrix_world)
        vco = vco @ M[:3, :3].T + M[:3, 3]
        cn = cn @ np.linalg.inv(M[:3, :3])
        cn /= np.maximum(np.linalg.norm(cn, axis=1, keepdims=True), 1e-9)
    tl = tl.reshape(nt, 3)
    subs = []
    bmin = np.full(3, np.inf)
    bmax = np.full(3, -np.inf)
    for mi in np.unique(tm):
        loops = tl[tm == mi].ravel()
        pos = to_engine(vco[lv[loops]])
        nrm = to_engine(cn[loops])
        bmin = np.minimum(bmin, pos.min(0))
        bmax = np.maximum(bmax, pos.max(0))
        m = me_.materials[mi] if mi < len(me_.materials) else None
        sub = dict(material=mat_info(m), count=int(len(loops)),
                   position=push(pos), normal=push(nrm))
        if uv is not None:
            sub['uv'] = push(uv[loops])
        subs.append(sub)
    return dict(submeshes=subs, bounds=[bmin.tolist(), bmax.tolist()], hash=HASH.hexdigest())


# Wspólne prototypy (domy, drzewa, sprzęt) leżą tylko w map01; inne mapy zapisują te, które się różnią (np. most kablowy bazy).
common = {}
if MAP != 'map01':
    with open(os.path.join(PROJECT, 'assets', 'maps', 'map01', 'meshes.json'), encoding='utf-8') as f:
        common = {k: v.get('hash') for k, v in json.load(f)['meshes'].items()}
meshes = {}
for ob in coll_objects('Prototypes'):
    if ob.type == 'MESH':
        mark = len(blob)
        r = export_mesh(ob, apply_world=False)
        if r and common.get(ob.name) == r['hash']:
            del blob[mark:]
        elif r:
            r['proto'] = 1
            meshes[ob.name] = r
            if common:
                print('[export] własny prototyp:', ob.name)
static = []
for cname in ('Roads', 'Water'):
    for ob in coll_objects(cname):
        if ob.type == 'MESH':
            r = export_mesh(ob, apply_world=True)
            if r:
                meshes[ob.name] = r
                static.append(dict(mesh=ob.name, kind=ob.get('kind', cname.lower())))

# ---------------- instancje
groups = []
parts = []
offset = 0
for ob in coll_objects('Instances'):
    proto = ob.get('proto')
    if not proto or ob.type != 'MESH':
        continue
    me_ = ob.data
    n = len(me_.vertices)
    p = np.empty(n * 3, dtype=np.float32)
    me_.vertices.foreach_get('co', p)
    M = np.array(ob.matrix_world)
    p = p.reshape(-1, 3) @ M[:3, :3].T + M[:3, 3]
    attrs = {}
    for an, default in (('rot', 0.0), ('scale', 1.0), ('tint', 0.5), ('pitch', 0.0)):
        a = np.full(n, default, dtype=np.float32)
        if an in me_.attributes:
            me_.attributes[an].data.foreach_get('value', a)
        attrs[an] = a
    e = to_engine(p)
    arr = np.stack([e[:, 0], e[:, 1], e[:, 2], attrs['rot'], attrs['scale'], attrs['tint'], attrs['pitch']], 1).astype('<f4')
    parts.append(arr)
    groups.append(dict(proto=proto, offset=offset, count=int(n)))
    offset += n
inst = np.concatenate(parts) if parts else np.zeros((0, 7), '<f4')
inst.tofile(os.path.join(OUT, 'instances.bin'))

# ---------------- miejscowości, drogi, rzeki
towns = []
for ob in coll_objects('Towns'):
    if 'town_name' not in ob:
        continue
    e = to_engine(np.array(ob.matrix_world.translation))[0]
    towns.append(dict(name=ob.get('town_name', ob.name), kind=ob.get('kind', 'wies'),
                      population=int(ob.get('population', 0)), radius=float(ob.get('radius', 200)),
                      position=[float(v) for v in e]))
roads = []
for ob in coll_objects('Roads'):
    cl = ob.get('centerline')
    if cl is None:
        continue
    pts = to_engine(np.array(cl, dtype=np.float32).reshape(-1, 3))
    roads.append(dict(name=ob.name, cls=ob.get('road_class', 'glowna'), halfWidth=float(ob.get('half_width', 4)),
                      points=np.round(pts, 2).tolist()))
future = []
for ob in coll_objects('RoadsFuture'):
    r = export_mesh(ob, apply_world=True)
    if not r:
        continue
    meshes[ob.name] = r
    pts = to_engine(np.array(ob['centerline'], dtype=np.float32).reshape(-1, 3))
    future.append(dict(name=ob.name, title=ob['title'], town=ob['town'], year=float(ob['year']), cls=ob['road_class'], halfWidth=float(ob['half_width']),
                       points=np.round(pts, 2).tolist()))
future.sort(key=lambda r: r['year'])
water = []
for ob in coll_objects('Water'):
    d = dict(name=ob.name, kind=ob.get('kind', 'water'), mesh=ob.name)
    if 'water_level' in ob:
        d['level'] = float(ob['water_level'])
    water.append(d)

with open(os.path.join(OUT, 'meshes.bin'), 'wb') as f:
    f.write(blob)
with open(os.path.join(OUT, 'meshes.json'), 'w', encoding='utf-8') as f:
    json.dump(dict(bin='meshes.bin', meshes=meshes), f, ensure_ascii=False)
city = max(towns, key=lambda t: t['population']) if towns else dict(position=[0, 0, 0])
base = None
bob = bpy.data.objects.get('Base')
if bob:
    bp = to_engine(np.array(bob.location))[0]
    gp = to_engine(np.array([bob['garage_x'], bob['garage_y'], bob.location.z]))[0]
    base = dict(name=bob.get('base_name', 'Baza'), position=[float(v) for v in bp],
                garage=[float(v) for v in gp], rotation=float(bob.rotation_euler.z), colliders=[])
    cl = list(bob.get('colliders', []))
    for k in range(0, len(cl), 6):
        x, y, hu, hv, r, typ = cl[k:k + 6]
        base['colliders'].append([float(x), float(-y), float(hu), float(hv), float(r), float(typ)])
    for key in ('door', 'shovel', 'rack', 'computer', 'lamp'):
        if key in bob:
            v = list(bob[key])
            base[key] = [float(v[0]), float(v[2]), float(-v[1])]
    base['provider'] = bob.get('provider', '')
    if 'tower_data' in bob:
        td = json.loads(bob['tower_data'])
        conv = lambda v: [float(v[0]), float(v[2]), float(-v[1])]
        for k in ('ladder_bottom', 'ladder_top', 'patch_source', 'drum', 'drum_ac', 'drum_fiber', 'drum_dc', 'jumper_source'):
            if k in td:
                td[k] = conv(td[k])
        for sl in td.get('garage_slots', []) + td.get('tower_slots', []):
            sl['origin'] = conv(sl['origin'])
        if 'van' in td:
            v = td['van']
            for k in ('spawn', 'gate', 'drop'):
                v[k] = conv(v[k])
        if 'hoist' in td:
            td['hoist'] = {k: conv(v) for k, v in td['hoist'].items()}
        if 'cable_route' in td:
            td['cable_route'] = [conv(v) for v in td['cable_route']]
            td['sector_routes'] = [[conv(v) for v in r] for r in td['sector_routes']]
        td['platform'] = [conv(v) for v in td['platform']]
        cab = td['cabinet']
        cab['pos'] = conv(cab['pos'])
        cab['front'] = conv(cab['front'])
        for sl in cab['slots']:
            sl['origin'] = conv(sl['origin'])
        for pt in cab['ddf']:
            pt['pos'] = conv(pt['pos'])
        for it in td['items']:
            it['pos'] = conv(it['pos'])
        base['station'] = td
    if 'rack_devices' in bob:
        devs = json.loads(bob['rack_devices'])
        for d in devs:
            for pt in d['ports']:
                x, y, z = pt['pos']
                pt['pos'] = [x, z, -y]
                if 'dir' in pt:
                    dx, dy, dz = pt['dir']
                    pt['dir'] = [dx, dz, -dy]
        base['rack_devices'] = devs
sun = bpy.data.objects.get('Sun')
sun_dir = [0.4, 0.8, 0.3]
if sun:
    d = np.array(sun.matrix_world.to_3x3()) @ np.array([0, 0, 1.0])
    sun_dir = [float(v) for v in to_engine(d)[0]]

meta = dict(
    name='Mapa %d – %s' % (CFG['no'], CFG['title']), title=CFG['title'], desc=CFG['desc'], version=2,
    protoFrom='' if MAP == 'map01' else 'map01', size=size, resolution=res, cell=size / (res - 1),
    heightmap='heightmap.bin', albedo='albedo.png', splat=['splat0.png', 'splat1.png'],
    heightMin=float(H.min()), heightMax=float(H.max()),
    meshes='meshes.json', instances=dict(file='instances.bin', stride=7, groups=groups),
    static=static, towns=towns, roads=roads, futureRoads=future, water=water,
    spawn=dict(position=base['position'] if base else city['position']), sunDirection=sun_dir, base=base,
)
with open(os.path.join(OUT, 'map.json'), 'w', encoding='utf-8') as f:
    json.dump(meta, f, ensure_ascii=False, separators=(',', ':'))

with open(os.path.join(OUT, 'info.json'), 'w', encoding='utf-8') as f:   # krótki opis do ekranu nowej gry
    json.dump(dict(title=CFG['title'], desc=CFG['desc'], no=CFG['no'], size=size, towns=len(towns), population=sum(t['population'] for t in towns),
                   future=len(future)), f, ensure_ascii=False, indent=1)

print('[export] heightmap %dx%d, meshes %d (%.1f MB), instances %d, towns %d, roads %d, future %d' % (
    res, res, len(meshes), len(blob) / 1e6, len(inst), len(towns), len(roads), len(future)))
