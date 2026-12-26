# Podgląd modelu Iveco Daily w otwartym Blenderze (bez generowania całej mapy).
# W Blenderze: exec(open('/home/jurek/Desktop/gra/tools/blender/van_preview.py').read())
import os
import re
import math
import bpy
import bmesh
import numpy as np

PROJECT = '/home/jurek/Desktop/gra'
SRC = open(os.path.join(PROJECT, 'tools', 'blender', 'generate_map01.py')).read()

# kolekcja podglądu (czyszczona przy każdym uruchomieniu)
for ob in list(bpy.data.objects):
    if ob.get('van_preview'):
        bpy.data.objects.remove(ob, do_unlink=True)
C_PROTO = bpy.data.collections.get('VanPreview') or bpy.data.collections.new('VanPreview')
if C_PROTO.name not in bpy.context.scene.collection.children:
    bpy.context.scene.collection.children.link(C_PROTO)

MATS = {}


def srgb2lin(c):
    c = np.asarray(c, float)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def M(name, srgb, rough=0.6, **kw):
    m = bpy.data.materials.get('pv_' + name) or bpy.data.materials.new('pv_' + name)
    m.use_nodes = True
    bsdf = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    col = list(srgb2lin(srgb)) + [1.0]
    bsdf.inputs['Base Color'].default_value = col
    bsdf.inputs['Roughness'].default_value = rough
    if name.startswith('Lakier'):
        try:
            bsdf.inputs['Coat Weight'].default_value = 0.6
        except KeyError:
            pass
    if name in ('Szyba_Auto',):
        bsdf.inputs['Alpha'].default_value = 0.35
        m.blend_method = 'BLEND' if hasattr(m, 'blend_method') else None
    if name in ('Chrom', 'Felga', 'Metal_Pipe'):
        bsdf.inputs['Metallic'].default_value = 1.0
    MATS[name] = m
    return m


# materiały wspólne z generatora mapy, których używa moduł auta
M('Metal_Pipe', (0.45, 0.46, 0.47), rough=0.45)
M('Karton', (0.62, 0.48, 0.30), rough=0.9)
M('Fence_Wood', (0.50, 0.40, 0.30), rough=0.8)
M('Bialy_Plastik', (0.92, 0.92, 0.9), rough=0.4)
fp = M('Faceplate', (1, 1, 1), rough=0.45)
img = bpy.data.images.load(os.path.join(PROJECT, 'assets', 'devices', 'faceplates.png'), check_existing=True)
tex = next((n for n in fp.node_tree.nodes if n.type == 'TEX_IMAGE'), None) or fp.node_tree.nodes.new('ShaderNodeTexImage')
tex.image = img
fp.node_tree.links.new(tex.outputs['Color'], next(n for n in fp.node_tree.nodes if n.type == 'BSDF_PRINCIPLED').inputs['Base Color'])

# klasa budowniczego siatek – ta sama co w generatorze
cls = re.search(r'\nclass B:\n(?:(?:    .*|)\n)+', SRC).group(0)
exec(cls)
_old_finish = B.finish


def _finish(self):
    ob_ = _old_finish(self)
    ob_['van_preview'] = True
    return ob_


B.finish = _finish
PROTOS = {}
DL = {}
exec(open(os.path.join(PROJECT, 'tools', 'blender', 'device_layout.py')).read(), DL)
_NS = globals()
exec(open(os.path.join(PROJECT, 'tools', 'blender', 'van_iveco.py')).read(), _NS)   # jeden słownik: funkcje widzą się nawzajem
VW, VL, DOOR_Y0, SLIDE_Y0, AXLE_F, AXLE_R, WHEEL_R = (_NS[k] for k in ('VW', 'VL', 'DOOR_Y0', 'SLIDE_Y0', 'AXLE_F', 'AXLE_R', 'WHEEL_R'))

# złożenie dwóch aut obok siebie (niebieskie: drzwi otwarte), na ziemi
def place(name, loc, rot_z=0.0, rot_x=0.0, parent_off=(0, 0, 0)):
    ob = PROTOS[name]
    ob.location = (loc[0] + parent_off[0], loc[1] + parent_off[1], loc[2] + parent_off[2])
    ob.rotation_euler = (rot_x, 0, rot_z)


for suffix, off, opened in (('blue', (0, 0, 0), True), ('white', (3.2, 0, 0), False)):
    place('van_body_' + suffix, (0, 0, 0), parent_off=off)
    place('van_door_l_' + suffix, (VW, DOOR_Y0, 0), -1.1 if opened else 0, parent_off=off)
    place('van_door_r_' + suffix, (-VW, DOOR_Y0, 0), 0, parent_off=off)
    place('van_slide_' + suffix, (-VW - (0.07 if opened else 0), SLIDE_Y0 + (1.25 if opened else 0), 0.75), 0, parent_off=off)
    place('van_rear_rl_' + suffix, (VW, VL, 0), 0, parent_off=off)
    place('van_rear_rr_' + suffix, (-VW, VL, 0), 1.6 if opened else 0, parent_off=off)
# koła i wnętrze tylko dla jednego auta (podgląd), drugie bez
for i, (sx, ay) in enumerate(((1, AXLE_F), (-1, AXLE_F), (1, AXLE_R), (-1, AXLE_R))):
    w = PROTOS['van_wheel'] if i == 0 else PROTOS['van_wheel'].copy()
    if i:
        C_PROTO.objects.link(w)
        w['van_preview'] = True
    w.location = (sx * 0.9, ay, WHEEL_R)
PROTOS['van_interior'].location = (0, 0, 0)
PROTOS['van_steer'].location = (0.5, -1.6, 1.36)
PROTOS['van_steer'].rotation_euler = (-0.45, 0, 0)
print('podgląd gotowy:', sorted(PROTOS))
