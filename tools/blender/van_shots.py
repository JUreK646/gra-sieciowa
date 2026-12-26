# Rendery kontrolne modelu Iveco (Eevee) do build/*.png. Ustaw SHOTS = [(plik, oko, cel, ogniskowa)] przed exec.
import bpy, mathutils
exec(open('/home/jurek/Desktop/gra/tools/blender/van_preview.py').read(), globals())
sc = bpy.context.scene
sc.render.resolution_x, sc.render.resolution_y = RES if 'RES' in globals() else (880, 520)
try:
    sc.eevee.taa_render_samples = 12
except Exception:
    pass
for n in list(PROTOS):
    if n.endswith('_white'):
        PROTOS[n].location.x += 2.8
for sx, ay in ((1, AXLE_F), (-1, AXLE_F), (1, AXLE_R), (-1, AXLE_R)):
    w = PROTOS['van_wheel'].copy()
    C_PROTO.objects.link(w)
    w['van_preview'] = True
    w.location = (6.0 + sx * 0.9, ay, WHEEL_R)
cam = bpy.data.objects['pv_cam']
for path, eye, target, lens in SHOTS:
    cam.location = eye
    cam.data.lens = lens
    d = mathutils.Vector(target) - mathutils.Vector(eye)
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    sc.render.filepath = '/home/jurek/Desktop/gra/build/' + path
    bpy.ops.render.render(write_still=True)
