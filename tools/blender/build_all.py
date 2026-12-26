# Uruchomienie bez interfejsu:  flatpak run org.blender.Blender -b --factory-startup --python tools/blender/build_all.py -- map=map02   (bez „-- map=…”: map01)
import bpy, traceback, sys
try:
    exec(open('/home/jurek/Desktop/gra/tools/blender/generate_map01.py').read())
    exec(open('/home/jurek/Desktop/gra/tools/blender/export_map01.py').read())
    bpy.ops.wm.save_as_mainfile(filepath='/home/jurek/Desktop/gra/blender/%s.blend' % MAP, compress=True)
    if MAP != 'map01':
        print('[build_all] OK', MAP)
        sys.exit(0)
    # osobny plik z samą wieżą (części jako osobne obiekty) do podglądu i edycji
    keep = [n for n in ('wieza_fundamenty', 'wieza_nogi', 'wieza_kratownica', 'wieza_drabina', 'wieza_podest')]
    col = bpy.data.collections.new('Wieza_Kratowa')
    bpy.context.scene.collection.children.link(col)
    for n in keep:
        ob = bpy.data.objects[n]
        col.objects.link(ob)
    for c in list(bpy.context.scene.collection.children):
        if c.name != 'Wieza_Kratowa':
            bpy.context.scene.collection.children.unlink(c)
    bpy.ops.wm.save_as_mainfile(filepath='/home/jurek/Desktop/gra/blender/wieza_kratowa.blend', compress=True)
    print('[build_all] OK')
except Exception:
    traceback.print_exc()
    sys.exit(1)
