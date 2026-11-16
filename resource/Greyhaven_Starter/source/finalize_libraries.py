"""Set isolated library rigs to a clean bind-pose view; inspect exchange files."""
import bpy,json
from pathlib import Path
from mathutils import Matrix
BASE=Path(__file__).resolve().parents[1]
for name in ['Human_7H','Wolf','Tiger','Deer']:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    path=BASE/'source'/(name+'.blend')
    with bpy.data.libraries.load(str(path),link=False) as (src,dst):dst.collections=src.collections
    for c in dst.collections:
        if c:bpy.context.scene.collection.children.link(c)
    for o in bpy.data.objects:
        if o.type=='ARMATURE':
            o.animation_data.action=None
            for tr in o.animation_data.nla_tracks:tr.mute=True
            for pb in o.pose.bones:pb.matrix_basis=Matrix.Identity(4)
    bpy.data.libraries.write(str(path),set(dst.collections),fake_user=True)
report={}
for ext in ['glb','fbx']:
    for name in ['Human_7H','Wolf','Tiger','Deer']:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        path=BASE/'exports'/(name+'.'+ext)
        if ext=='glb':bpy.ops.import_scene.gltf(filepath=str(path))
        else:bpy.ops.import_scene.fbx(filepath=str(path))
        rigs=[o for o in bpy.data.objects if o.type=='ARMATURE']
        meshes=[o for o in bpy.data.objects if o.type=='MESH']
        report[path.name]={'rigs':len(rigs),'skinned_meshes':sum(any(m.type=='ARMATURE' for m in o.modifiers) for o in meshes),'actions':len(bpy.data.actions),'action_names':[a.name for a in bpy.data.actions]}
        assert len(rigs)==1 and report[path.name]['skinned_meshes']>0 and len(bpy.data.actions)>=9,report[path.name]
(BASE/'documentation'/'roundtrip_report.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
print('ROUNDTRIP_COMPLETE',json.dumps(report),flush=True)
