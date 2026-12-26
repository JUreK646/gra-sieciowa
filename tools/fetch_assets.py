#!/usr/bin/env python3
"""
Pobiera darmowe zasoby CC0 z Poly Haven (https://polyhaven.com, licencja CC0) do assets/.
Pliki nie są trzymane w gicie – po sklonowaniu repo uruchom:

    python3 tools/fetch_assets.py

Tekstury: albedo (diff), normalne OpenGL (nor_gl), ARM (AO/Roughness/Metalness).
"""
import json, os, sys, urllib.request, concurrent.futures as cf

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets')
API = 'https://api.polyhaven.com/files/'
UA = {'User-Agent': 'gra-sieciowa-asset-fetch/1.0'}
RES = '2k'

# nazwa w grze -> id na Poly Haven
TEXTURES = {
    'grass': 'leafy_grass',
    'meadow': 'sparse_grass',
    'forest_floor': 'forrest_ground_01',
    'soil': 'farm_soil',
    'furrows': 'farm_furrows',
    'rock': 'rock_ground',
    'mud': 'brown_mud_02',
    'gravel': 'gravel_ground_01',
    'asphalt': 'asphalt_02',
    'plaster': 'beige_wall_001',
    'brick': 'brick_wall_02',
    'concrete': 'concrete_wall_004',
    'roof_tiles': 'clay_roof_tiles',
    'roof_metal': 'corrugated_iron',
    'planks': 'brown_planks_05',
    'pavement': 'brick_pavement_02',
}
# z modeli drzew bierzemy tylko tekstury (modele mają miliony trójkątów)
MODEL_TEXTURES = {
    'pine': ('pine_tree_01', ['twig_diff', 'twig_alpha', 'twig_nor_gl', 'bark_diff', 'bark_nor_gl', 'bark_arm']),
    'leafy': ('tree_small_02', None),   # None -> wykryj automatycznie mapy gałązek/kory
}
HDRI = ('kloofendal_48d_partly_cloudy_puresky', '4k')


def get_json(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=60) as r:
        return json.load(r)


def download(url, dest):
    if os.path.exists(dest) and os.path.getsize(dest) > 0:
        return dest, False
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    tmp = dest + '.part'
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=300) as r, open(tmp, 'wb') as f:
        while True:
            b = r.read(1 << 16)
            if not b:
                break
            f.write(b)
    os.replace(tmp, dest)
    return dest, True


def main():
    jobs = []
    for name, pid in TEXTURES.items():
        files = get_json(API + pid)
        for key, out in (('Diffuse', 'albedo'), ('nor_gl', 'normal'), ('arm', 'arm')):
            url = files[key][RES]['jpg']['url']
            jobs.append((url, os.path.join(ROOT, 'textures', name, out + '.jpg')))
    for name, (pid, maps) in MODEL_TEXTURES.items():
        files = get_json(API + pid)
        if maps is None:
            maps = [k for k in files if any(s in k for s in ('diff', 'alpha', 'nor_gl', 'arm'))
                    and k not in ('Diffuse', 'arm', 'nor_gl')]
        for k in maps:
            if k not in files:
                print('brak mapy', pid, k)
                continue
            fmt = 'png' if 'png' in files[k][RES] and 'alpha' in k else 'jpg'
            url = files[k][RES][fmt]['url']
            jobs.append((url, os.path.join(ROOT, 'textures', 'tree_' + name, k + '.' + fmt)))
    files = get_json(API + HDRI[0])
    jobs.append((files['hdri'][HDRI[1]]['hdr']['url'], os.path.join(ROOT, 'hdri', 'sky.hdr')))

    print(f'Pobieranie {len(jobs)} plików do {os.path.normpath(ROOT)} …')
    with cf.ThreadPoolExecutor(6) as ex:
        for dest, new in ex.map(lambda j: download(*j), jobs):
            print(('  + ' if new else '  = ') + os.path.relpath(dest, ROOT))
    print('Gotowe.')


if __name__ == '__main__':
    sys.exit(main())
