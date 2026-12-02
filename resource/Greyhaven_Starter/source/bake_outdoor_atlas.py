"""Append outdoor GLB assets to the existing game atlas. Run with Blender --background --python."""
from pathlib import Path
import struct
import bpy
from mathutils import Vector
base = Path(__file__).resolve().parent
source = base / "bake_game_atlas.py"
namespace = {"__file__": str(source)}
exec(source.read_text().split("OUT.mkdir(exist_ok=True)")[0], namespace)
out = namespace["OUT"]
lines = (out / "world.atlas").read_text().splitlines()
old = [tuple(line.split()) for line in lines[1:] if not line.startswith(("Farm_", "Fence_Straight_", "Grass_Tuft_Outdoor", "Outdoor_Ground_", "Streetlamp_"))]
names = ["Farm_Cabbage_2x3m", "Farm_Carrot_2x3m", "Farm_Empty_2x3m",
         "Fence_Straight_2m", "Grass_Tuft_Outdoor", "Outdoor_Ground_DirtMoss_12x8m",
         "Streetlamp_TimberPost", "Streetlamp_Complete"]
if any(row[0] in names for row in old):
    raise RuntimeError("Outdoor assets already baked. Restore the original atlas before rebaking.")
namespace["atlas"] = bytearray((out / "world.rgba").read_bytes()[12:])
namespace["records"] = old
def load_outdoor(name):
    bpy.ops.import_scene.gltf(filepath=str(out.parent / "Greyhaven_Outdoor.glb"))
    selected = bpy.data.objects.get("Streetlamp_TimberPost" if name == "Streetlamp_Complete" else name)
    if selected is None:
        raise RuntimeError("Missing outdoor object " + name)
    # GLB nodes contain their own mesh geometry. Remove showroom placement.
    for obj in list(bpy.context.scene.objects):
        if obj != selected:
            bpy.data.objects.remove(obj, do_unlink=True)
    selected.location = Vector((0, 0, 0))
    bpy.context.view_layer.update()
    if name == "Streetlamp_Complete":
        points = [selected.matrix_world @ Vector(c) for c in selected.bound_box]
        low = Vector([min(p[i] for p in points) for i in range(3)])
        high = Vector([max(p[i] for p in points) for i in range(3)])
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=str(out.parent / "exports" / "Lantern_Warm.glb"))
        lamps = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
        bpy.context.view_layer.update()
        lamp_points = [o.matrix_world @ Vector(c) for o in lamps for c in o.bound_box]
        lamp_low = Vector([min(p[i] for p in lamp_points) for i in range(3)])
        lamp_high = Vector([max(p[i] for p in lamp_points) for i in range(3)])
        # Hang below the horizontal arm, toward its free end.
        target = Vector((low.x + (high.x - low.x) * 0.2,
                         (low.y + high.y) * 0.5,
                         high.z - 0.22))
        offset = target - Vector(((lamp_low.x + lamp_high.x) * 0.5,
                                  (lamp_low.y + lamp_high.y) * 0.5, lamp_high.z))
        for obj in lamps:
            matrix = obj.matrix_world.copy()
            matrix.translation += offset
            obj.matrix_world = matrix
    return [selected]
original_setup = namespace["setup"]
def setup_textured():
    scene = original_setup()
    scene.display.shading.color_type = "TEXTURE"
    return scene
namespace["setup"] = setup_textured
namespace["load"] = load_outdoor
for name in names:
    namespace["bake"](name)
records = namespace["records"]
with (out / "world.rgba").open("wb") as f:
    f.write(struct.pack("<III", 2, namespace["SIZE"], namespace["SIZE"]))
    f.write(namespace["atlas"])
with (out / "world.atlas").open("w", encoding="ascii") as f:
    f.write("GREYHAVEN_ATLAS 2 " + str(len(records)) + "\n")
    for row in records:
        f.write(" ".join(map(str, row)) + "\n")
