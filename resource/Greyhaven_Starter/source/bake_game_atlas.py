"""Bake supplied GLB models into an orthographic atlas for the 2.5D renderer.

Run with Blender --background --python this_file. Game startup never runs Blender.
"""
import bpy
import math
import struct
from array import array
from pathlib import Path
from mathutils import Vector, Matrix

BASE = Path(__file__).resolve().parents[1]
OUT = BASE / 'runtime'
CELL = 192
SIZE = CELL * 24
atlas = bytearray(SIZE * SIZE * 4)
records = []


def load(name):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(BASE / 'exports' / (name + '.glb')))
    return [o for o in bpy.data.objects if o not in before]


def setup():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.render.resolution_x = scene.render.resolution_y = CELL
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = True
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'MATERIAL'
    scene.display.shading.show_shadows = True
    scene.display.shading.show_cavity = True
    scene.display.shading.cavity_type = 'BOTH'
    scene.view_settings.view_transform = 'Standard'
    return scene


def bake(name, house=False):
    scene = setup()
    if house:
        for asset, pos, yaw in [
            ('Foundation_2x2m', (0, 1, 0), 0),
            ('Floor_2x2m', (0, 1, 0), 0),
            ('Wall_Doorway_2m', (0, 0, 0), 0),
            ('Wall_Window_2m', (0, 2, 0), 0),
            ('Wall_Window_2m', (-1, 1, 0), math.pi / 2),
            ('Wall_Solid_2m', (1, 1, 0), math.pi / 2),
            ('Roof_Gable_2m', (0, 1, 2.3), 0),
            ('Gable_End_2m', (0, 0, 2.3), 0),
            ('Gable_End_2m', (0, 2, 2.3), 0),
            ('Door_0p82m', (-0.41, 0, 0), 0),
            ('Chimney_Stone', (0.5, 1.4, 2.4), 0),
        ]:
            for obj in load(asset):
                if obj.parent is None:
                    obj.matrix_world = (Matrix.Translation(Vector(pos)) @
                                        Matrix.Rotation(yaw, 4, 'Z') @ obj.matrix_world)
        meshes = [o for o in scene.objects if o.type == 'MESH']
        for obj in meshes:
            obj.location.y -= 1
    else:
        load('Human_7H' if name == 'Boot_Clue' else name)
        if name == 'Boot_Clue':
            for obj in list(scene.objects):
                if obj.type != 'MESH' or not obj.name.startswith('Boot.L'):
                    bpy.data.objects.remove(obj, do_unlink=True)
    meshes = [o for o in scene.objects if o.type == 'MESH']
    rigs = [o for o in scene.objects if o.type == 'ARMATURE']
    animated = bool(rigs)
    for rig in rigs:
        if rig.animation_data:
            for track in rig.animation_data.nla_tracks:
                track.mute = True
            action = next((a for a in bpy.data.actions if 'Walk' in a.name), None)
            rig.animation_data.action = action
            if action and hasattr(action, 'slots') and len(action.slots):
                rig.animation_data.action_slot = action.slots[0]
    scene.frame_set(1)
    bpy.context.view_layer.update()
    points = [o.matrix_world @ Vector(c) for o in meshes for c in o.bound_box]
    low = Vector([min(p[i] for p in points) for i in range(3)])
    high = Vector([max(p[i] for p in points) for i in range(3)])
    center = (low + high) / 2
    if animated:
        center.x = center.y = 0
    radius = max((high - low).length * 0.6, 0.2)
    camera_data = bpy.data.cameras.new('BakeCamera')
    camera = bpy.data.objects.new('BakeCamera', camera_data)
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera_data.type = 'ORTHO'
    camera_data.ortho_scale = radius * 2
    directions = 32 if animated else 1
    frames = 4 if animated else 1
    for direction in range(directions):
        angle = math.pi / 4 + direction * math.tau / directions
        camera.location = center + Vector((math.cos(angle), math.sin(angle), 0.85)) * 10
        camera.rotation_euler = (center - camera.location).to_track_quat('-Z', 'Y').to_euler()
        inverse = camera.rotation_euler.to_matrix().transposed()
        origin = inverse @ (-center)
        anchor_x = 0.5 + origin.x / camera_data.ortho_scale
        anchor_y = 0.5 + origin.y / camera_data.ortho_scale
        for frame in range(frames):
            scene.frame_set(1 + frame * 8)
            # Render to disk: Render Result pixel access is not reliable in background mode.
            scene.render.image_settings.file_format = 'PNG'
            scene.render.filepath = str(OUT / '_frame.png')
            bpy.ops.render.render(write_still=True)
            image = bpy.data.images.load(scene.render.filepath, check_existing=False)
            values = array('f', [0]) * (CELL * CELL * 4)
            image.pixels.foreach_get(values)
            index = len(records)
            left, bottom = (index % 24) * CELL, (index // 24) * CELL
            for y in range(CELL):
                offset = ((bottom + y) * SIZE + left) * 4
                row = values[y * CELL * 4:(y + 1) * CELL * 4]
                atlas[offset:offset + CELL * 4] = bytes(max(0, min(255, round(v * 255))) for v in row)
            records.append((name, direction, frame, left, bottom, anchor_x, anchor_y,
                            camera_data.ortho_scale))
            bpy.data.images.remove(image)
    print('BAKED', name, len(records), flush=True)


OUT.mkdir(exist_ok=True)
for name in ['Human_7H', 'Wolf', 'Tiger', 'Deer', 'Tree_Oak', 'Tree_Pine',
             'Rock_Limestone', 'Crate', 'Barrel_Hooped', 'Lantern_Warm', 'Bed_Straw',
             'Weapon_Sword', 'Reeds_Black', 'Black_Crystal_Cluster', 'Grass_Tuft',
             'Terrain_Moss_PBR_Tile', 'Terrain_Gravel_PBR_Tile',
             'Terrain_DampEarth_PBR_Tile', 'Table_Oak', 'Clay_Pot']:
    bake(name)
bake('Boot_Clue')
bake('Village_House', house=True)
with (OUT / 'world.rgba').open('wb') as output:
    output.write(struct.pack('<III', 2, SIZE, SIZE))
    output.write(atlas)
with (OUT / 'world.atlas').open('w', encoding='ascii') as output:
    output.write('GREYHAVEN_ATLAS 2 ' + str(len(records)) + '\n')
    for row in records:
        output.write(' '.join(map(str, row)) + '\n')
print('ATLAS_COMPLETE', len(records), flush=True)
